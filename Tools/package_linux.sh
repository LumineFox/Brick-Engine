#!/bin/sh
# package_linux.sh - makes the Linux download: build/BrickEngine-Linux-<version>.zip
#
# The editor needs the engine folder around it to compile a project's C++ (Engine/ headers, Tools/Project.mk,
# ThirdParty/ headers), so the download is the whole engine folder with a ready-built editor in build/:
#   BrickEngine/build/BrickEditor        <- run this
#   BrickEngine/Engine, Tools, ThirdParty, Templates, Editor ...
# zip keeps the "can run" permission on the editor, ffmpeg and ffprobe (unzip and Linux file managers restore it).
#
# Run from the engine folder on Linux:   sh Tools/package_linux.sh
set -e
cd "$(dirname "$0")/.."
ENGINE=$(pwd)
VERSION=$(sed -n 's/^#define BRICK_ENGINE_VERSION "\(.*\)"/\1/p' Engine/Core/Version.h)
NAME="BrickEngine-Linux-$VERSION"

# 1. the editor (Release)
make CONFIG=Release -j"$(nproc)"
strip --strip-debug build/BrickEditor

# 2. the engine folder, without build leftovers and without the Windows-only parts
STAGE=build/package-linux/BrickEngine
rm -rf build/package-linux
mkdir -p "$STAGE/build"
tar --exclude=./build --exclude=./tmp --exclude=./.git --exclude='./ThirdParty/ffmpeg/src' \
    --exclude='./ThirdParty/ffmpeg/obj-*' \
    --exclude='./ThirdParty/toolchain/downloads' --exclude='./ThirdParty/toolchain/unpack' \
    --exclude='./ThirdParty/toolchain/windows-x64' --exclude='*/tmp' \
    --exclude='*.o' --exclude='*.d' --exclude=./imgui.ini -cf - . | tar -xf - -C "$STAGE"

# 3. the ready-built editor and what it loads from its own folder
cp build/BrickEditor "$STAGE/build/"
for f in libbrick_glslang.so ffmpeg ffprobe BrickLauncher; do
    [ -f "build/$f" ] && cp "build/$f" "$STAGE/build/"
done
# GLFW next to the editor (it looks in its own folder first), so it starts without GLFW installed. The engine's
# own (ThirdParty/glfw/linux-x64, X11 + Wayland) is already there; otherwise the system's one is copied.
if [ -f build/libglfw.so.3 ]; then
    cp build/libglfw.so.3 "$STAGE/build/"
else
    GLFW_DIR=$(pkg-config --variable=libdir glfw3 2>/dev/null || true)
    GLFW=$(LD_LIBRARY_PATH="$GLFW_DIR" ldd build/BrickEditor | awk '/libglfw\.so\.3 =>/ && $3 ~ /^\// {print $3; exit}')
    if [ -n "$GLFW" ]; then cp -L "$GLFW" "$STAGE/build/libglfw.so.3"; else echo "warning: GLFW not found - users will need libglfw3 installed"; fi
fi

cat > "$STAGE/START_HERE.txt" <<TXT
Brick Engine $VERSION for Linux
==============================

Run build/BrickEditor (keep it in this folder - it uses the Engine, Tools and ThirdParty folders here
to compile your projects' C++).

To compile C++ plugins and scripts you need g++ and make (Lua scripts need nothing):
    Debian / Ubuntu:  sudo apt install g++ make
    Fedora:           sudo dnf install gcc-c++ make
    Arch:             sudo pacman -S gcc make

Projects go to BrickProjects next to this folder unless you pick another place.
Licenses: LICENSE (the engine) and THIRD_PARTY_LICENSES.md (the libraries it uses).
TXT

# 4. the archive
rm -f "build/$NAME.zip"
(cd build/package-linux && mv BrickEngine "$NAME" && zip -qr -9 -y "../$NAME.zip" "$NAME")
rm -rf build/package-linux
echo "Made build/$NAME.zip ($(du -h "build/$NAME.zip" | cut -f1))"
