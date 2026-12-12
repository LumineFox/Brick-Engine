# =============================================================================
#  Makefile  -  Builds the editor:  build/BrickEditor  (Linux)  /  build/BrickEditor.exe (Windows)
#
#    make            debug build (fast to compile, easy to debug)
#    make release    optimized build
#    make clean
#    make run        build + start the project launcher
#
#  Needs: g++ / gcc, make (GLFW comes with the engine: ThirdParty/glfw/linux-x64)
#    Arch:    sudo pacman -S base-devel
#    Fedora:  sudo dnf install gcc-c++ make
#    Debian / Ubuntu:  sudo apt install build-essential
#    (without ThirdParty/glfw/linux-x64 the system's GLFW 3.4+ is used: libglfw3-dev / glfw-devel / glfw)
#  (ufbx, the FBX reader, is compiled as C, always with -O2 because it's big)
#    Windows: MSYS2 "MinGW x64" shell:
#             pacman -S mingw-w64-x86_64-gcc mingw-w64-x86_64-glfw make
#             then run:  mingw32-make
#
#  The project code (Plugins/ + Assets/) is NOT built here - the editor builds
#  it with Tools/Project.mk into each project's tmp/ folder.
# =============================================================================

APP      := BrickEditor
CONFIG   ?= Debug

# ---- Target ---------------------------------------------------------------------
#   make                  for this computer's OS -> build/
#   make TARGET=windows   from Linux: a Windows BrickEditor.exe with MinGW -> build/windows/
#                         (Debian/Ubuntu: sudo apt install mingw-w64). It's what the Build window
#                         uses to make Windows games; GLFW and Lua come from ThirdParty/ (nothing else needed).
TARGET ?= native
ifeq ($(OS),Windows_NT)
    WINDOWS := 1
    OUT_DIR := build
else ifeq ($(TARGET),windows)
    WINDOWS := 1
    CROSS   := 1
    MINGW   := x86_64-w64-mingw32-
    # the posix thread model is the one with std::thread
    CXX     := $(if $(shell command -v $(MINGW)g++-posix),$(MINGW)g++-posix,$(MINGW)g++)
    CC      := $(if $(shell command -v $(MINGW)gcc-posix),$(MINGW)gcc-posix,$(MINGW)gcc)
    DLLTOOL := $(MINGW)dlltool
    OUT_DIR := build/windows
    ifeq ($(shell command -v $(CXX)),)
        $(error MinGW not found - install it: Debian/Ubuntu "sudo apt install mingw-w64", Arch "sudo pacman -S mingw-w64-gcc", Fedora "sudo dnf install mingw64-gcc-c++")
    endif
else ifeq ($(TARGET),linux)
    # the ready-made Linux player that the Windows download carries (Linux games made on Windows; see
    # Tools/package_windows.sh), or one built through WSL
    OUT_DIR := build/linux
else
    OUT_DIR := build
endif
OBJ_DIR  := $(OUT_DIR)/obj/$(CONFIG)

# ---- Sources --------------------------------------------------------------------
ENGINE_SRCS := $(wildcard Engine/Core/*.cpp Engine/Scene/*.cpp Engine/Graphics/*.cpp \
                          Engine/Rendering/*.cpp Engine/Project/*.cpp Engine/Platform/*.cpp \
                          Engine/Scripting/*.cpp Engine/Audio/*.cpp Engine/Media/*.cpp Engine/Animation/*.cpp)
EDITOR_SRCS := $(wildcard Editor/*.cpp Editor/Panels/*.cpp Editor/Android/*.cpp)
IMGUI_SRCS  := ThirdParty/imgui/imgui.cpp ThirdParty/imgui/imgui_draw.cpp \
               ThirdParty/imgui/imgui_tables.cpp ThirdParty/imgui/imgui_widgets.cpp \
               ThirdParty/imgui/imgui_demo.cpp ThirdParty/imgui/misc/cpp/imgui_stdlib.cpp \
               ThirdParty/imgui/backends/imgui_impl_glfw.cpp \
               ThirdParty/imgui/backends/imgui_impl_opengl3.cpp \
               ThirdParty/ImGuizmo/ImGuizmo.cpp
C_SRCS      := ThirdParty/ufbx/ufbx.c
# Optional: Lua 5.4 compiled into the editor. Put the "src" folder of the Lua source
# (lua.org) at ThirdParty/lua/src and it is used; otherwise the system's Lua 5.4 is loaded at runtime.
LUA_SRCS    := $(filter-out ThirdParty/lua/src/lua.c ThirdParty/lua/src/luac.c,$(wildcard ThirdParty/lua/src/*.c))
C_SRCS      += $(LUA_SRCS)

# ---- Platform: only the folder for this OS is compiled --------------------------
ifeq ($(WINDOWS),1)
    PLATFORM_SRCS := $(wildcard Engine/Platform/Windows/*.cpp)
    EXE           := $(OUT_DIR)/$(APP).exe
    ifeq ($(CROSS),1)
        # GLFW compiled from ThirdParty/glfw (its Win32 backend) - no Windows GLFW install needed
        GLFW_C_SRCS := $(wildcard ThirdParty/glfw/src/*.c)
        GLFW_CFLAGS := -IThirdParty/glfw/include
        GLFW_LIBS   :=
    else
        GLFW_C_SRCS :=
        GLFW_CFLAGS :=
        GLFW_LIBS   := -lglfw3
    endif
    LUA_CFLAGS    :=
    PLATFORM_LIBS := -lopengl32 -lgdi32 -ldwmapi -ldbghelp -lshell32 -limm32 -lwinmm -ladvapi32 -luser32 -lpsapi -lole32 -luuid -lwinhttp
    # Export engine functions so project Plugins/GameScripts DLLs can call them. The .def lists them:
    # the Build window makes an import library from it for a game's own .exe name.
    PLATFORM_LDFLAGS := -Wl,--export-all-symbols -Wl,--out-implib,$(OUT_DIR)/lib$(APP).a -Wl,--output-def,$(OUT_DIR)/$(APP).def
    GLSLANG_LIB   := brick_glslang.dll
    GLSLANG_SRC   := ThirdParty/glslang/bin/windows-x64/$(GLSLANG_LIB)
else
    PLATFORM_SRCS := $(wildcard Engine/Platform/Linux/*.cpp)
    EXE           := $(OUT_DIR)/$(APP)
    # GLFW: the engine's own (ThirdParty/glfw/linux-x64: X11 + Wayland, copied next to the editor) when it's there,
    # otherwise the system's. Rebuild it with ThirdParty/glfw/build_linux.sh.
    GLFW_BUNDLED  := $(wildcard ThirdParty/glfw/linux-x64/libglfw.so.3)
    ifneq ($(GLFW_BUNDLED),)
        GLFW_CFLAGS := -IThirdParty/glfw/include
        GLFW_LIBS   := $(GLFW_BUNDLED)
        GLFW_OUT    := $(OUT_DIR)/libglfw.so.3
    else
        GLFW_CFLAGS := $(shell pkg-config --cflags glfw3 2>/dev/null)
        GLFW_LIBS   := $(shell pkg-config --libs glfw3 2>/dev/null)
        ifeq ($(GLFW_LIBS),)
            $(error GLFW not found. Install it: Arch "sudo pacman -S glfw", Fedora "sudo dnf install glfw-devel", Ubuntu "sudo apt install libglfw3-dev")
        endif
    endif
    LUA_CFLAGS    := -DLUA_USE_LINUX
    PLATFORM_LIBS := -ldl -lpthread
    # -rdynamic: export engine functions so project Plugins/GameScripts .so files can call them
    # $ORIGIN: a built game finds the libraries shipped next to it (GLFW, Lua) - never the current folder
    PLATFORM_LDFLAGS := -rdynamic -Wl,-rpath,'$$ORIGIN'
    GLSLANG_LIB   := libbrick_glslang.so
    GLSLANG_SRC   := ThirdParty/glslang/bin/linux-x64/$(GLSLANG_LIB)
endif
# Windows builds need MinGW's C++ runtime next to the .exe (C++ code is shared between the exe and the
# game's DLLs, so they must use the same runtime - it isn't linked statically). The Build window ships them too.
ifeq ($(WINDOWS),1)
    # The C++ runtime DLLs next to the editor. With the engine's Windows toolchain present
    # (ThirdParty/toolchain/windows-x64), its newer ones: the editor runs on them too, and plugins compiled by that
    # toolchain then share one runtime with the editor.
    TOOLCHAIN_RUNTIME := $(wildcard ThirdParty/toolchain/windows-x64/runtime/*.dll)
    ifneq ($(TOOLCHAIN_RUNTIME),)
        RUNTIME_DLLS := $(TOOLCHAIN_RUNTIME)
    else
        RUNTIME_DLLS := $(foreach d,libstdc++-6.dll libgcc_s_seh-1.dll libwinpthread-1.dll libssp-0.dll,$(shell $(CXX) -print-file-name=$(d)))
    endif
    RUNTIME_OUT  := $(addprefix $(OUT_DIR)/,$(notdir $(filter %.dll,$(wildcard $(RUNTIME_DLLS)))))
endif

.DEFAULT_GOAL := all   # (the rules below come before 'all')

# The launcher of encrypted games (Tools/GameLauncher): no window, starts the game with its key. The Build window
# copies it for each game and writes the game's details into it. Linked statically: it needs no DLLs next to it.
ifeq ($(WINDOWS),1)
    LAUNCHER       := $(OUT_DIR)/BrickLauncher.exe
    LAUNCHER_FLAGS := -municode -mwindows -static
else
    LAUNCHER       := $(OUT_DIR)/BrickLauncher
    LAUNCHER_FLAGS := -static-libgcc -static-libstdc++
endif
$(LAUNCHER): Tools/GameLauncher/Launcher.cpp
	@mkdir -p $(OUT_DIR)
	$(CXX) -std=c++17 -O2 -s -Wall $(LAUNCHER_FLAGS) $< -o $@

# The Vulkan renderer's GLSL -> SPIR-V compiler (glslang), loaded at runtime from next to the editor.
# Prebuilt; rebuild with ThirdParty/glslang/build_linux.sh / build_windows.sh. OpenGL doesn't need it.
GLSLANG_OUT := $(OUT_DIR)/$(GLSLANG_LIB)

C_SRCS += $(GLFW_C_SRCS)
SRCS := $(ENGINE_SRCS) $(PLATFORM_SRCS) $(EDITOR_SRCS) $(IMGUI_SRCS)
OBJS := $(SRCS:%.cpp=$(OBJ_DIR)/%.o) $(C_SRCS:%.c=$(OBJ_DIR)/%.o)

# ---- Flags -------------------------------------------------------------------------
ifeq ($(CONFIG),Release)
    OPT := -O2 -DNDEBUG
else
    OPT := -O0 -g
endif

# ---- Hardening: makes memory bugs crash cleanly instead of being exploitable ---------------
#   stack protector / clash protection  - stack buffer overflows stop the program
#   _GLIBCXX_ASSERTIONS                 - vector[i], string[i] ... out of range = clean abort with a crash report
#   _FORTIFY_SOURCE (optimized builds)  - checked memcpy / sprintf ... where the size is known
#   PIE + RELRO + now + noexecstack     - addresses differ every run, function tables read-only
# The checks cost very little (a few %); `make HARDEN=0` builds without them.
HARDEN ?= 1
ifeq ($(HARDEN),1)
    HARDEN_FLAGS := -fstack-protector-strong -fstack-clash-protection -D_GLIBCXX_ASSERTIONS
    ifneq ($(filter x86_64% i%86 amd64%,$(shell $(CXX) -dumpmachine)),)
        HARDEN_FLAGS += -fcf-protection
    endif
    ifeq ($(CONFIG),Release)
        HARDEN_FLAGS += -D_FORTIFY_SOURCE=2
    endif
    ifeq ($(WINDOWS),1)
        HARDEN_LDFLAGS := -fstack-protector-strong -Wl,--dynamicbase -Wl,--nxcompat -Wl,--high-entropy-va
    else
        HARDEN_FLAGS   += -fPIE
        HARDEN_LDFLAGS := -fstack-protector-strong -pie -Wl,-z,relro -Wl,-z,now -Wl,-z,noexecstack
    endif
endif

INCLUDES := -IEngine -IEditor -IThirdParty -IThirdParty/glm -IThirdParty/imgui \
            -IThirdParty/imgui/backends -IThirdParty/ImGuizmo
CXXFLAGS += -std=c++17 $(OPT) -Wall -Wformat -Werror=format-security $(HARDEN_FLAGS) -MMD -MP $(INCLUDES) $(GLFW_CFLAGS)
LDLIBS   += $(GLFW_LIBS) $(PLATFORM_LIBS)

# ---- Rules --------------------------------------------------------------------------
.PHONY: all release clean run
# The engine's small ffmpeg / ffprobe (videos, non-WAV sounds), copied next to the editor once they've been
# built with ThirdParty/ffmpeg/build.sh linux|windows. Without them a system ffmpeg is used if there is one.
ifeq ($(WINDOWS),1)
    FFMPEG_SRCS := $(wildcard ThirdParty/ffmpeg/bin/windows-x64/ffmpeg.exe ThirdParty/ffmpeg/bin/windows-x64/ffprobe.exe)
else
    FFMPEG_SRCS := $(wildcard ThirdParty/ffmpeg/bin/linux-x64/ffmpeg ThirdParty/ffmpeg/bin/linux-x64/ffprobe)
endif
FFMPEG_OUT := $(addprefix $(OUT_DIR)/,$(notdir $(FFMPEG_SRCS)))
FFMPEG_DIR := $(dir $(firstword $(FFMPEG_SRCS)))

# The new-project template, built into the editor: Templates/NewProject is packed into a tar archive that
# Engine/Project/EmbeddedTemplate.cpp includes. The editor unpacks it next to itself on first start.
TEMPLATE_FILES := $(shell find Templates -type f 2>/dev/null)
TEMPLATE_TAR   := $(OBJ_DIR)/NewProject.tar

all: $(EXE) $(GLSLANG_OUT) $(RUNTIME_OUT) $(FFMPEG_OUT) $(GLFW_OUT) $(LAUNCHER)

$(TEMPLATE_TAR): $(TEMPLATE_FILES)
	@mkdir -p $(dir $@)
	tar --format=ustar --owner=0 --group=0 --numeric-owner -cf $@ -C Templates NewProject

$(OBJ_DIR)/Engine/Project/EmbeddedTemplate.o: $(TEMPLATE_TAR)
$(OBJ_DIR)/Engine/Project/EmbeddedTemplate.o: CXXFLAGS += -DBRICK_TEMPLATE_TAR='"$(TEMPLATE_TAR)"'

# The documentation page, built into the editor the same way (Help > Documentation writes it out and opens it)
$(OBJ_DIR)/Editor/Docs.o: docs/index.html
$(OBJ_DIR)/Editor/Docs.o: CXXFLAGS += -DBRICK_DOCS_HTML='"docs/index.html"'

release:
	$(MAKE) CONFIG=Release

$(EXE): $(OBJS)
	@mkdir -p $(OUT_DIR)
	$(CXX) -o $@ $(OBJS) $(PLATFORM_LDFLAGS) $(HARDEN_LDFLAGS) $(LDLIBS)
	@echo "Built $@  ->  run ./$(EXE)"

$(OUT_DIR)/%.dll: $(filter %.dll,$(wildcard $(RUNTIME_DLLS)))
	@mkdir -p $(OUT_DIR)
	cp $(filter %/$(notdir $@),$(wildcard $(RUNTIME_DLLS))) $@

$(OUT_DIR)/ffmpeg $(OUT_DIR)/ffprobe $(OUT_DIR)/ffmpeg.exe $(OUT_DIR)/ffprobe.exe: $(OUT_DIR)/%: $(FFMPEG_DIR)%
	@mkdir -p $(OUT_DIR)
	cp $< $@

# The shader compiler (glslang 15.4.0's C API, GLSL -> SPIR-V for the Vulkan renderer). The ready-made one comes from
# ThirdParty/glslang/bin; when it isn't there (e.g. the source-only download) it's compiled here from
# ThirdParty/glslang/src - the same library the scripts in ThirdParty/glslang make, without git or cmake.
ifeq ($(wildcard ThirdParty/glslang/bin/$(if $(filter 1,$(WINDOWS)),windows-x64,linux-x64)/$(GLSLANG_LIB)),)
GL_DIR  := ThirdParty/glslang/src
GL_OBJ  := $(OUT_DIR)/obj/glslang
GL_SRCS := $(wildcard $(GL_DIR)/glslang/CInterface/*.cpp $(GL_DIR)/glslang/GenericCodeGen/*.cpp \
             $(GL_DIR)/glslang/MachineIndependent/*.cpp $(GL_DIR)/glslang/MachineIndependent/preprocessor/*.cpp \
             $(GL_DIR)/glslang/ResourceLimits/*.cpp $(GL_DIR)/SPIRV/*.cpp $(GL_DIR)/SPIRV/CInterface/*.cpp) \
           $(GL_DIR)/glslang/OSDependent/$(if $(filter 1,$(WINDOWS)),Windows,Unix)/ossource.cpp
GL_OBJS := $(GL_SRCS:$(GL_DIR)/%.cpp=$(GL_OBJ)/%.o)
GL_FLAGS := -std=c++17 -O2 -DNDEBUG -fvisibility=hidden -fvisibility-inlines-hidden -fno-rtti -fno-exceptions -w -MMD -MP \
            -DENABLE_OPT=0 -DENABLE_SPIRV -DGLSLANG_IS_SHARED_LIBRARY -DGLSLANG_EXPORTING -I$(GL_DIR) -I$(GL_DIR)/include \
            $(if $(filter 1,$(WINDOWS)),-DGLSLANG_OSINCLUDE_WIN32,-fPIC -DGLSLANG_OSINCLUDE_UNIX)
GLSLANG_SRC := $(GL_OBJ)/$(GLSLANG_LIB)
-include $(GL_OBJS:.o=.d)

$(GL_OBJ)/$(GLSLANG_LIB): $(GL_OBJS)
	@echo "Linking the shader compiler ($(GLSLANG_LIB)) from ThirdParty/glslang/src"
ifeq ($(WINDOWS),1)
	$(CXX) -shared -o $@ $(GL_OBJS) -static-libgcc -static-libstdc++ -Wl,-Bstatic -lwinpthread -Wl,-Bdynamic -s
else
	@echo '{ global: glslang_*; local: *; };' > $(GL_OBJ)/glslang.map
	$(CXX) -shared -o $@ $(GL_OBJS) -Wl,--version-script=$(GL_OBJ)/glslang.map -Wl,-soname,$(GLSLANG_LIB) -lpthread -s
endif

$(GLSLANG_OUT): $(GLSLANG_SRC)
	@mkdir -p $(OUT_DIR)
	cp $< $@


$(GL_OBJ)/%.o: $(GL_DIR)/%.cpp
	@mkdir -p $(@D)
	$(CXX) $(GL_FLAGS) -c $< -o $@
endif

$(OUT_DIR)/libglfw.so.3: ThirdParty/glfw/linux-x64/libglfw.so.3
	@mkdir -p $(OUT_DIR)
	cp $< $@

# Third-party code: compile without our warnings
$(OBJ_DIR)/ThirdParty/%.o: ThirdParty/%.cpp
	@mkdir -p $(@D)
	$(CXX) -std=c++17 $(OPT) $(HARDEN_FLAGS) -MMD -MP -DGLFW_INCLUDE_NONE $(INCLUDES) $(GLFW_CFLAGS) -c $< -o $@

# GLFW's Win32 backend (cross-compiled Windows builds only)
$(OBJ_DIR)/ThirdParty/glfw/%.o: ThirdParty/glfw/%.c
	@mkdir -p $(@D)
	$(CC) -std=c99 -O2 -D_GLFW_WIN32 -IThirdParty/glfw/include -MMD -MP -c $< -o $@

# ufbx (FBX reader) is C
$(OBJ_DIR)/ThirdParty/%.o: ThirdParty/%.c
	@mkdir -p $(@D)
	$(CC) -std=c99 -O2 $(filter-out -D_GLIBCXX_ASSERTIONS,$(HARDEN_FLAGS)) -MMD -MP -c $< -o $@

# Lua (only if ThirdParty/lua/src exists)
$(OBJ_DIR)/ThirdParty/lua/%.o: ThirdParty/lua/%.c
	@mkdir -p $(@D)
	$(CC) -std=gnu99 -O2 $(filter-out -D_GLIBCXX_ASSERTIONS,$(HARDEN_FLAGS)) -MMD -MP $(LUA_CFLAGS) -c $< -o $@

$(OBJ_DIR)/%.o: %.cpp
	@mkdir -p $(@D)
	$(CXX) $(CXXFLAGS) -c $< -o $@

run: $(EXE)
	./$(EXE)

clean:
	rm -rf $(OUT_DIR)

-include $(OBJS:.o=.d)
