#!/bin/sh
# Makes the Windows download of Brick Engine (run on Linux, in the Gameengine folder):
#
#   sh Tools/package_windows.sh            -> build/BrickEngine-Windows.zip
#
# Inside: the engine source, the Windows editor (build/windows) with its runtime DLLs, the engine's Windows
# compiler (ThirdParty/toolchain/windows-x64 - so Windows users install nothing to compile plugins), and for
# making Linux games on Windows without any Linux tools: a ready-made Linux player (build/linux) and the
# built-in plugins already compiled for Linux (build/linux/Prebuilt).
#
# Needs: mingw-w64, g++, make, libglfw3-dev, zip, python3, curl + 7z (only the first time, for the toolchain).
set -e
cd "$(dirname "$0")/.."
ENGINE=$(pwd)
JOBS=$(nproc 2>/dev/null || echo 4)

# 1. the engine's Windows compiler (downloaded and trimmed once)
[ -x ThirdParty/toolchain/windows-x64/bin/g++.exe ] || [ -f ThirdParty/toolchain/windows-x64/bin/g++.exe ] || \
    sh ThirdParty/toolchain/get_windows_toolchain.sh

# 2. the Windows editor (Release), with the toolchain's runtime DLLs next to it
rm -f build/windows/libstdc++-6.dll build/windows/libgcc_s_seh-1.dll build/windows/libwinpthread-1.dll build/windows/libssp-0.dll
make TARGET=windows CONFIG=Release -j"$JOBS"

# 3. the ready-made Linux player (Release) and the GLFW it uses
make TARGET=linux CONFIG=Release -j"$JOBS"
strip --strip-debug build/linux/BrickEditor
GLFW_DIR=$(pkg-config --variable=libdir glfw3 2>/dev/null || true)
GLFW=$(LD_LIBRARY_PATH="$GLFW_DIR" ldd build/linux/BrickEditor | awk '/libglfw\.so\.3 =>/ && $3 ~ /^\// {print $3; exit}')
if [ -n "$GLFW" ]; then [ "$GLFW" -ef build/linux/libglfw.so.3 ] || cp -L "$GLFW" build/linux/libglfw.so.3; else echo "warning: GLFW not found - Linux games from Windows will need libglfw3 installed"; fi

# 4. the template's C++ (built-in plugins + sample scripts) compiled for Linux, plus the list of the sources they
#    were built from (the Build window on Windows uses them when a project's C++ is exactly these)
rm -rf build/linux/PrebuiltWork build/linux/Prebuilt
mkdir -p build/linux/PrebuiltWork build/linux/Prebuilt
cp -R Templates/NewProject/Plugins Templates/NewProject/Assets build/linux/PrebuiltWork/
(cd build/linux/PrebuiltWork && make -f "$ENGINE/Tools/Project.mk" ENGINE_DIR="$ENGINE" TARGET=linux CONFIG=Release \
    BUILD=out OBJ=obj -j"$JOBS" all)
for f in Plugins.so GameScripts.so; do
    [ -f "build/linux/PrebuiltWork/out/$f" ] && cp "build/linux/PrebuiltWork/out/$f" build/linux/Prebuilt/ && strip --strip-debug "build/linux/Prebuilt/$f"
done
python3 - "$ENGINE/Templates/NewProject" > build/linux/Prebuilt/Plugins.sources <<'PY'
import os, sys
root = sys.argv[1]
def fnv(data):
    h = 1469598103934665603
    for b in data:
        h ^= b
        h = (h * 1099511628211) & 0xFFFFFFFFFFFFFFFF
    return "%016x" % h
def listed(rel):     # what the editor compiles: everything under Plugins/, C++ files under Assets/
    return rel.startswith("Plugins/") or rel.endswith((".cpp", ".h", ".hpp"))
for top in ("Plugins", "Assets"):
  for dirpath, dirs, files in os.walk(os.path.join(root, top)):
    dirs.sort()
    for f in sorted(files):
        p = os.path.join(dirpath, f)
        rel = os.path.relpath(p, root).replace(os.sep, "/")
        if not listed(rel): continue
        data = open(p, "rb").read()
        print(fnv(data), len(data), rel)
PY
rm -rf build/linux/PrebuiltWork

# 5. the zip
STAGE=build/package/BrickEngine
rm -rf build/package
mkdir -p "$STAGE"
tar --exclude=./build --exclude=./tmp --exclude='./ThirdParty/ffmpeg/src' --exclude='./ThirdParty/ffmpeg/obj-*' \
    --exclude='./ThirdParty/ffmpeg/bin/linux-x64' --exclude='./ThirdParty/toolchain/downloads' \
    --exclude='./ThirdParty/toolchain/unpack' --exclude='./ThirdParty/toolchain/windows-x64' --exclude='*/tmp' \
    --exclude='*.o' --exclude='*.d' --exclude=./imgui.ini -cf - . | tar -xf - -C "$STAGE"
# the compiler as it is - its startup files are .o files too, so it's copied without the filters above
cp -R ThirdParty/toolchain/windows-x64 "$STAGE/ThirdParty/toolchain/"
mkdir -p "$STAGE/build/windows" "$STAGE/build/linux/Prebuilt"
for f in BrickEditor.exe BrickEditor.def libBrickEditor.a brick_glslang.dll libstdc++-6.dll libgcc_s_seh-1.dll \
         libwinpthread-1.dll libssp-0.dll ffmpeg.exe ffprobe.exe BrickLauncher.exe; do
    [ -f "build/windows/$f" ] && cp "build/windows/$f" "$STAGE/build/windows/"
done
for f in ffmpeg.exe ffprobe.exe; do
    [ -f "ThirdParty/ffmpeg/bin/windows-x64/$f" ] && cp "ThirdParty/ffmpeg/bin/windows-x64/$f" "$STAGE/build/windows/"
done
cp build/linux/BrickEditor "$STAGE/build/linux/"
cp build/linux/BrickLauncher "$STAGE/build/linux/"          # encrypted Linux games' launcher
[ -f build/linux/libglfw.so.3 ] && cp build/linux/libglfw.so.3 "$STAGE/build/linux/"
cp build/linux/Prebuilt/* "$STAGE/build/linux/Prebuilt/"
cat > "$STAGE/build/windows/START_HERE.txt" <<'TXT'
Brick Engine for Windows
========================

Run BrickEditor.exe (in this folder). Nothing else to install.

Keep it inside the BrickEngine folder: compiling your projects' C++ uses the engine's files two folders up
(Engine/, Tools/, ThirdParty/ - including its own C++ compiler in ThirdParty/toolchain/windows-x64).

Build > Build Game... (Ctrl+B) makes Windows games, and Linux games too: projects that use the built-in
components and Lua need nothing extra; only a project with its own C++ code needs WSL to compile that for Linux.

More: README.md, docs/MANUAL.md, LICENSE and THIRD_PARTY_LICENSES.md in the BrickEngine folder.
TXT
(cd build/package && rm -f ../BrickEngine-Windows.zip && zip -qr -9 ../BrickEngine-Windows.zip BrickEngine)
rm -rf build/package
ls -l build/BrickEngine-Windows.zip
