"""Assemble the offline x86 Windows artwork compiler from pinned upstream files."""
from pathlib import Path
import hashlib
import io
import json
from windows_compression import compress
import urllib.request
import zipfile

ROOT=Path(__file__).resolve().parents[1]
ART=ROOT/"installer/artwork"
BUILD=ROOT/"build"
PACKAGES=BUILD/"upstream"
STAMP=(2020,1,1,0,0,0)

def add(archive,name,data):
    entry=zipfile.ZipInfo(name,STAMP)
    entry.compress_type=zipfile.ZIP_DEFLATED
    archive.writestr(entry,data,compresslevel=9)

def package(path,url,digest):
    if path.exists() and hashlib.sha256(path.read_bytes()).hexdigest()==digest:
        return
    with urllib.request.urlopen(url,timeout=90) as response:
        data=response.read()
    if hashlib.sha256(data).hexdigest()!=digest:
        raise ValueError("Unexpected upstream checksum for "+path.name)
    path.write_bytes(data)

def build():
    BUILD.mkdir(exist_ok=True)
    PACKAGES.mkdir(exist_ok=True)
    manifest=json.loads((ROOT/"tools/art-compiler-manifest.json").read_text())
    files={}
    for item in manifest["packages"]:
        file=PACKAGES/item["file"]
        package(file,item["url"],item["sha256"])
        with zipfile.ZipFile(file) as z:
            for name in item["include"]:
                files[name]=z.read(name)
            for source,dest in item["licenses"].items():
                files[dest]=z.read(source)
            if item["file"].endswith("embed-win32.zip"):
                buf=io.BytesIO()
                with zipfile.ZipFile(io.BytesIO(z.read("python312.zip"))) as stdlib, zipfile.ZipFile(buf,"w") as slim:
                    for name in sorted(stdlib.namelist()):
                        if name in manifest["stdlib"] or name.startswith("encodings/"):
                            slim.writestr(zipfile.ZipInfo(name,STAMP),stdlib.read(name))
                files["python312.zip"]=buf.getvalue()
    files["python312._pth"]=b"python312.zip\n.\n"
    for p in sorted(ART.iterdir()):
        if p.suffix in (".py",".json"):
            files[p.name]=p.read_bytes()
    output=BUILD/"pcvr-art-compiler.zip"
    with zipfile.ZipFile(output,"w") as z:
        for name,data in sorted(files.items()):
            add(z,name,data)
    packed=output.with_suffix(".lzms")
    source=io.BytesIO()
    with zipfile.ZipFile(source,"w",compression=zipfile.ZIP_STORED) as plain:
        for name,data in sorted(files.items()):
            plain.writestr(zipfile.ZipInfo(name,STAMP),data)
    packed.write_bytes(compress(source.getvalue()))
    return packed

if __name__=="__main__":
    print(build())

