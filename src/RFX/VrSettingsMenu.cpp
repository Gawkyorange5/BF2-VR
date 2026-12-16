#include "VrSettingsMenu.h"
#include "LiveSettings.h"
#include "TurretControl.h"
#include "AtmosphereLibrary.h"
#include "WeaponOptics.h"
#include "ControllerInput.h"
#include "Bf2Adapter.h"
#include "InventoryGameplay.h"
#include "SlotManipulation.h"
#include "ModelDetail.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace CleanVR { namespace SettingsMenu { namespace {
constexpr int width=1024,height=800,firstRow=140,rowHeight=50;
constexpr float panelWidth=1.65f,panelHeight=panelWidth*height/width,distance=1.7f;
const char* pages[]={"General","HUD","Body","Vehicles","Scopes","Move","Weapons","Graphics","Gear","Slots","Cheats"};
constexpr COLORREF frameColor=RGB(23,24,21), panelColor=RGB(40,42,35), wellColor=RGB(27,29,25),
    edgeColor=RGB(95,93,72), gold=RGB(230,184,63), paper=RGB(239,236,216), muted=RGB(197,195,169);
constexpr int toyPage=10,pageCount=sizeof(pages)/sizeof(pages[0]),tabStep=89,tabWidth=85;
bool active=false,dirty=true,triggerWas=false,closeWas=false,chordArmed=false,chordWas=false;
bool graphicsAdvanced=false,lodSavePending=false;
bool opacityDrag=false,opacitySavePending=false;int opacityOption=-1;
int timeOption=-1,weatherOption=-1;
constexpr int opacityLeft=440,opacityLength=310;
ULONGLONG chordSince=0,lastDraw=0,repeatAt=0;std::uint64_t frameId=0,origin=0;
Mat panel{};XrPosef pose{};int page=toyPage,pagePart=0,px=-1,py=-1,drag=-1,repeat=-1,repeatDirection=0;
int RowsPerPage(){return 8;}
unsigned count=0;const LiveOption* options=nullptr;
const char* NamedChoice(const char* key,int value){
    static const char* toySizes[]={"100%","25%","10%","5%","Mod default"};
    if(!strcmp(key,"on_foot_scale")&&value==4){
        static char defaultSize[32];
        sprintf_s(defaultSize,"%d%% (mod default)",(int)std::lround(100.f*ToyProfileScale("local_soldier")));
        return defaultSize;
    }
    if(!strcmp(key,"on_foot_scale")&&value>=0&&value<5)return toySizes[value];
    static const char* footSpeeds[]={"Normal BF2 speed","Half BF2 speed","Match soldier size"};
    if(!strcmp(key,"on_foot_speed")&&value>=0&&value<3)return footSpeeds[value];
    static const char* weather[]={"Map default","Mist","Sand haze"};
    if(!strcmp(key,"time_of_day"))return Atmosphere::TimeName(value);
    if(!strcmp(key,"weather_visibility")&&value>=0&&value<3)return weather[value];
    if(!strcmp(key,"turret_control"))return TurretModeName((float)value);
    return nullptr;
}
bool IsSelector(const char* key){return !strcmp(key,"turret_control")||!strcmp(key,"driving_throttle")||!strcmp(key,"tank_shell_style")||!strcmp(key,"sniper_camera_style");}
bool PairedSlider(unsigned i){
    const auto& o=options[i];return (o.page==7&&(!strcmp(o.key,"model_detail_distance")||!strcmp(o.key,"scenery_detail_distance")||!strcmp(o.key,"view_distance_scale")))||
        (!strcmp(o.section,"haptics")&&(!strcmp(o.key,"damage_strength")||!strcmp(o.key,"handheld_strength")||!strcmp(o.key,"vehicle_strength")))||!strcmp(o.key,"driving_throttle")||!strcmp(o.key,"tank_shell_style")||!strcmp(o.key,"sniper_camera_style")||!strcmp(o.key,"sniper_stability")||!strcmp(o.key,"firing_shake_strength")||!strcmp(o.key,"vehicle_shake_strength");
}
int DistanceOption(unsigned i){
    const auto& o=options[i];
    const char* key=!strcmp(o.key,"enhanced_model_detail")?"model_detail_distance":!strcmp(o.key,"enhanced_scenery_detail")?"scenery_detail_distance":!strcmp(o.key,"enhanced_view_distance")?"view_distance_scale":
        !strcmp(o.key,"firing")?"handheld_strength":!strcmp(o.key,"vehicle_firing")?"vehicle_strength":!strcmp(o.key,"vehicle_damage")?"damage_strength":!strcmp(o.key,"immersive_driving")?"driving_throttle":!strcmp(o.key,"tank_shell_camera")?"tank_shell_style":!strcmp(o.key,"sniper_bullet_camera")?"sniper_camera_style":!strcmp(o.key,"sniper_stabilization")?"sniper_stability":!strcmp(o.key,"firing_shake")?"firing_shake_strength":!strcmp(o.key,"vehicle_firing_shake")?"vehicle_shake_strength":nullptr;
    if(key)for(unsigned j=0;j<count;++j)if(options[j].page==o.page&&!strcmp(options[j].key,key))return (int)j;
    return -1;
}
bool SizeRow(const LiveOption& o){
    return o.page==toyPage&&(!strcmp(o.key,"on_foot_scale")||!strncmp(o.key,"class_",6));
}
bool VisibleOption(const LiveOption& o){
    if(o.page!=(unsigned)page)return false;
    if(page!=7)return true;
    const bool advanced=!strcmp(o.key,"compatibility")||!strcmp(o.key,"adaptive_readback")||!strcmp(o.key,"steam_launch");
    return advanced==graphicsAdvanced;
}
bool VisibleRow(unsigned i){return VisibleOption(options[i])&&!PairedSlider(i);}
int OptionRow(unsigned i){
    int row=0;for(unsigned j=0;j<count;++j)if(VisibleRow(j)){
        if(j==i||DistanceOption(j)==(int)i)return row;++row;
    }return -1;
}
int SliderLeft(unsigned i){return PairedSlider(i)?648:488;}
int SliderLength(unsigned i){return PairedSlider(i)?192:246;}
int MinusLeft(unsigned i){return PairedSlider(i)?586:760;}
constexpr unsigned optionCapacity=LiveOptionCapacity;
float values[optionCapacity]{},loaded[optionCapacity]{};bool changed[optionCapacity]{};
char status[180]="";
ULONGLONG drawPrimarySince=0;
int fitReceiver=0;
struct FitRow {int axis;const char *label,*minus,*plus;};
const FitRow fitRows[]={{1,"Height","Down","Up"},{2,"Fore / aft","Back","Forward"},{0,"Side to side","Left","Right"}};
constexpr int fitRowsTop=222,fitRowStep=64;
int selectedSlot=0,slotOption[7][3]{},pistolChestOption=-1,chestSlotOption[3]{-1,-1,-1};bool slotPreviewVisible=false;
int slotRotationOption[7][3]{},chestRotationOption[3]{-1,-1,-1};
SlotManipulation::Drag slotDrag;
bool ChestHolster(){return pistolChestOption>=0?values[pistolChestOption]>.5f:Tuning().pistolChest;}
int SlotOption(int slot,int axis){return slot==3&&ChestHolster()?chestSlotOption[axis]:slotOption[slot][axis];}
int RotationOption(int slot,int axis){return slot==3&&ChestHolster()?chestRotationOption[axis]:slotRotationOption[slot][axis];}
const char* slotNames[]={"Gadget 1 - left shoulder","Gadget 2 - right shoulder","Primary weapon - right hip","Secondary weapon - left hip","Grenade - right chest","Knife - waistband","Gadget 3 - behind head"};
const char* slotKeys[]={"left_shoulder","right_shoulder","primary","secondary","grenade","knife","rear_head"};
HDC dc=nullptr,alphaDc=nullptr;HBITMAP bitmap=nullptr,alphaBitmap=nullptr;HGDIOBJ originalBitmap=nullptr,originalAlphaBitmap=nullptr;void* pixels=nullptr;void* alphaPixels=nullptr;
HFONT normalFont=nullptr,smallFont=nullptr,titleFont=nullptr;

void Text(const char* value,int x,int y,int w,HFONT font,COLORREF color,bool centered=false){
    const auto old=SelectObject(dc,font);SetTextColor(dc,color);RECT r{x,y,x+w,y+36};
    const UINT format=(centered?DT_CENTER:DT_LEFT)|DT_SINGLELINE|DT_END_ELLIPSIS|DT_NOPREFIX;
    RECT shadow{r.left+1,r.top+1,r.right+1,r.bottom+1};SetTextColor(dc,RGB(0,0,0));
    if(color!=frameColor)DrawTextA(dc,value,-1,&shadow,format);SetTextColor(dc,color);
    DrawTextA(dc,value,-1,&r,format);SelectObject(dc,old);
    const auto oldAlpha=SelectObject(alphaDc,font);SetTextColor(alphaDc,RGB(255,255,255));
    if(color!=frameColor)DrawTextA(alphaDc,value,-1,&shadow,format);
    DrawTextA(alphaDc,value,-1,&r,format);SelectObject(alphaDc,oldAlpha);
}
void Box(int x,int y,int w,int h,COLORREF color,unsigned opacity=180){
    RECT r{x,y,x+w,y+h};HBRUSH brush=CreateSolidBrush(color);FillRect(dc,&r,brush);DeleteObject(brush);
    brush=CreateSolidBrush(RGB(opacity,opacity,opacity));FillRect(alphaDc,&r,brush);DeleteObject(brush);
}
bool Inside(int x,int y,int w,int h){return px>=x&&px<x+w&&py>=y&&py<y+h;}
void Button(const char* label,int x,int y,int w,int h,bool selected=false,bool tab=false){
    Box(x,y,w,h,selected?gold:Inside(x,y,w,h)?edgeColor:wellColor,selected?255:224);
    Text(label,x+(tab?2:14),y+(h-(tab?22:28))/2,w-(tab?4:24),tab?smallFont:normalFont,selected?frameColor:paper,tab);
}
void FreeCanvas(){
    if(dc&&originalBitmap)SelectObject(dc,originalBitmap);
    if(bitmap)DeleteObject(bitmap);if(dc)DeleteDC(dc);
    if(alphaDc&&originalAlphaBitmap)SelectObject(alphaDc,originalAlphaBitmap);
    if(alphaBitmap)DeleteObject(alphaBitmap);if(alphaDc)DeleteDC(alphaDc);
    alphaDc=nullptr;alphaBitmap=nullptr;originalAlphaBitmap=nullptr;alphaPixels=nullptr;
    if(normalFont)DeleteObject(normalFont);if(smallFont)DeleteObject(smallFont);if(titleFont)DeleteObject(titleFont);
    dc=nullptr;bitmap=nullptr;originalBitmap=nullptr;normalFont=smallFont=titleFont=nullptr;pixels=nullptr;
}
bool Canvas(){
    if(dc)return true;
    dc=CreateCompatibleDC(nullptr);alphaDc=CreateCompatibleDC(nullptr);if(!dc||!alphaDc){FreeCanvas();return false;}
    BITMAPINFO bi{};bi.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);bi.bmiHeader.biWidth=width;bi.bmiHeader.biHeight=-height;
    bi.bmiHeader.biPlanes=1;bi.bmiHeader.biBitCount=32;bi.bmiHeader.biCompression=BI_RGB;
    bitmap=CreateDIBSection(dc,&bi,DIB_RGB_COLORS,&pixels,nullptr,0);
    alphaBitmap=CreateDIBSection(alphaDc,&bi,DIB_RGB_COLORS,&alphaPixels,nullptr,0);
    if(!bitmap||!pixels||!alphaBitmap||!alphaPixels){FreeCanvas();return false;}
    originalBitmap=SelectObject(dc,bitmap);originalAlphaBitmap=SelectObject(alphaDc,alphaBitmap);
    SetBkMode(dc,TRANSPARENT);SetBkMode(alphaDc,TRANSPARENT);
    normalFont=CreateFontA(-22,0,0,0,FW_MEDIUM,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,DEFAULT_PITCH,"Segoe UI");
    smallFont=CreateFontA(-18,0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,DEFAULT_PITCH,"Segoe UI");
    titleFont=CreateFontA(-32,0,0,0,FW_SEMIBOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,DEFAULT_PITCH,"Segoe UI");
    if(!normalFont||!smallFont||!titleFont){FreeCanvas();return false;}return true;
}
void Place(const Runtime::Frame& f){
    panel=Level(f.head);const Vec p=Point({0,0,distance},panel);SetPosition(panel,p);
    const float yaw=std::atan2(panel.m[2][0],panel.m[2][2]);
    pose.orientation={0,-std::sin(yaw*.5f),0,std::cos(yaw*.5f)};pose.position={p.x,p.y,-p.z};origin=f.origin;
}
void LocatePointer(const Runtime::Frame& f){
    int x=-1,y=-1;
    if(f.hands[1].aimValid){
        const Vec ray=Row(f.hands[1].aim,2),start=Position(f.hands[1].aim),normal=Row(panel,2);
        const float denominator=Dot(ray,normal);
        if(denominator>.05f){
            const float t=Dot(Sub(Position(panel),start),normal)/denominator;
            if(t>0){const Vec delta=Sub(Add(start,Scale(ray,t)),Position(panel));
                const float u=.5f+Dot(delta,Row(panel,0))/panelWidth,v=.5f-Dot(delta,Row(panel,1))/panelHeight;
                if(u>=0&&u<=1&&v>=0&&v<=1){x=(int)(u*(width-1));y=(int)(v*(height-1));}
            }
        }
    }
    if(x!=px||y!=py){dirty=true;px=x;py=y;}
}
bool LodOption(unsigned i){
    const char* key=options[i].key;
    return options[i].page==7&&(!strcmp(key,"enhanced_model_detail")||!strcmp(key,"model_detail_distance")||
        !strcmp(key,"enhanced_scenery_detail")||!strcmp(key,"scenery_detail_distance")||!strcmp(key,"highest_model_detail")||!strcmp(key,"highest_scenery_detail")||!strcmp(key,"enhanced_view_distance")||!strcmp(key,"view_distance_scale"));
}
void PreviewLod(){
    auto p=ModelDetail::Requested();
    for(unsigned i=0;i<count;++i)if(LodOption(i)){
        const char* key=options[i].key;
        if(!strcmp(key,"enhanced_model_detail"))p.enabled=values[i]>.5f;
        else if(!strcmp(key,"model_detail_distance"))p.distance=values[i];
        else if(!strcmp(key,"enhanced_scenery_detail"))p.scenery=values[i]>.5f;
        else if(!strcmp(key,"scenery_detail_distance"))p.sceneryDistance=values[i];
        else if(!strcmp(key,"highest_model_detail"))p.highestModels=values[i]>.5f;
        else if(!strcmp(key,"highest_scenery_detail"))p.highestScenery=values[i]>.5f;
        else if(!strcmp(key,"enhanced_view_distance"))p.viewDistance=values[i]>.5f;
        else if(!strcmp(key,"view_distance_scale"))p.viewDistanceScale=values[i];
    }
    ModelDetail::LivePreview(p.enabled,p.distance,p.scenery,p.sceneryDistance,p.highestModels,p.highestScenery,p.viewDistance,p.viewDistanceScale);
}
void SaveLod(){
    lodSavePending=false;
    bool edited[optionCapacity]{};bool any=false;
    for(unsigned i=0;i<count;++i)if(LodOption(i)&&changed[i])edited[i]=any=true;
    if(!any){ModelDetail::EndPreview();return;}
    if(SaveLiveValues(values,edited)){
        for(unsigned i=0;i<count;++i)if(edited[i]){loaded[i]=values[i];changed[i]=false;}
        Tuning();ModelDetail::EndPreview();
        strcpy_s(status,"Detail / view distance active and saved. No Apply needed.");
    }else strcpy_s(status,"Detail / distance preview active; saving failed. Check game folder write access or retry Apply.");
    dirty=true;
}
void SaveOpacity(){
    opacitySavePending=false;
    if(opacityOption<0||!changed[opacityOption])return;
    bool edited[optionCapacity]{};edited[opacityOption]=true;
    if(SaveLiveValues(values,edited)){
        loaded[opacityOption]=values[opacityOption];changed[opacityOption]=false;
        strcpy_s(status,"Menu opacity saved. No Apply needed.");
    }else strcpy_s(status,"Menu opacity preview active; saving failed. Retry Apply or check folder write access.");
    dirty=true;
}
void Change(unsigned i,float value){
    const auto& o=options[i];value=std::max(o.minimum,std::min(o.maximum,value));
    if(values[i]==value)return;values[i]=value;changed[i]=std::abs(value-loaded[i])>.0001f;dirty=true;
    if(value>.5f&&o.toggle&&(!strcmp(o.key,"snap_turn")||!strcmp(o.key,"smooth_turn"))){
        const char* opposite=!strcmp(o.key,"snap_turn")?"smooth_turn":"snap_turn";
        for(unsigned j=0;j<count;++j)if(!strcmp(options[j].key,opposite)){
            values[j]=0;changed[j]=loaded[j]!=0;
        }
    }
    if(o.page==toyPage||!strcmp(o.key,"show_native_full_body")){
        bool edited[optionCapacity]{};edited[i]=true;
        if(SaveLiveValues(values,edited)){
            loaded[i]=value;changed[i]=false;sprintf_s(status,"%s updated and saved.",o.label);
        }else strcpy_s(status,"Could not save this setting. Use Apply to retry.");
    }else if((int)i==opacityOption){opacitySavePending=true;strcpy_s(status,"Menu opacity is live. Release the trigger to save automatically.");}
    else if(LodOption(i)){PreviewLod();lodSavePending=true;strcpy_s(status,"Detail / view distance preview is live. Release the trigger to save automatically.");}
    else if((int)i==timeOption||(int)i==weatherOption)
        strcpy_s(status,"Lighting and weather preview live. Apply to keep your choices.");
    else strcpy_s(status,"Changes selected. Click Apply to save and use them.");
}
constexpr int sizeSteps[]={100,25,10,5};
int SoldierPercent(float choice){
    return choice>=0&&choice<4?sizeSteps[(int)choice]:(int)std::lround(100.f*ToyProfileScale("local_soldier"));
}
int SizePercent(unsigned i){return !strcmp(options[i].key,"on_foot_scale")?SoldierPercent(values[i]):(int)values[i];}
void SetSizes(unsigned source,int percent,bool all,bool enableLink=false){
    bool edits[optionCapacity]{};
    int preset=0;while(preset<3&&sizeSteps[preset]!=percent)++preset;
    for(unsigned i=0;i<count;++i){
        const auto& o=options[i];
        const bool link=enableLink&&!strcmp(o.key,"link_sizes");
        if(!link&&(!SizeRow(o)||!VisibleOption(o)||(!all&&i!=source)))continue;
        const float v=link?1.f:!strcmp(o.key,"on_foot_scale")?(float)preset:(float)percent;
        values[i]=v;edits[i]=changed[i]=v!=loaded[i];
    }
    dirty=true;
    if(!SaveLiveValues(values,edits)){strcpy_s(status,"Could not save all sizes. Use Apply to retry.");return;}
    for(unsigned i=0;i<count;++i)if(edits[i]){loaded[i]=values[i];changed[i]=false;}
    if(all)sprintf_s(status,"All sizes set to %d%%.",percent);
    else sprintf_s(status,"%s set to %d%%.",options[source].label,percent);
}
void Step(unsigned i,int direction){
    if(SizeRow(options[i])){
        int k=0;const int percent=SizePercent(i);
        while(k<3&&sizeSteps[k]!=percent)++k;
        k=std::max(0,std::min(3,k-direction));
        SetSizes(i,sizeSteps[k],Tuning().toyLinkSizes);
        return;
    }
    if(!strcmp(options[i].key,"link_sizes")&&values[i]<.5f){
        SetSizes(i,SoldierPercent(Tuning().toySoldierPreset),true,true);return;
    }
    if(!strcmp(options[i].key,"time_of_day")){
        Change(i,(float)Atmosphere::Installed().Next((int)values[i],direction));return;
    }
    if(NamedChoice(options[i].key,(int)values[i])){
        const int size=(int)options[i].maximum+1;
        Change(i,(float)(((int)values[i]+direction+size)%size));
        return;
    }
    Change(i,IsSelector(options[i].key)?NextTurretMode(values[i],direction):
        options[i].toggle?(values[i]?0.f:1.f):values[i]+options[i].step*direction);
}
void Slide(unsigned i){
    const auto& o=options[i];float v=o.minimum+(o.maximum-o.minimum)*std::max(0.f,std::min(1.f,(px-SliderLeft(i))/float(SliderLength(i))));
    v=std::round(v/o.step)*o.step;Change(i,v);
}
void SlideOpacity(){
    if(opacityOption<0)return;
    const float fraction=std::max(0.f,std::min(1.f,(px-opacityLeft)/float(opacityLength)));
    Change((unsigned)opacityOption,std::round(100.f*fraction));
}
bool HasChanges(){for(unsigned i=0;i<count;++i)if(changed[i])return true;return false;}
void Apply(){
    if(!HasChanges()){strcpy_s(status,"No changes to save.");dirty=true;return;}
    bool launchChange=false;
    for(unsigned i=0;i<count;++i)if(changed[i]&&(!strcmp(options[i].key,"resolution_mode")||!strcmp(options[i].key,"eye_resolution_percent")||!strcmp(options[i].key,"steam_launch")))launchChange=true;
    if(SaveLiveValues(values,changed)){
        for(unsigned i=0;i<count;++i){loaded[i]=values[i];changed[i]=false;}
        Tuning();ModelDetail::EndPreview();lodSavePending=opacitySavePending=false;
        strcpy_s(status,launchChange?"Saved. Resolution: restart BF2 normally. Steam launch choice uses desktop Settings.":"Saved. Settings are now active.");Runtime::Haptic(1,.25f,40);
    }else strcpy_s(status,"Save failed; some changes may have saved. Check game folder write access.");
    dirty=true;
}
int PageParts(){
    if(page==9)return 1;
    int rows=0;for(unsigned i=0;i<count;++i)if(VisibleRow(i))++rows;
    return std::max(1,(rows+RowsPerPage()-1)/RowsPerPage());
}
void SlotClick(ULONGLONG){
    if(selectedSlot==3&&pistolChestOption>=0){
        if(Inside(560,576,195,48)){Change(pistolChestOption,0);slotDrag.Cancel();return;}
        if(Inside(765,576,225,48)){Change(pistolChestOption,1);slotDrag.Cancel();return;}
    }
    if(Inside(24,142,165,50)){selectedSlot=(selectedSlot+6)%7;slotDrag.Cancel();dirty=true;return;}
    if(Inside(835,142,165,50)){selectedSlot=(selectedSlot+1)%7;slotDrag.Cancel();dirty=true;return;}
}
void DrawSlots(){
    Button("Previous",24,142,165,50);Button("Next",835,142,165,50);
    char label[128];sprintf_s(label,"%d / 7   %s",selectedSlot+1,selectedSlot==3?(ChestHolster()?"Pistol - chest":"Pistol - left hip"):slotNames[selectedSlot]);
    Text(label,214,153,615,normalFont,gold);
    Box(24,220,976,338,wellColor);
    Text("GRAB AND PLACE",44,243,930,titleFont,gold);
    Text("1. Touch the gold bubble with either controller.",44,304,920,normalFont,paper);
    Text("2. Hold that controller's grip to move the slot.",44,354,920,normalFont,paper);
    Text("3. Turn your wrist to rotate the item, then release grip.",44,404,920,normalFont,paper);
    Text("4. Click Apply to save your placement and rotation.",44,454,920,normalFont,paper);
    Text(slotDrag.hand>=0?"Holding the slot. Move and rotate your hand.":slotPreviewVisible?"Gold bubble ready. Preview heading stays fixed while you look around.":"Spawn on foot to move your kit slots.",44,514,920,smallFont,paper);
    if(selectedSlot==3){
        Text("Pistol holster",36,586,490,normalFont,paper);
        Button("Left hip",560,576,195,48,!ChestHolster());Button("Chest",765,576,225,48,ChestHolster());
    }else Text("Choose another item with Previous / Next. Reset restores this slot only.",24,586,976,smallFont,muted);
    Text("Each pistol placement keeps its own position and rotation. B discards unapplied edits.",24,625,976,smallFont,gold);
}
void UpdateSlotPreview(const Runtime::Frame& f){
    bool visible=false;
    if(page==9){
        float offsets[7][3]{},rotations[7][3]{},height=Tuning().slotHeight;
        for(unsigned i=0;i<count;++i)if(!strcmp(options[i].key,"hip_below_head"))height=values[i];
        for(int i=0;i<7;++i)for(int axis=0;axis<3;++axis){
            if(SlotOption(i,axis)>=0)offsets[i][axis]=values[SlotOption(i,axis)];
            if(RotationOption(i,axis)>=0)rotations[i][axis]=values[RotationOption(i,axis)];
        }
        Mat torso{};
        visible=Engine::PreviewBodySlotLayout(f,offsets,rotations,height,selectedSlot,ChestHolster(),torso);
        if(visible){
            const Vec base=InventoryGameplay::SlotBase(selectedSlot,height,ChestHolster());
            const Mat anchor=SlotManipulation::Anchor(base,offsets[selectedSlot],rotations[selectedSlot],torso);
            const int hand=slotDrag.hand;
            const auto event=slotDrag.Update(f,selectedSlot+(ChestHolster()?7:0),anchor,torso,base,offsets[selectedSlot],rotations[selectedSlot]);
            if(event==SlotManipulation::Event::Grabbed){Runtime::Haptic(slotDrag.hand,.35f,45);dirty=true;}
            if(event==SlotManipulation::Event::Moved||event==SlotManipulation::Event::Released){
                for(int axis=0;axis<3;++axis){
                    const int pi=SlotOption(selectedSlot,axis),ri=RotationOption(selectedSlot,axis);
                    if(pi>=0)Change(pi,offsets[selectedSlot][axis]);
                    if(ri>=0)Change(ri,rotations[selectedSlot][axis]);
                }
                Engine::PreviewBodySlotLayout(f,offsets,rotations,height,selectedSlot,ChestHolster(),torso);
                if(event==SlotManipulation::Event::Released){Runtime::Haptic(hand,.2f,30);dirty=true;}
            }
            if(event==SlotManipulation::Event::Cancelled){strcpy_s(status,"Placement paused. Release grip, then grab the bubble again.");dirty=true;}
        }else slotDrag.Cancel();
    }else{slotDrag.Cancel();Engine::ClearBodySlotLayoutPreview();}
    if(visible!=slotPreviewVisible){slotPreviewVisible=visible;dirty=true;}
}
#include "VehicleCameraMenu.inl"
void Click(ULONGLONG now){
    if(opacityOption>=0&&Inside(opacityLeft-8,38,opacityLength+16,36)){
        drag=repeat=-1;opacityDrag=true;SlideOpacity();return;
    }
    for(int i=0;i<pageCount;++i)if(Inside(24+i*tabStep,82,tabWidth,44)){LeaveCameraEditor();page=i;pagePart=0;graphicsAdvanced=false;fitReceiver=0;drag=repeat=-1;dirty=true;return;}
    if(cameraEditor){ClickCameraEditor(now);return;}
    if(page==3&&Inside(24,552,450,46)){
        cameraEditor=Engine::VehicleCameraView(editCamera);drag=repeat=cameraRepeat=-1;dirty=true;
        if(cameraEditor){editCamera.placement.enabled=true;Engine::PreviewVehicleCamera(editCamera);}
        strcpy_s(status,cameraEditor?"Adjust your view with the right trigger.":"Enter a vehicle to edit its current camera.");return;
    }
    if(page==7&&Inside(800,24,200,40)){graphicsAdvanced=!graphicsAdvanced;pagePart=0;drag=repeat=-1;dirty=true;return;}
    if(page==6&&WeaponOptics::Installed().enabled){
        const int h=Engine::CurrentOpticReceiver();
        auto& c=WeaponOptics::Installed();
        const int sight=c.EquippedSight(h);
        if(fitReceiver){
            if(h!=fitReceiver||!sight||Inside(24,650,200,48)){fitReceiver=0;dirty=true;return;}
            if(Inside(780,650,220,48)){Close();return;}
            auto mm=c.Fit(h,sight);
            bool edit=Inside(240,650,250,48);
            if(edit)mm={};
            for(int i=0;i<3;i++){
                const int y=fitRowsTop+i*fitRowStep;
                int step=Inside(470,y,142,42)?-1:Inside(818,y,142,42)?1:0;
                if(step){mm[fitRows[i].axis]+=step;edit=true;}
            }
            if(edit){
                const bool saved=c.SaveFit(h,sight,mm);
                strcpy_s(status,saved?"Fit saved for this weapon and sight.":"Fit preview active. Could not save the adjustment.");
                dirty=true;
            }
            return;
        }
        if(sight&&Inside(240,firstRow+RowsPerPage()*rowHeight+4,210,40)){
            fitReceiver=h;drag=repeat=-1;dirty=true;strcpy_s(status,"Each tap moves the sight 1 mm and saves the fit.");return;
        }
    }
    if(page==6&&WeaponOptics::Installed().enabled&&Inside(488,firstRow+RowsPerPage()*rowHeight+4,500,40)){
        const int h=Engine::CurrentOpticReceiver();
        if(!Tuning().gunScopes){
            strcpy_s(status,"Enable physical scopes on the Scopes tab to preview optics.");dirty=true;
        }else if(!h){
            if(!drawPrimarySince){
                const int result=Engine::DrawPrimaryForOptics();
                if(result==2){drawPrimarySince=now;Controls::MenuPrimaryKey(true);}
                strcpy_s(status,result?"Drawing your primary.":"Your current kit has no supported primary available.");dirty=true;
            }
        }else{
            auto& catalog=WeaponOptics::Installed();
            const int id=catalog.Next(h,px<534?-1:1);
            const auto section="weapon_optics_"+Atmosphere::Installed().mod;
            char number[12];sprintf_s(number,"%d",id);
            catalog.choices[h]=id;
            const bool saved=WritePrivateProfileStringA(section.c_str(),WeaponOptics::sights[h].name,number,catalog.ini.c_str())!=0;
            strcpy_s(status,saved?"Sight fitted and saved.":"Sight preview live. Could not save the selection.");
            dirty=true;
        }
        return;
    }
    if(PageParts()>1){
        if(pagePart>0&&Inside(680,616,145,30)){--pagePart;dirty=true;return;}
        if(pagePart+1<PageParts()&&Inside(842,616,145,30)){++pagePart;dirty=true;return;}
    }
    if(Inside(24,650,200,48)){if(page!=toyPage||HasChanges())Apply();return;}
    if(Inside(240,650,250,48)){
        if(page==toyPage){
            SetSizes(0,100,true);
            return;
        }
        if(page==9){slotDrag.Cancel();for(int axis=0;axis<3;++axis){
            const int i=SlotOption(selectedSlot,axis),r=RotationOption(selectedSlot,axis);
            if(i>=0)Change(i,options[i].initial);if(r>=0)Change(r,options[r].initial);
        }}
        else {int row=0;for(unsigned i=0;i<count;++i)if(VisibleRow(i)){
            if(page!=7||row/RowsPerPage()==pagePart){Change(i,options[i].initial);
                const int distance=DistanceOption(i);if(distance>=0)Change(distance,options[distance].initial);
            }++row;
        }}return;
    }
    if(Inside(780,650,220,48)){Close();return;}
    if(page==9){SlotClick(now);return;}
    int row=0;
    for(unsigned i=0;i<count;++i)if(VisibleRow(i)){
        const int visible=row++-pagePart*RowsPerPage();
        if(visible<0||visible>=RowsPerPage())continue;
        const int y=firstRow+visible*rowHeight;
        const int paired=DistanceOption(i);const unsigned scalar=paired>=0?(unsigned)paired:i;
        if(SizeRow(options[i])){
            const int direction=Inside(784,y+3,94,40)?-1:Inside(888,y+3,100,40)?1:0;
            if(direction){Step(i,direction);repeat=(int)i;repeatDirection=direction;repeatAt=now+400;return;}
            continue;
        }
        if(NamedChoice(options[i].key,(int)values[i])){
            if(Inside(488,y+5,500,40)){drag=repeat=-1;Step(i,px<534?-1:1);return;}
            continue;
        }
        if(options[i].toggle&&Inside(paired>=0?488:780,y+5,paired>=0?84:208,40)){Step(i,1);return;}
        if(paired>=0&&IsSelector(options[scalar].key)){
            if(Inside(586,y+5,402,40)){drag=repeat=-1;Step(scalar,px<630?-1:1);return;}
            continue;
        }
        if(!options[scalar].toggle){
            if(Inside(MinusLeft(scalar),y+5,42,40)||Inside(946,y+5,42,40)){
                repeat=(int)scalar;repeatDirection=px<946?-1:1;Step(scalar,repeatDirection);repeatAt=now+400;return;
            }else if(Inside(SliderLeft(scalar)-8,y+5,SliderLength(scalar)+16,40)){drag=(int)scalar;Slide(scalar);return;}
        }
    }
}
void Draw(){
    Box(0,0,width,height,frameColor,152);
    Text("BF2 VR SETTINGS",24,20,310,titleFont,paper);
    
    const unsigned opacity=opacityOption>=0?(unsigned)std::round(values[opacityOption]):50;
    char opacityLabel[64];sprintf_s(opacityLabel,"Menu opacity: %u%%",opacity);
    Text(opacityLabel,opacityLeft,16,opacityLength,smallFont,paper);
    const int opacityEnd=opacityLeft+(int)(opacityLength*opacity/100);
    Box(opacityLeft,54,opacityLength,6,edgeColor,210);
    Box(opacityLeft,54,opacityEnd-opacityLeft,6,gold,255);
    Box(opacityEnd-3,47,7,20,paper,255);
    for(int i=0;i<pageCount;++i)Button(pages[i],24+i*tabStep,82,tabWidth,44,page==i,true);
    if(cameraEditor)DrawCameraEditor();
    else {
    int row=0,hovered=-1;char value[80];
    if(fitReceiver){
        auto& catalog=WeaponOptics::Installed();
        const int d=catalog.EquippedSight(fitReceiver);
        Text(WeaponOptics::sights[d].label,36,150,940,titleFont,paper);
        const auto& mm=catalog.Fit(fitReceiver,d);
        for(int i=0;i<3;i++){
            const auto& control=fitRows[i];const int y=fitRowsTop+i*fitRowStep;
            Text(control.label,36,y+6,400,normalFont,paper);
            Button(control.minus,470,y,142,42);
            sprintf_s(value,"%+d mm",mm[control.axis]);
            Text(value,658,y+6,148,normalFont,gold);
            Button(control.plus,818,y,142,42);
        }
    }else if(page==9)DrawSlots();
    else for(unsigned i=0;i<count;++i)if(VisibleRow(i)){
        const int visible=row++-pagePart*RowsPerPage();
        if(visible<0||visible>=RowsPerPage())continue;
        const auto& o=options[i];const int y=firstRow+visible*rowHeight,paired=DistanceOption(i);
        const bool hover=Inside(24,y,976,46);if(hover)hovered=paired>=0&&px>=586?paired:(int)i;
        Box(24,y,976,46,hover?panelColor:wellColor,hover?155:105);
        if(SizeRow(o)){
            Text(o.label,36,y+10,440,normalFont,paper);
            sprintf_s(value,"%d%%",SizePercent(i));Text(value,470,y+10,190,normalFont,gold);
            Button("-",784,y+3,94,40,false,true);Button("+",888,y+3,100,40,false,true);
            continue;
        }
        Text(o.label,36,y+10,o.toggle&&paired<0?710:435,normalFont,paper);
        if(const char* choice=NamedChoice(o.key,(int)values[i])){
            Button("<",488,y+5,42,40);Button(">",946,y+5,42,40);
            sprintf_s(value,"%s%s",choice,changed[i]?" *":"");
            Button(value,536,y+5,404,40,true);continue;
        }
        if(o.toggle){const bool on=values[i]>.5f;const char* label=!strcmp(o.key,"body_slots")?(on?"Physical gear":"Button cycling"):!strcmp(o.key,"pistol_chest")?(on?"Chest":"Hip"):!strcmp(o.key,"hold_grip")?(on?"Hold grip":"Toggle grip"):(on?"On":"Off");Button(label,paired>=0?488:780,y+5,paired>=0?84:208,40,on);}
        if(paired>=0&&IsSelector(options[paired].key)){
            Button("<",586,y+5,42,40);Button(">",946,y+5,42,40);
            sprintf_s(value,"%s%s",!strcmp(options[paired].key,"tank_shell_style")?(values[paired]<.5f?"Launch Follow":"Long Shots Only"):!strcmp(options[paired].key,"sniper_camera_style")?(values[paired]<.5f?"Bullet follow":"Full cinematic"):(values[paired]<.5f?"Triggers":"Left stick"),changed[paired]?" *":"");
            Button(value,634,y+5,306,40,true);continue;
        }
        if(!o.toggle||paired>=0){
            const unsigned scalar=paired>=0?(unsigned)paired:i;const auto& number=options[scalar];
            Button("-",MinusLeft(scalar),y+5,42,40);Button("+",946,y+5,42,40);
            if(!strcmp(number.key,"resolution_mode"))sprintf_s(value,"%s%s",values[scalar]<.5f?"Auto":values[scalar]<1.5f?"Custom":"Game",changed[scalar]?" *":"");
            else if(!strcmp(number.section,"haptics")||!strcmp(number.key,"sniper_stability")||!strcmp(number.key,"firing_shake_strength")||!strcmp(number.key,"vehicle_shake_strength"))sprintf_s(value,"%.0f%%%s",values[scalar],changed[scalar]?" *":"");
            else if(PairedSlider(scalar))sprintf_s(value,"%.2fx%s",values[scalar],changed[scalar]?" *":"");
            else sprintf_s(value,"%.2f%s",values[scalar],changed[scalar]?" *":"");
            Text(value,paired>=0?854:814,y+(paired>=0?14:12),paired>=0?85:127,paired>=0?smallFont:normalFont,gold);
            const int left=SliderLeft(scalar),length=SliderLength(scalar),end=left+(int)(length*(values[scalar]-number.minimum)/(number.maximum-number.minimum));
            Box(left,y+23,length,6,edgeColor,210);Box(left,y+23,end-left,6,gold,255);Box(end-3,y+16,7,20,paper,255);
        }
    }
    if(page==7)Button(graphicsAdvanced?"Main graphics":"Advanced...",800,24,200,40);
    if(!fitReceiver&&page==6&&WeaponOptics::Installed().enabled){
        const int h=Engine::CurrentOpticReceiver();
        const int y=firstRow+RowsPerPage()*rowHeight+4;
        Text("Weapon optic",36,y+4,220,normalFont,paper);
        if(h){
            const auto& c=WeaponOptics::Installed();
            if(c.EquippedSight(h))Button("Adjust fit",240,y,210,40);
            else Text(WeaponOptics::sights[h].name,240,y+6,240,smallFont,muted);
            Button("<",488,y,42,40);Button(WeaponOptics::sights[c.choices[h]].label,536,y,404,40,true);Button(">",946,y,42,40);
        }else Button("Customize primary",488,y,500,40);
    }else if(page==3){
        Button("This Vehicle's Camera",24,552,450,46);
    }else if(!fitReceiver&&page!=9){
        const int help=opacityDrag||Inside(opacityLeft-8,16,opacityLength+16,58)?opacityOption:drag>=0?drag:repeat>=0?repeat:hovered;
        if(help>=0){Text(options[help].label,32,550,960,normalFont,gold);Text(!strcmp(options[help].key,"turret_control")?TurretModeHelp(values[help]):options[help].help,32,580,960,smallFont,paper);}
        else {Text(page==7&&!graphicsAdvanced?"Detail / view distance: live preview; saves on release. Off = native.":"Point at an option to see what it does.",32,550,960,normalFont,gold);}
    }
    if(!fitReceiver&&PageParts()>1){
        sprintf_s(value,"Page %d / %d",pagePart+1,PageParts());Text(value,440,620,200,smallFont,muted);
        if(pagePart>0)Button("Previous",680,616,145,30);
        if(pagePart+1<PageParts())Button("Next",842,616,145,30);
    }
    if(fitReceiver){
        Button("Back to sights",24,650,200,48);Button("Reset this fit",240,650,250,48);
    }else{
        if(page!=toyPage||HasChanges())Button("Apply",24,650,200,48,HasChanges());
        Button(page==toyPage?"Reset all sizes":page==9?"Reset selected slot":page==7?"Reset this page":"Reset this tab",240,650,250,48);
    }
    Button("Close + recenter",780,650,220,48);
    }
    Text(status,24,714,974,smallFont,paper);
    Text(cameraEditor?"Point + trigger to adjust. Hold - or + to keep moving.":page==toyPage?"Point at - or + and squeeze the right trigger. B closes the menu.":fitReceiver?"Point + right trigger to adjust. B closes the menu.":"Point + right trigger. Apply saves pending choices. B closes the menu.",24,752,976,smallFont,muted);
    if(px>=0){Box(px-7,py-2,15,5,gold,255);Box(px-2,py-7,5,15,gold,255);}
    GdiFlush();
    auto* rgba=static_cast<unsigned char*>(pixels);const auto* alpha=static_cast<const unsigned char*>(alphaPixels);
    // Lift the existing alpha toward 255, preserving r156 exactly at zero.
    // Text and pointer stay opaque. Runs only when the open menu redraws.
    for(unsigned i=0;i<width*height;++i){const unsigned a=alpha[4*i];rgba[4*i+3]=(unsigned char)(a+((255-a)*opacity+50)/100);}

}
}
bool Active(){return active;}
void AtmosphereSelection(int& timeOfDay, int& weatherVisibility){
    const auto saved=Tuning();
    timeOfDay=(int)(active&&timeOption>=0&&changed[timeOption]?values[timeOption]:saved.timeOfDay);
    weatherVisibility=(int)(active&&weatherOption>=0&&changed[weatherOption]?values[weatherOption]:saved.weatherVisibility);
}
bool Open(const Runtime::Frame& f){
    if(active)return true;options=LiveOptions(count);if(count>optionCapacity||!Canvas())return false;
    ModelDetail::EndPreview();lodSavePending=false;fitReceiver=0;
    for(unsigned i=0;i<count;++i){values[i]=loaded[i]=LiveValue(i);changed[i]=false;}
    opacityOption=-1;opacityDrag=opacitySavePending=false;
    for(unsigned i=0;i<count;++i){
        if(!strcmp(options[i].section,"menu")&&!strcmp(options[i].key,"opacity_percent"))opacityOption=(int)i;
        else if(!strcmp(options[i].key,"time_of_day"))timeOption=(int)i;
        else if(!strcmp(options[i].key,"weather_visibility"))weatherOption=(int)i;
    }
    for(int i=0;i<7;++i)for(int axis=0;axis<3;++axis){
        slotOption[i][axis]=-1;char key[48];sprintf_s(key,"%s_%c",slotKeys[i],"xyz"[axis]);
        for(unsigned j=0;j<count;++j)if(!strcmp(options[j].section,"inventory_slots")&&!strcmp(options[j].key,key))slotOption[i][axis]=(int)j;
    }
    pistolChestOption=-1;for(auto& index:chestSlotOption)index=-1;
    for(unsigned j=0;j<count;++j){
        if(!strcmp(options[j].section,"inventory")&&!strcmp(options[j].key,"pistol_chest"))pistolChestOption=(int)j;
        for(int axis=0;axis<3;++axis){char key[48];sprintf_s(key,"secondary_chest_%c","xyz"[axis]);
            if(!strcmp(options[j].section,"inventory_slots")&&!strcmp(options[j].key,key))chestSlotOption[axis]=(int)j;
        }
    }
    for(int i=0;i<7;++i)for(int axis=0;axis<3;++axis){
        slotRotationOption[i][axis]=-1;const char* axes[]={"pitch","yaw","roll"};char key[64];
        sprintf_s(key,"%s_%s",slotKeys[i],axes[axis]);
        for(unsigned j=0;j<count;++j)if(!strcmp(options[j].section,"inventory_slots")&&!strcmp(options[j].key,key))slotRotationOption[i][axis]=(int)j;
    }
    for(int axis=0;axis<3;++axis){
        chestRotationOption[axis]=-1;const char* axes[]={"pitch","yaw","roll"};char key[64];sprintf_s(key,"secondary_chest_%s",axes[axis]);
        for(unsigned j=0;j<count;++j)if(!strcmp(options[j].section,"inventory_slots")&&!strcmp(options[j].key,key))chestRotationOption[axis]=(int)j;
    }
    Engine::ClearBodySlotLayoutPreview();slotPreviewVisible=false;slotDrag.Cancel();
    active=true;dirty=true;pagePart=0;graphicsAdvanced=false;Place(f);triggerWas=f.hands[1].trigger>.4f;closeWas=f.hands[1].secondary;
    chordArmed=false;chordWas=false;chordSince=lastDraw=0;frameId=0;drag=repeat=-1;px=py=-1;
    strcpy_s(status,page==toyPage?"Adjust a size with - or +.":"Choose settings, then Apply. Closing will recenter your view.");
    Log("SETTINGS44 headset menu opened");return true;
}
void Close(){
    LeaveCameraEditor();
    if(drawPrimarySince){Controls::MenuPrimaryKey(false);drawPrimarySince=0;}
    if(!active)return;SaveOpacity();SaveLod();ModelDetail::EndPreview();active=false;opacityDrag=false;slotDrag.Cancel();Engine::ClearBodySlotLayoutPreview();Runtime::HideSettingsOverlay();FreeCanvas();
    Log("SETTINGS44 headset menu closed");
}
void Input(const Runtime::Frame& f){
    if(!active||frameId==f.id)return;frameId=f.id;
    if(drawPrimarySince){
        const int result=Engine::DrawPrimaryForOptics();
        const auto elapsed=f.tick-drawPrimarySince;
        Controls::MenuPrimaryKey(result==2&&elapsed<120);
        if(result!=2||elapsed>=2000){
            drawPrimarySince=0;Controls::MenuPrimaryKey(false);
            strcpy_s(status,result==1?"Primary ready. Cycle sights to preview.":"Primary unavailable.");dirty=true;
        }
    }
    if(origin!=f.origin){Place(f);slotDrag.Cancel();drag=repeat=-1;opacityDrag=false;triggerWas=true;dirty=true;}
    const bool chord=f.hands[0].stickClick&&f.hands[1].stickClick;
    if(!f.hands[0].stickClick&&!f.hands[1].stickClick)chordArmed=true;
    if(chord&&chordArmed&&!chordWas)chordSince=f.tick;
    const bool close=f.hands[1].secondary;
    if((close&&!closeWas)||(chord&&chordArmed&&f.tick>=chordSince+600)){Close();return;}
    closeWas=close;chordWas=chord;
    if(page==6 && WeaponOptics::Installed().enabled){
        static int lastReceiver=-1;
        const int receiver=Engine::CurrentOpticReceiver();
        if(fitReceiver&&(receiver!=fitReceiver||!WeaponOptics::Installed().EquippedSight(receiver))){fitReceiver=0;dirty=true;}
        if(lastReceiver!=receiver){dirty=true;lastReceiver=receiver;}
    }
    UpdateSlotPreview(f);
    if(cameraEditor){
        VehicleCameras::View live;
        if(!Engine::VehicleCameraView(live)||strcmp(live.model,editCamera.model)||strcmp(live.seat,editCamera.seat)||
           live.slot!=editCamera.slot||live.mode!=editCamera.mode||strcmp(live.camera,editCamera.camera)){
            LeaveCameraEditor();strcpy_s(status,"Seat changed. Select This Vehicle's Camera to edit the current view.");
        }
    }
    LocatePointer(f);
    const bool pressed=f.hands[1].trigger>(triggerWas?.4f:.55f);
    if(pressed&&!triggerWas&&slotDrag.hand<0){Click(f.tick);if(!active)return;}
    if(pressed&&opacityDrag&&px>=0)SlideOpacity();
    if(pressed&&drag>=0&&px>=0)Slide((unsigned)drag);
    RepeatCamera(f.tick,pressed);
    if(pressed&&repeat>=0){
        const int row=OptionRow((unsigned)repeat);
        bool hovering=false;
        if(row>=0&&SizeRow(options[repeat]))hovering=Inside(repeatDirection<0?784:888,firstRow+row*rowHeight+3,repeatDirection<0?94:100,40);
        else if(page!=9&&row>=0)hovering=Inside(repeatDirection<0?MinusLeft((unsigned)repeat):946,firstRow+(row-pagePart*RowsPerPage())*rowHeight+5,42,40);
        if(!hovering)repeat=-1;
        else if(f.tick>=repeatAt){Step((unsigned)repeat,repeatDirection);repeatAt=f.tick+90;}
    }
    if(!pressed||px<0){drag=repeat=-1;opacityDrag=false;}triggerWas=pressed;
    if(!pressed&&lodSavePending)SaveLod();
    if(!pressed&&opacitySavePending)SaveOpacity();
}
void Present(){
    if(!active)return;
    const auto now=GetTickCount64();const bool redraw=dirty&&(!lastDraw||now-lastDraw>=33);
    if(redraw)Draw();
    if(Runtime::SettingsOverlay(pose,panelWidth,panelHeight,redraw?static_cast<const unsigned char*>(pixels):nullptr,width,height,true)){
        if(redraw){dirty=false;lastDraw=now;}
    }else{dirty=true;strcpy_s(status,"VR menu image unavailable; release and hold both clicks to close.");}
}
}}
