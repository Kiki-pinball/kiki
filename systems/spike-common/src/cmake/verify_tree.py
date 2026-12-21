"""Check a dependency exported without Git metadata, before executing its build files."""
from hashlib import sha256, file_digest
from pathlib import Path
import sys

def tree(root):
    result=sha256()
    entries=[]
    for item in root.rglob("*"):
        if item.is_symlink() or getattr(item,"is_junction",lambda:False)():
            raise ValueError("Redirected dependency path: "+str(item))
        if item.is_file():
            entries.append(item.relative_to(root).as_posix())
    for name in sorted(entries):
        with (root/name).open("rb") as stream:
            result.update(name.encode()+b"\0"+file_digest(stream,"sha256").digest())
    return result.hexdigest()

if __name__=="__main__":
    if tree(Path(sys.argv[1]))!=sys.argv[2]:
        raise SystemExit("Source inventory mismatch")
