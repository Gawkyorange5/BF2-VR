bool cameraEditor=false;
int cameraStep=1,cameraRepeat=-1,cameraDirection=0;
ULONGLONG cameraNext=0;
VehicleCameras::View editCamera{};
constexpr int cameraY=230,cameraSpacing=44;
const char* cameraAxes[]={"Right / left","Height","Forward / back","Turn right / left","Tilt up / down","Roll right / left"};
constexpr float cameraMeters[]={.01f,.05f,.25f},cameraDegrees[]={.5f,2.f,10.f};
void LeaveCameraEditor(){
    if(cameraEditor)Engine::CancelVehicleCameraPreview();
    cameraEditor=false;cameraRepeat=-1;dirty=true;
}
void DrawCameraEditor(){
    auto& p=editCamera.placement;
    char line[256];
    sprintf_s(line,"%s   /   %s",editCamera.modelLabel,editCamera.seatLabel);
    Text(line,32,138,965,normalFont,gold);
    if(editCamera.slot>=0)sprintf_s(line,"%s   /   Slot %d",VehicleCameras::ModeName(editCamera.mode),editCamera.slot+1);
    else sprintf_s(line,"%s   /   %.64s",VehicleCameras::ModeName(editCamera.mode),editCamera.camera);
    Text(line,32,181,620,smallFont,paper);
    Button(p.enabled?"Custom view   On":"Custom view   Off",706,177,281,40,p.enabled);
    for(int i=0;i<7;++i){
        const int y=cameraY+i*cameraSpacing;
        Box(24,y,976,40,Inside(24,y,976,40)?panelColor:wellColor,145);
        Text(i<6?cameraAxes[i]:"Adjustment step",36,y+4,410,normalFont,paper);
        if(i<6)sprintf_s(line,i<3?"%+.2f m":"%+.1f deg",p.value[i]);
        else sprintf_s(line,"%.0f cm   /   %.1f deg",cameraMeters[cameraStep]*100,cameraDegrees[cameraStep]);
        Text(line,438,y+4,260,normalFont,gold);
        Button("-",730,y,116,40);Button("+",868,y,118,40);
    }
    Button("Face forward + level with vehicle",24,550,600,45);
    Button("Apply & Save",24,650,225,48,true);Button("Reset Camera",266,650,228,48);Button("Back to Vehicles",729,650,271,48);
}
int CameraDirection(int row){
    const int y=cameraY+row*cameraSpacing;
    return Inside(730,y,116,40)?-1:Inside(868,y,118,40)?1:0;
}
void MoveCamera(int row,int direction){
    auto& p=editCamera.placement;
    if(row==6)cameraStep=std::max(0,std::min(2,cameraStep+direction));
    else{
        p.enabled=true;float& v=p.value[row];
        if(row<3)v=std::max(-100.f,std::min(100.f,v+direction*cameraMeters[cameraStep]));
        else v=std::remainder(v+direction*cameraDegrees[cameraStep],360.f);
        Engine::PreviewVehicleCamera(editCamera);
        strcpy_s(status,"Live preview. Apply & Save keeps this view.");
    }
    dirty=true;
}
void ClickCameraEditor(ULONGLONG now){
    if(Inside(729,650,271,48)){LeaveCameraEditor();return;}
    for(int row=0;row<7;++row){
        int d=CameraDirection(row);if(!d)continue;
        MoveCamera(row,d);
        if(row<6){cameraRepeat=row;cameraDirection=d;cameraNext=now+390;}
        return;
    }
    if(Inside(24,650,225,48)||Inside(266,650,228,48)){
        bool reset=Inside(266,650,228,48);
        if(Engine::SaveVehicleCamera(editCamera,reset)){
            Engine::VehicleCameraView(editCamera);
            strcpy_s(status,reset?"Original camera restored for this seat and view.":"Camera saved for this vehicle, seat and view.");
        }else strcpy_s(status,"Could not save this camera. Check the game folder write access.");
    }else if(Inside(24,550,600,45)){
        auto& p=editCamera.placement;p.enabled=p.level=true;
        p.value[3]=p.value[4]=p.value[5]=0;Engine::PreviewVehicleCamera(editCamera);
    }else if(Inside(706,177,281,40)){
        editCamera.placement.enabled=!editCamera.placement.enabled;Engine::PreviewVehicleCamera(editCamera);
    }
    dirty=true;
}
void RepeatCamera(ULONGLONG now,bool pressed){
    if(cameraRepeat<0)return;
    if(!pressed||CameraDirection(cameraRepeat)!=cameraDirection){cameraRepeat=-1;return;}
    if(now<cameraNext)return;
    MoveCamera(cameraRepeat,cameraDirection);cameraNext=now+90;
}

