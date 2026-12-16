"""Fill the reviewed runtime's reserved art slots from this PC's game only."""
from pathlib import Path
from contextlib import ExitStack
import hashlib,io,json,os,struct,sys
from PIL import Image, DdsImagePlugin, TgaImagePlugin, PngImagePlugin
from game_art import Archives
from mesh import Reader
from sights import optic,mounted
from launchers import launchers

HERE=Path(__file__).resolve().parent
def config(name):
    return json.loads((HERE/(name+".json")).read_text(encoding="utf8"))
def sha(data):
    return hashlib.sha256(data).hexdigest()

def muzzle_vertices(data):
    r=Reader(data)
    version=r.read("5I")[1]
    if version not in (6,10) or r.read("B") or r.read("II")!=(1,1):raise ValueError("Unsupported muzzle mesh")
    attrs={u:(o,t) for f,o,t,u in [r.read("4H") for _ in range(r.read("I"))] if not f}
    if r.read("I")!=4:raise ValueError("Unsupported muzzle vertex format")
    stride,count=r.read("II")
    vb=r.raw(stride*count)
    indices=r.read("H"*r.read("I"))
    return b"".join(vb[i*stride+attrs[0][0]:i*stride+attrs[0][0]+12]+vb[i*stride+attrs[5][0]:i*stride+attrs[5][0]+8] for i in indices)

def fill(game, source, destination, audit=None):
    layout=config("layout")
    owners=config("required").get("owners",{})
    buffer=bytearray(Path(source).read_bytes())
    completed=set()
    used={}
    origins={}
    def save(name,data):
        meta=layout[name]
        if isinstance(data,Image.Image):
            data=data.convert("RGBA")
            if sha(data.tobytes())!=meta["pixels"]:return False
            stream=io.BytesIO()
            data.save(stream,format="PNG")
            raw=stream.getvalue()
            if len(raw)>meta['size']:
                stream=io.BytesIO()
                data.save(stream,format="PNG",optimize=True)
                raw=stream.getvalue()
            if len(raw)>meta['size']:raise ValueError("Image exceeds reserved slot: "+name)
            data=raw.ljust(meta["size"],b"\0")
        elif len(data)!=meta["size"] or sha(data)!=meta["sha256"]:return False
        for offset in meta["offsets"]:
            if not 0<=offset<=len(buffer)-len(data):raise ValueError("Invalid artwork layout")
            buffer[offset:offset+len(data)]=data
        completed.add(name)
        origins.setdefault(name, mod)
        return True
    if sha(buffer) != config("required")["payload"]:
        raise ValueError("Unrecognized source runtime for artwork generation")
    def image_read(archives,path):
        return Image.open(io.BytesIO(archives.require(path)), formats=('DDS','TGA')).convert("RGBA")
    with ExitStack() as stack:
        for mod in ("bf2","xpack","DZB2"):
            if not (game/"mods"/mod).is_dir():continue
            a=Archives(game,mod);stack.callback(a.close)
            for row in config("muzzle"):
                n=row["id"]
                if row["source_mod"].casefold()!=mod.casefold():continue
                tex=a.get(row["texture"])
                if tex is not None:save("nativeMuzzleTexture"+str(n),tex)
                if "mesh" in row:
                    mesh=a.get(row["mesh"])
                    if mesh is not None and sha(mesh)==row["mesh_sha256"]:save("nativeMuzzleVertices"+str(n),muzzle_vertices(mesh))
            for row in config("stinger"):
                if row["symbol"] in completed:continue
                if owners and owners.get(row["symbol"]) != mod:continue
                try:save(row["symbol"],image_read(a,row["file"]))
                except FileNotFoundError:pass
            for name,im in launchers(a,config("launchers")).items():
                if "launcherArt"+name not in completed:save("launcherArt"+name,im)
            sight=config("optics")
            for index,row in enumerate(sight["rows"],1):
                name="nativeOpticArt"+str(index)
                if name in completed:continue
                if owners and owners.get(name) != mod:continue
                # Identical stock assets may be available through another mod.
                try: save(name,optic(a,row,sight["hud"]))
                except FileNotFoundError:pass
            for row in config("mounted"):
                name="mountedSightArt"+str(row["art"])
                if name in completed:continue
                if owners and owners.get(name) != mod:continue
                try:save(name,mounted(a,row["path"],row["material"]))
                except FileNotFoundError:pass
            used[mod]=a.used
    # The optional assets depend on the player's installed content. Every base
    # install must recover the stock muzzle, scope, and armored-view artwork.
    required=set(config("required").get("bf2",[]))
    if required-completed:
        raise ValueError("Missing supported base-game artwork: "+", ".join(sorted(required-completed)))
    if audit:
        Path(audit).write_text(json.dumps(dict(missing=sorted(set(layout)-completed),complete=sorted(completed),inputs=used,origins=origins),indent=2))
    Path(destination).write_bytes(buffer)
    print("Prepared "+str(len(completed))+" local artwork entries.",flush=True)

if __name__=="__main__":
    fill(Path(sys.argv[1]),Path(sys.argv[2]),Path(sys.argv[3]),sys.argv[4] if len(sys.argv)>4 else None)

