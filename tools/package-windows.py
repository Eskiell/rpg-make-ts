#!/usr/bin/env python3
"""Cross-build a Windows x64 template on macOS using pinned MSYS2 CLANG64 packages.

Requires Homebrew LLVM 23, LLD, Qt Base 6.12.1, CMake and Ninja. On Windows
use package-windows.ps1 instead. No MSYS2 package install scripts are run.
"""

import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile

TOOLS = Path(__file__).resolve().parent
WORK = TOOLS.parent / "build-ts/windows-build"
BUILD = WORK / "player"
SDK = WORK / "clang64"
TARGET = "windows-x86_64"
MIRROR = "https://repo.msys2.org/mingw/clang64/"
PACKAGES = TOOLS / "windows-packages.sha256"
PLUGINS = (
    "platforms/qwindows.dll", "styles/qmodernwindowsstyle.dll", "tls/qschannelbackend.dll",
    "networkinformation/qnetworklistmanager.dll", "imageformats/qgif.dll",
    "imageformats/qico.dll", "imageformats/qjpeg.dll",
)
# Only OS imports are allowed to remain unresolved in a distributed player.
SYSTEM_DLLS = set("""
advapi32 authz bcrypt comdlg32 crypt32 d3d11 d3d12 d3d9 dnsapi dwmapi dwrite dxgi
gdi32 imm32 iphlpapi kernel32 mpr mscms ncrypt netapi32 ntdll ole32 oleaut32
rpcrt4 secur32 setupapi shcore shell32 shlwapi user32 userenv usp10 uxtheme
version winhttp winmm ws2_32 wtsapi32
""".split())


def prepare_sdk():
    WORK.mkdir(parents=True, exist_ok=True)
    stamp = WORK / "installed.sha256"
    if stamp.exists() and stamp.read_bytes() != PACKAGES.read_bytes():
        raise SystemExit(f"Package versions have changed. Move {WORK} aside and retry.")
    for line in PACKAGES.read_text().splitlines():
        digest, name = line.split()
        if not re.fullmatch(r"mingw-w64-clang-x86_64-[\w+.@-]+\.pkg\.tar\.zst", name):
            raise SystemExit(f"Invalid package name: {name}")
        archive = WORK / name
        if not archive.exists():
            with tempfile.NamedTemporaryFile(dir=WORK) as download:
                subprocess.run(["curl", "--proto", "=https", "-fsSL", "--retry", "2",
                                "--max-time", "180", "-o", download.name, MIRROR + name], check=True)
                shutil.copyfile(download.name, archive)
        if hashlib.sha256(archive.read_bytes()).hexdigest() != digest:
            raise SystemExit(f"Invalid checksum, remove {archive} before retrying.")
        if not stamp.exists():
            subprocess.run(["cmake", "-E", "tar", "xf", name, "--", "clang64"], cwd=WORK, check=True)
    shutil.copyfile(PACKAGES, stamp)


def build():
    opt = Path(subprocess.check_output(["brew", "--prefix"], text=True).strip()) / "opt"
    llvm = Path(os.environ.get("LLVM_PREFIX", opt / "llvm")) / "bin"
    host_qt = Path(os.environ.get("QT_HOST_PATH", opt / "qtbase"))
    lld = shutil.which("ld.lld", path=f"{llvm}:{opt}/lld/bin:{os.environ['PATH']}")
    if not lld or not (llvm / "clang").exists():
        raise SystemExit("Install LLVM and LLD or set LLVM_PREFIX and put ld.lld on PATH.")
    resources = Path(subprocess.check_output([llvm / "clang", "--print-resource-dir"], text=True).strip())
    if resources.name != "23":
        raise SystemExit("Set LLVM_PREFIX to an LLVM 23 installation matching compiler-rt.")
    prepare_sdk()
    for qt in (host_qt, SDK):
        config = qt / "lib/cmake/Qt6/Qt6ConfigVersionImpl.cmake"
        if not config.exists() or 'set(PACKAGE_VERSION "6.12.1")' not in config.read_text():
            raise SystemExit("Set QT_HOST_PATH to a native Qt Base 6.12.1 installation.")
    # Use compiler headers from the host and target runtime libraries from MSYS2.
    resource = WORK / "resource"
    resource.mkdir(exist_ok=True)
    for path in (resources / "include", SDK / "lib/clang/23/lib"):
        link = resource / path.name
        if not link.is_symlink():
            link.symlink_to(path, target_is_directory=True)
        elif link.resolve() != path.resolve():
            raise SystemExit(f"Outdated LLVM resource link: {link}")
    # Reuse the editor's archives when available. CMake validates both hashes.
    (BUILD / "downloads").mkdir(parents=True, exist_ok=True)
    for name in ("quickjs.tar.xz", "typescript.tgz"):
        cached = WORK.parent / "downloads" / name
        if cached.exists():
            shutil.copyfile(cached, BUILD / "downloads" / name)
    env = dict(os.environ, RPG_WINDOWS_WORK=str(WORK), RPG_LLVM=str(llvm), RPG_LLD=lld)
    subprocess.run(["cmake", "-S", TOOLS.parent, "-B", BUILD, "-G", "Ninja",
                    f"-DCMAKE_TOOLCHAIN_FILE={TOOLS / 'windows-toolchain.cmake'}",
                    f"-DCMAKE_PREFIX_PATH={SDK}", f"-DQt6_DIR={SDK}/lib/cmake/Qt6",
                    f"-DQT_HOST_PATH={host_qt}", "-DCMAKE_BUILD_TYPE=Release",
                    "-DRPG_PLAYER_ONLY=ON", "-DBUILD_TESTING=OFF"], env=env, check=True)
    subprocess.run(["cmake", "--build", BUILD, "--target", "RPGPlayer"], env=env, check=True)
    return llvm / "llvm-readobj"


def package(stage, readobj):
    available = {p.name.lower(): p for p in (SDK / "bin").glob("*.dll")}
    pending = [(BUILD / "RPGPlayer.exe", "RPGPlayer.exe")]
    pending.extend((SDK / "share/qt6/plugins" / plugin, plugin) for plugin in PLUGINS)
    while pending:
        source, relative = pending.pop()
        target = stage / relative
        if target.exists():
            continue
        info = subprocess.check_output([readobj, "--file-headers", "--coff-imports", source], text=True)
        if "IMAGE_FILE_MACHINE_AMD64" not in info:
            raise SystemExit(f"Expected an AMD64 binary: {source}")
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy(source, target)
        for imported in re.findall(r"^  Name: (.+)$", info, re.MULTILINE):
            name = imported.lower()
            if name in available:
                pending.append((available[name], available[name].name))
            elif not name.startswith("api-ms-win-") and Path(name).stem not in SYSTEM_DLLS:
                raise SystemExit(f"Missing dependency of {source.name}: {name}")
    for module in ("Core", "Gui", "Widgets", "Network"):
        if not (stage / f"Qt6{module}.dll").is_file():
            raise SystemExit(f"Missing Qt6{module}.dll. Check llvm-readobj output.")
    (stage / "qt.conf").write_text("[Paths]\nPrefix=.\nPlugins=.\nLibraries=.\nBinaries=.\n")
    shutil.copyfile(BUILD / "ThirdPartyNotices.txt", stage / "ThirdPartyNotices.txt")
    licenses = stage / "licenses"
    shutil.copytree(SDK / "share/licenses", licenses)
    shutil.copyfile(next((SDK / "share/icu").glob("*/LICENSE")), licenses / "ICU.txt")
    shutil.copyfile(PACKAGES, licenses / PACKAGES.name)
    cache = (BUILD / "CMakeCache.txt").read_text()
    version = re.search(r"^CMAKE_PROJECT_VERSION:STATIC=([\d.]+)$", cache, re.MULTILINE)[1]
    metadata = {"platform": TARGET, "version": version}
    (stage / "runtime.json").write_text(json.dumps(metadata, separators=(",", ":")) + "\n")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("platforms", type=Path, nargs="?", default=WORK.parent / "platforms")
    output = parser.parse_args().platforms / TARGET
    if output.exists() or output.is_symlink():
        raise SystemExit(f"Template already exists at {output}. Choose a fresh platforms directory.")
    readobj = build()
    output.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=output.parent) as staging:
        stage = Path(staging) / TARGET
        package(stage, readobj)
        stage.rename(output)
    print(f"Created {output}")
