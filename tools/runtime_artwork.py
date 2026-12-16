"""Validate public artwork slots or restore native build inputs from a local install."""
import hashlib
import json
import re
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
ART = ROOT / "installer/artwork"
HEADERS = ("LauncherArtwork", "StingerArtwork", "NativeOpticArtwork", "NativeMuzzleArtwork", "MountedSightArtwork")

def sha256(data):
    return hashlib.sha256(data).hexdigest()

def sanitize_artwork(runtime):
    """Accept only zero or the exact artwork known at each reserved offset."""
    slots = json.loads((ART / "layout.json").read_text())
    for name, slot in slots.items():
        size = slot["size"]
        for offset in slot["offsets"]:
            item = runtime[offset:offset + size]
            if len(item) != size or (any(item) and sha256(item) != slot["sha256"]):
                raise ValueError("Unrecognized native artwork layout at " + name)
            runtime[offset:offset + size] = bytes(size)
    return runtime

def verify_payload(path):
    expected = json.loads((ART / "required.json").read_text())["payload"]
    if sha256(path.read_bytes()) != expected:
        raise ValueError("Expected the reviewed distribution runtime with blank artwork and audio slots.")

def native_headers(local_runtime, output):
    slots = json.loads((ART / "layout.json").read_text())
    data = local_runtime.read_bytes()
    expected_code = re.search(r'"([0-9a-f]{64})"', (ROOT/"installer/RuntimeBuildInfo.cs").read_text()).group(1)
    pe = struct.unpack_from("<I", data, 60)[0]
    count, = struct.unpack_from("<H", data, pe+6)
    table = pe + 24 + struct.unpack_from("<H", data, pe+20)[0]
    code_hash = None
    for i in range(count):
        name,size,_,_,pos=struct.unpack_from("<8s4I",data,table+i*40)
        if name.rstrip(b"\0")==b".text":code_hash=sha256(data[pos:pos+size])
    if code_hash != expected_code:
        raise ValueError("Choose the installed runtime for this exact source release.")
    output.mkdir(parents=True,exist_ok=True)
    for header in HEADERS:
        template = (ROOT/"src/RFX"/(header+".inl")).read_text()
        pattern = r"(const (unsigned char|NativeMuzzleVertex) (\w+))\[\d+\]=\{\};"
        def fill(match):
            info=slots[match[3]]
            offset=info["offsets"][0]
            raw=data[offset:offset+info["size"]]
            if not any(raw):return match[0]
            if sha256(raw)!=info["sha256"]:raise ValueError("Unexpected local data for "+match[3])
            if match[2]=="unsigned char":
                rows=[",".join(map(str,raw[n:n+28])) for n in range(0,len(raw),28)]
            else:
                def number(v):
                    text=format(v,".9g")
                    return text+("f" if any(c in text for c in ".eE") else ".0f")
                rows=[]
                for vertex in struct.iter_unpack("<5f",raw):
                    x,y,z,u,v=map(number,vertex)
                    rows.append("{{"+",".join((x,y,z))+"},"+u+","+v+"}")
            return match[1]+"[]={\n"+",\n".join(rows)+"\n};"
        (output/(header+".inl")).write_text(re.sub(pattern,fill,template))
if __name__=="__main__":
    native_headers(Path(sys.argv[1]), ROOT/"build/native-artwork")

