import io,re
import numpy as np
from PIL import Image, ImageDraw, DdsImagePlugin, TgaImagePlugin, PngImagePlugin
from mesh import parts
from game_art import resolve

def image_asset(a,path):
    return Image.open(io.BytesIO(resolve(a,path)[1]), formats=('DDS','TGA')).convert("RGBA")

def raster(a,row,materials,center=None,radius=None,black_only=False,uv_filter=None,opaque=False,lod=1):
 sections=[p for p in parts(a.require(row['meshes'][0]['path'])) if p[0]==0 and p[1]==lod and p[2] in materials]
 vertices=np.concatenate([p[3] for p in sections]);lo=vertices[:,:2].min(0);hi=vertices[:,:2].max(0)
 center=np.array(center if center is not None else (lo+hi)/2);radius=radius or max(hi-lo)/2
 size=1024;out=np.zeros((size,size,4),np.uint8)
 for gi,li,mi,v,uv,g,tri,maps in sections:
  path,data=resolve(a,maps[0]);assert data,path
  texture=np.array(Image.open(io.BytesIO(data), formats=('DDS','TGA')).convert('RGBA'));H,W=texture.shape[:2]
  xy=np.c_[(v[:,0]-center[0])/radius*size/2+size/2,size/2-(v[:,1]-center[1])/radius*size/2]
  for t in tri:
   if uv_filter and not uv_filter(uv[t]):continue
   p=xy[t];mn=np.maximum(0,np.floor(p.min(0)).astype(int));mx=np.minimum(size-1,np.ceil(p.max(0)).astype(int))
   if np.any(mx<mn):continue
   den=(p[1,1]-p[2,1])*(p[0,0]-p[2,0])+(p[2,0]-p[1,0])*(p[0,1]-p[2,1])
   if abs(den)<1e-8:continue
   xx,yy=np.meshgrid(np.arange(mn[0],mx[0]+1)+.5,np.arange(mn[1],mx[1]+1)+.5)
   aa=((p[1,1]-p[2,1])*(xx-p[2,0])+(p[2,0]-p[1,0])*(yy-p[2,1]))/den
   bb=((p[2,1]-p[0,1])*(xx-p[2,0])+(p[0,0]-p[2,0])*(yy-p[2,1]))/den;cc=1-aa-bb
   mask=(aa>=0)&(bb>=0)&(cc>=0)
   st=aa[...,None]*uv[t[0]]+bb[...,None]*uv[t[1]]+cc[...,None]*uv[t[2]]
   pixels=texture[np.minimum(H-1,(np.clip(st[...,1],0,1)*(H-1)).astype(int)),np.minimum(W-1,(np.clip(st[...,0],0,1)*(W-1)).astype(int))].copy()
   if opaque:pixels[...,3]=255
   if black_only:pixels[...,3]=np.where(pixels[...,:3].max(2)<45,pixels[...,3],0)
   dest=out[mn[1]:mx[1]+1,mn[0]:mx[0]+1];src=pixels.astype(float)/255;dst=dest.astype(float)/255;alpha=src[...,3:4]+dst[...,3:4]*(1-src[...,3:4])
   rgb=(src[...,:3]*src[...,3:4]+dst[...,:3]*dst[...,3:4]*(1-src[...,3:4]))/np.maximum(alpha,1e-9)
   merged=np.clip(np.concatenate([rgb,alpha],2)*255+.5,0,255).astype(np.uint8);dest[mask]=merged[mask]
 return Image.fromarray(out).resize((512,512),Image.Resampling.LANCZOS)

hud_files={3620:'EoTech',3622:'Reflex',3624:'Acog',3626:'M145',3628:'PKAS',3630:'Kobra',3632:'PSO1',3634:'PKA',3636:'HD33',3638:'JGM4',3640:'Prisma',23626:'ZoomSVG100'}

def hud(a,gui,layers):
    if gui==53:
        im=image_asset(a,'hud/texture/ingame/crosshair/aimpoint.tga')
        out=Image.new('RGBA',(512,512))
        out.alpha_composite(im.resize((33,38),Image.Resampling.LANCZOS),(240,237))
        return out
    pictures=layers[hud_files[gui]]
    canvas=max(308,max(max(w,h) for x,y,w,h,tex in pictures))
    out=Image.new('RGBA',(512,512))
    for x,y,w,h,tex in pictures:
        im=image_asset(a,tex).resize((round(w*512/canvas),round(h*512/canvas)),Image.Resampling.LANCZOS)
        out.alpha_composite(im,(round(256+(x-400)*512/canvas),round(256+(y-300)*512/canvas)))
    return out
def window_box(im):
 # Remove the zoom model's flat-screen housing/vignette after rasterizing
 # its original polygons. Keep the actual etched geometry and its UV colors.
 ar=np.array(im);size=im.width;c=size/2;distances=[]
 for theta in np.linspace(0,2*np.pi,64,endpoint=False)+.031:
  radius=np.arange(int(size*.08),int(size*.49));xx=np.clip((c+np.cos(theta)*radius).astype(int),0,size-1);yy=np.clip((c+np.sin(theta)*radius).astype(int),0,size-1)
  opaque=ar[yy,xx,3]>200
  # A narrow line is an etching, not the start of the opaque housing.
  candidates=[i for i in range(len(opaque)-12) if opaque[i:i+12].all()]
  if candidates:distances.append(radius[candidates[0]])
 radius=float(np.median(distances))*.85 if len(distances)>=40 else size*.49
 radius=max(size*.065,min(radius,size*.49));box=(round(c-radius),round(c-radius),round(c+radius),round(c+radius))
 return box
def mesh_window(a,row,materials,opaque=False,center=None,radius=None,constant=False):
 filt=(lambda uv:np.max(np.ptp(uv,axis=0))<.001) if constant else None
 args=dict(center=center,radius=radius,opaque=opaque,uv_filter=filt)
 im=raster(a,row,materials,**args)
 if constant:return im
 sects=[p for p in parts(a.require(row['meshes'][0]['path'])) if p[0:2]==(0,1) and p[2] in materials]
 vertices=np.concatenate([p[3] for p in sects]);lo=vertices[:,:2].min(0);hi=vertices[:,:2].max(0)
 c=np.array(center if center is not None else (lo+hi)/2);rad=radius or max(hi-lo)/2
 box=window_box(im);rad*=float(box[2]-box[0])/512
 return raster(a,row,materials,c,rad,opaque=opaque,
  uv_filter=(lambda uv:np.max(np.ptp(uv,axis=0))<.001) if row.get('marks_only') else None)
opaque_choices={'aix_as50':0,'aix_barrett_m109':0,'aix_dsr':0,'aix_g36v':0,'aix_mk14ebr':0,'aix_fs2000':0,'aix_magpul':0,'aix_sig552':1,'aix_steyr_aug':0,'aix_stg58':0,'aix_tpg1':0,'aix_vintorez':0,'wf_m98b':0,'usrif_sa80':0,'insgr_rpg':0}
# Aim marks measured on the original zoom projections. Translate the authored
# mark (cross intersection / chevron apex / SUSAT tip) onto the VR bore zero;
# do not center the bounding box of asymmetric range ladders.
anchors={'usrif_m24':(265,246),'ussni_m95_barret':(255,238),
 'gbrif_l96a1':(254,254),'sasrif_fn2000':(256,259),'insgr_rpg':(260,284),
 'aix_as50':(256,254),'aix_barrett_m109':(224,248),'aix_vintorez':(224,248),
 'aix_dsr':(255,248),'aix_g36v':(258,228),'aix_mk14ebr':(253,234),
 'aix_stg58':(236,257),'aix_tpg1':(253,246),'wf_m98b':(257,262),
 'wf_qbu88':(254,251),'wf_sv98':(263,203),'wf_tpg1':(265,246),
 'codol_type85_evolution':(265,246),'wf_qm6':(265,246)}

def optic(a,description,layers):
  name=description['name'];mod=description['mod'];gui=description['gui']
  row={'meshes':[{'path':description['mesh']}],'materials':[{'texture':t} for t in description['materials']]}
  if gui in hud_files or gui==53:im=hud(a,gui,layers)
  else:
   mats=row['materials'];assert mats,name
   # Dedicated reticle texture: this is the authored image, including its
   # range markings. Never use a guessed generic replacement.
   direct=next((m for m in mats if re.search(r'(?:riflescope_ret|ballisticscope_ret|hunterscope_ret|pks07_ret)\.dds$',m['texture'])),None)
   if direct:
    im=image_asset(a,direct['texture']).resize((512,512),Image.Resampling.LANCZOS)
    if name=='wf_sv98':
     translated=Image.new('RGBA',(512,512));translated.alpha_composite(im,(-7,53));im=translated
   else:
    if name in ['aix_barrett_m109','aix_dsr','aix_vintorez','wf_m98b','wf_qbu88'] or (name=='ussni_m82a1' and mod=='DZB2'):row['marks_only']=True
    if name in opaque_choices:
     mi=opaque_choices[name]
     if name in ['aix_fs2000','aix_magpul','aix_sig552']:
      native=raster(a,row,[mi],opaque=True).resize((86,86),Image.Resampling.LANCZOS);im=Image.new('RGBA',(512,512));im.alpha_composite(native,(213,213))
     elif name=='aix_steyr_aug':im=raster(a,row,[mi],opaque=True)
     else:im=mesh_window(a,row,[mi],opaque=True)
    elif name=='ussni_m82a1' and mod=='DZB2':im=mesh_window(a,row,[0],opaque=True)
    elif name=='wf_qbu88':im=mesh_window(a,row,[0],opaque=True)
    elif name=='gbrif_l96a1':im=mesh_window(a,row,[0],center=[-.00068,.1004],radius=.095)
    elif name=='sasrif_fn2000':im=mesh_window(a,row,[0],center=[-.00937,.1197],radius=.044)
    elif name=='ch_qjs201qmk':im=raster(a,row,[9])
    else:
     assert len(mats)>=2,name
     # In these native sniper meshes, marks are solid polygons sampling a
     # single texel; the separately UV-mapped ring is scope glass/housing.
     im=mesh_window(a,row,[1],constant=name!='ussni_m82a1')
    anchor=(269,244) if name=='ussni_m82a1' and mod=='DZB2' else anchors.get(name,(256,256))
    translated=Image.new('RGBA',(512,512));translated.alpha_composite(im,(256-anchor[0],256-anchor[1]));im=translated
  return im

def mounted(a,path,material):
  im=raster(a,{"meshes":[{"path":path}]},[material],lod=0)
  ar=np.array(im)
  ar[0,:,:]=ar[-1,:,:]=[0,0,0,255];ar[:,0,:]=ar[:,-1,:]=[0,0,0,255]
  transparent=Image.fromarray(np.where(ar[:,:,3]<8,255,0).astype('uint8')).convert('RGB')
  ImageDraw.floodfill(transparent,(256,256),(255,0,0),thresh=0)
  ta=np.array(transparent);hole=(ta[:,:,0]==255)&(ta[:,:,1]==0)
  yy,xx=np.where(hole);assert len(xx)>1000 and xx.min()>0 and xx.max()<511,(name,len(xx))
  # Native shape/color retained. Extend the opaque surround indefinitely;
  # there is no world-space rectangular edge to look around anymore.
  outside=Image.fromarray(np.where(ar[:,:,3]<8,255,0).astype('uint8')).convert('RGB')
  for p in [(1,1),(510,1),(1,510),(510,510)]:ImageDraw.floodfill(outside,p,(255,0,0),thresh=0)
  oa=np.array(outside);outer=(oa[:,:,0]==255)&(oa[:,:,1]==0);ar[outer]=[0,0,0,255]
  im=Image.fromarray(ar)
  bw,bh=xx.max()-xx.min()+1,yy.max()-yy.min()+1;cx,cy=(xx.min()+xx.max()+1)/2,(yy.min()+yy.max()+1)/2
  box=(round(cx-bw*.62),round(cy-bh*.68),round(cx+bw*.62),round(cy+bh*.68))
  im=im.crop(box).resize((768,512),Image.Resampling.LANCZOS)
  # Clamp-to-edge must stay opaque even after downsampling.
  aa=np.array(im);aa[0,:,:]=aa[-1,:,:]=[0,0,0,255];aa[:,0,:]=aa[:,-1,:]=[0,0,0,255];im=Image.fromarray(aa)
  return im
