import numpy as np
import io
from PIL import Image, DdsImagePlugin, TgaImagePlugin, PngImagePlugin
from mesh import parts

def launchers(a,definitions):
    art={}
    def img(name):
        path='hud/texture/'+name.lower().replace('\\','/')
        data=a.get(path)
        if not data:path=path[:-4]+'.tga';data=a.get(path)
        
        if data is None: raise FileNotFoundError(path)
        return Image.open(io.BytesIO(data), formats=('DDS','TGA')).convert('RGBA')
    def zoom(name,tex):
        path=next(e['path'] for e in definitions[name]['maps'] if e['map'].lower().endswith(tex.lower()))
        data=a.get(path);
        if data is None: raise FileNotFoundError(path)
        return Image.open(io.BytesIO(data), formats=('DDS','TGA')).convert('RGBA')
    def square(im,size=512):return im.resize((size,size),Image.Resampling.LANCZOS)
    def blend(*images):
        out=Image.new('RGBA',(512,512))
        for im in images:out.alpha_composite(square(im))
        return out
    def native_mesh_reticle(name,mi):
        # Offline raster of the original zoom model's etched reticle geometry.
        # Uses native UVs and alpha, excluding the other material (scope housing).
        _,_,_,v,uv,groups,tri,maps=next(s for s in parts(a.require(definitions[name]['mesh'])) if s[:3]==(0,1,mi))
        texture=np.array(zoom(name,maps[0]));H,W=texture.shape[:2];size=512
        lo=v[:,:2].min(0);hi=v[:,:2].max(0);c=(lo+hi)/2;span=max(hi-lo)*1.04
        # MGL's narrow reticle geometry is intentionally narrower than its lens.
        xy=np.c_[(v[:,0]-c[0])/span*size+size/2,size/2-(v[:,1]-c[1])/span*size]
        out=np.zeros((size,size,4),np.uint8)
        for t in tri:
            p=xy[t];umin=np.maximum(0,np.floor(p.min(0)).astype(int));umax=np.minimum(size-1,np.ceil(p.max(0)).astype(int))
            if np.any(umax<umin):continue
            xx,yy=np.meshgrid(np.arange(umin[0],umax[0]+1)+.5,np.arange(umin[1],umax[1]+1)+.5)
            den=(p[1,1]-p[2,1])*(p[0,0]-p[2,0])+(p[2,0]-p[1,0])*(p[0,1]-p[2,1])
            if abs(den)<1e-10:continue
            aa=((p[1,1]-p[2,1])*(xx-p[2,0])+(p[2,0]-p[1,0])*(yy-p[2,1]))/den
            bb=((p[2,1]-p[0,1])*(xx-p[2,0])+(p[0,0]-p[2,0])*(yy-p[2,1]))/den;cc=1-aa-bb;mask=(aa>=0)&(bb>=0)&(cc>=0)
            st=aa[...,None]*uv[t[0]]+bb[...,None]*uv[t[1]]+cc[...,None]*uv[t[2]]
            pixels=texture[np.minimum(H-1,(np.clip(st[...,1],0,1)*(H-1)).astype(int)),np.minimum(W-1,(np.clip(st[...,0],0,1)*(W-1)).astype(int))]
            if name=='mohammed_at_metis_m':
                # The same material also draws a tinted glass disc. Preserve the
                # native black etching, letting the live scene replace that disc.
                pixels=pixels.copy();pixels[...,3]=np.where((st[...,1]>=.32)&(pixels[...,:3].max(2)<40),pixels[...,3],0)
            dest=out[umin[1]:umax[1]+1,umin[0]:umax[0]+1]
            # Multiple native polygons overlap; transparent glass must not erase
            # previously rasterized etched marks.
            src=pixels.astype(float)/255;dst=dest.astype(float)/255;alpha=src[...,3:4]+dst[...,3:4]*(1-src[...,3:4])
            rgb=(src[...,:3]*src[...,3:4]+dst[...,:3]*dst[...,3:4]*(1-src[...,3:4]))/np.maximum(alpha,1e-9)
            merged=np.clip(np.concatenate([rgb,alpha],2)*255+.5,0,255).astype(np.uint8);dest[mask]=merged[mask]
        return Image.fromarray(out)

    try:
        art['Sraw']=square(img('ingame/crosshair/fgm142_rds.dds'))
    except FileNotFoundError:
        pass

    try:
        art['At4']=square(zoom('at4_m136','30k_m136at4hud.dds'))
    except FileNotFoundError:
        pass

    try:
        art['Pf89']=square(zoom('ch_pf89','crosshair.dds'))
    except FileNotFoundError:
        pass

    try:
        art['Pf98']=square(zoom('ch_pf98','crosshair.dds'))
    except FileNotFoundError:
        pass

    try:
        art['Metis']=native_mesh_reticle('mohammed_at_metis_m',1)
    except FileNotFoundError:
        pass

    try:
        art['Maaws']=square(zoom('sec_at_m3_maaws','at_reticle.dds'))
    except FileNotFoundError:
        pass

    try:
        art['M32']=square(zoom('m32_mgl','ugl_reticle.dds'))
    except FileNotFoundError:
        pass

    try:
        art['Mgl']=native_mesh_reticle('aix_mgl140',0)
    except FileNotFoundError:
        pass

    try:
        art['Xm25']=square(img('ingame/crosshair/hkxm25_rds.dds'))
    except FileNotFoundError:
        pass

    try:
        art['Xm53']=blend(img('ingame/crosshair/pka_ret.dds'),img('ingame/crosshair/pka_rds.dds'))
    except FileNotFoundError:
        pass

    try:
        art['Stiletto']=blend(img('ingame/crosshair/prisma_ret.dds'),img('ingame/crosshair/prisma_rds.dds'))
        # Original EOTech node is 52px across vs a 308px zoom reticle canvas.
    except FileNotFoundError:
        pass

    try:
        im=Image.new('RGBA',(512,512));small=img('ingame/crosshair/eotech_ret.dds').resize((86,86),Image.Resampling.LANCZOS);im.alpha_composite(small,(213,213));art['Eotech']=im
    except FileNotFoundError:
        pass

    try:
        art['Pld']=square(zoom('bf4_pld','scopetexture_c.dds'))
    except FileNotFoundError:
        pass

    try:
        for n,fn in [('Igla','crosshair'),('IglaTrack','lockBox'),('IglaLock','locked')]:
            im=img('ingame/vehicles/icons/hud/land/tunguska/'+fn+'.dds');ar=np.array(im).copy();ar[:,:,:3]=(ar[:,:,:3]*np.array([.925,.424,.267])).astype(np.uint8);art[n]=Image.fromarray(ar)
    except FileNotFoundError:
        pass

    try:
        art['IglaState']=img('ingame/vehicles/icons/hud/land/tunguska/missileLock.dds')
    except FileNotFoundError:
        pass

    try:
        for n in ['GroundTrack','GroundLock']:art[n]=img('ingame/vehicles/icons/hud/air/attack/viper/viperglock.dds')
    except FileNotFoundError:
        pass

    try:
        for n,fn in [('JavelinTop','Javelin_fame_top'),('JavelinDirect','Javelin_fame_dir')]:
            # Letterbox the native 1068x600 canvas without distorting indicators.
            out=Image.new('RGBA',(512,512),(0,0,0,255));frame=img('ingame/weapons/icons/hud/javelin/'+fn+'.dds').resize((500,281),Image.Resampling.LANCZOS)
            out.paste(frame,(6,115));art[n]=out
    except FileNotFoundError:
        pass

    try:
        for n,fn in [('JavelinTrack','javelinlockBox02'),('JavelinLock','javelinlockBoxLocked02')]:
            art[n]=img('ingame/weapons/icons/hud/javelin/'+fn+'.dds')
        # Independent status layers preserve the original frame coordinates. Runtime
        # chooses visibility from native flags and confirmed seeker state, not timers.
    except FileNotFoundError:
        pass

    try:
        for n,fn,pos in [('JavelinSeek','seek_ind',(716,1)),('JavelinHeat','nofire_ind',(715,481)),('JavelinClip','clu_ind',(134,238)),('JavelinBattery','clubat_ind',(134,383))]:
            out=Image.new('RGBA',(512,512));tile=img('ingame/weapons/icons/hud/javelin/'+fn+'.dds').resize((52,52),Image.Resampling.LANCZOS)
            out.alpha_composite(tile,(6+round(pos[0]*500/1068),115+round(pos[1]*281/600)));art[n]=out
        atlas=Image.new('RGBA',(1024,1024))
        for i,n in enumerate(['JavelinSeek','JavelinHeat','JavelinClip','JavelinBattery']):atlas.paste(art.pop(n),((i%2)*512,(i//2)*512))
        art['JavelinStates']=atlas
    except FileNotFoundError:
        pass

    try:
        im=Image.new('RGBA',(512,512))
        for fn,x in [('m203CrosshairLeft',226),('m203CrosshairRight',258)]:
            tile=img('ingame/weapons/icons/hud/m16m203/'+fn+'.dds').resize((27,106),Image.Resampling.LANCZOS);im.alpha_composite(tile,(x,254))
        art['Underbarrel']=im
    except FileNotFoundError:
        pass

    def enlarge(image, background):
        result = Image.new("RGBA", (512, 512), background)
        frame = image.crop((65, 110, 447, 402)).resize((492, 376), Image.Resampling.LANCZOS)
        result.paste(frame, (10, 68))
        return result

    for name in ("JavelinTop", "JavelinDirect"):
        if name in art:
            art[name] = enlarge(art[name], (0, 0, 0, 255))
    if "JavelinStates" in art:
        source = art["JavelinStates"]
        atlas = Image.new("RGBA", (1024, 1024))
        for i in range(4):
            x, y = (i % 2) * 512, (i // 2) * 512
            tile = source.crop((x, y, x + 512, y + 512))
            atlas.paste(enlarge(tile, (0, 0, 0, 0)), (x, y))
        art["JavelinStates"] = atlas
    try:
        art["Connection"] = img("Ingame/Weapons/Icons/Hud/Predator/AT_crosshair.tga")
    except FileNotFoundError:
        pass
    return art
