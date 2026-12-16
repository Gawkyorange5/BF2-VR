"""Read original image and mesh inputs from the owner's installed archives."""
from pathlib import Path
import hashlib
import json
import zipfile

def normalize(name):
    return name.replace("\\","/").lower().removeprefix("objects/")

class Archives:
    def __init__(self, game, mod):
        self.game = Path(game).resolve()
        self.mods = self.game / "mods"
        self.root = self.mods / mod
        self.archives = []
        self.entries = {}
        self.basenames = {}
        self.used = {}
        try:
            self._index(mod)
        except BaseException:
            self.close()
            raise

    def _index(self, mod):
        allowed = json.loads(Path(__file__).with_name("inputs.json").read_text(encoding="utf8"))[mod]
        opened = {}
        for key, row in allowed.items():
            path = (self.game / row["archive"]).resolve()
            if not path.is_relative_to(self.mods) or not path.is_file():
                continue
            if path not in opened:
                archive = zipfile.ZipFile(path)
                self.archives.append(archive)
                opened[path] = (archive, {i.filename.casefold(): i for i in archive.infolist()})
            archive, entries = opened[path]
            info = entries.get(row["entry"].casefold())
            if info is None or info.file_size > 32_000_000:
                continue
            self.entries[key] = (archive, info, row["sha256"])
            self.basenames.setdefault(key.rsplit("/",1)[-1],set()).add(key)

    def close(self):
        for z in self.archives:z.close()

    def get(self,name):
        item=self.entries.get(normalize(name))
        if item is None:return None
        z,info,expected=item
        data=z.read(info)
        if hashlib.sha256(data).hexdigest() != expected: return None
        self.used[normalize(name)]=dict(archive=Path(z.filename).relative_to(self.game).as_posix(),entry=info.filename,sha256=hashlib.sha256(data).hexdigest())
        return data

    def require(self,name):
        data=self.get(name)
        if data is None:raise FileNotFoundError(name)
        return data

def resolve(a,path):
    data=a.get(path)
    if data is not None:return path,data
    leaf=normalize(path).rsplit("/",1)[-1]
    possible=a.basenames.get(leaf,set())
    if len(possible)==1:
        actual=next(iter(possible))
        return actual,a.require(actual)
    raise FileNotFoundError(path)

