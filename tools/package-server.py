#!/usr/bin/env python3
"""Make a source kit for a Linux VPS without local credentials, exports or saves."""

from pathlib import Path
import re
import tarfile

root = Path(__file__).resolve().parents[1]
version = re.search(r"project\(RPGMakeTS VERSION ([\d.]+)", (root / "CMakeLists.txt").read_text())[1]
name = f"rpg-make-ts-server-{version}"
target = root / "build-ts" / f"{name}-linux.tar.gz"
target.parent.mkdir(exist_ok=True)
files = (root / "cmake/ServerFiles.txt").read_text().splitlines()
files.extend(str(path.relative_to(root)) for path in (root / "scripts").glob("*.ts"))


def metadata(info):
    info.uid = info.gid = 0
    info.uname = info.gname = ""
    info.mode = 0o755 if info.name.endswith(("/manage.sh", "/panel.py")) else 0o644
    return info


with tarfile.open(target, "w:gz") as archive:
    for relative in sorted(files):
        path = root / relative
        if not path.is_file() or path.resolve() != path:
            raise ValueError(f"Expected a regular source file at {relative}")
        archive.add(path, arcname=f"{name}/{relative}", recursive=False, filter=metadata)
print(target)
