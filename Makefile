# Builds and tests H-Hour on Ubuntu, as in the cloud. Players get the Windows program, which build.ps1 makes on GitHub.
#
#   make setup    once: system packages, the compiler and raylib
#   make          the game, the match server and the tests, in bin/
#   make check    builds, then runs every test (make core, make ui: only one kind)
#   make windows  only compiles and links the Windows program, bin/H-Hour.exe, to find mistakes early
TOOLCHAIN ?= $(HOME)/.gc-toolchain
OBJ := $(TOOLCHAIN)/obj
RAYLIB := $(TOOLCHAIN)/raylib-src/src
ZIG := ZIG_GLOBAL_CACHE_DIR=$(TOOLCHAIN)/cache ZIG_LOCAL_CACHE_DIR=$(TOOLCHAIN)/cache $(TOOLCHAIN)/zig
LINUX := x86_64-linux-gnu.2.39
WINDOWS := x86_64-windows-gnu
CXXFLAGS := -std=c++20 -O2 -g0 -Wall -Wextra -fno-exceptions -fno-rtti -Icore/include -I. -isystem $(RAYLIB)
WINLIBS := -lws2_32 -lopengl32 -lgdi32 -lwinmm -luser32 -lshell32

core := $(wildcard core/src/*.cpp)
net := $(wildcard net/*.cpp)
client := $(wildcard client/*.cpp)
ray := rcore rshapes rtextures rtext rmodels raudio utils rglfw
linux = $(patsubst %.cpp,$(OBJ)/linux/%.o,$(1))
windows = $(patsubst %.cpp,$(OBJ)/windows/%.o,$(1))

.PHONY: all setup check core ui windows
all: bin/H-Hour bin/H-Hour-server bin/gc_tests
windows: bin/H-Hour.exe
check: core ui
setup:
	bash tools/linux/setup.sh
core: bin/gc_tests
	bash test.sh core
ui: bin/H-Hour
	bash test.sh ui

$(TOOLCHAIN)/zig $(RAYLIB)/raylib.h:
	bash tools/linux/setup.sh

$(OBJ)/linux/%.o: %.cpp | $(TOOLCHAIN)/zig $(RAYLIB)/raylib.h
	@mkdir -p $(@D)
	@echo "  $<"
	@$(ZIG) c++ -target $(LINUX) $(CXXFLAGS) -MMD -MP -c $< -o $@
$(OBJ)/windows/%.o: %.cpp | $(TOOLCHAIN)/zig $(RAYLIB)/raylib.h
	@mkdir -p $(@D)
	@echo "  $< for Windows"
	@$(ZIG) c++ -target $(WINDOWS) $(CXXFLAGS) -MMD -MP -c $< -o $@
$(OBJ)/raylib-linux/%.o: $(RAYLIB)/raylib.h
	@mkdir -p $(@D)
	@clang -std=gnu99 -O2 -w -DPLATFORM_DESKTOP_GLFW -DGRAPHICS_API_OPENGL_33 -D_GLFW_X11 -I$(RAYLIB) -I$(RAYLIB)/external/glfw/include -c $(RAYLIB)/$*.c -o $@
$(OBJ)/raylib-windows/%.o: $(RAYLIB)/raylib.h | $(TOOLCHAIN)/zig
	@mkdir -p $(@D)
	@$(ZIG) cc -target $(WINDOWS) -std=gnu99 -O2 -w -DPLATFORM_DESKTOP_GLFW -DGRAPHICS_API_OPENGL_33 -D_GLFW_WIN32 -I$(RAYLIB) -I$(RAYLIB)/external/glfw/include -c $(RAYLIB)/$*.c -o $@

bin/gc_tests: $(call linux,$(core) $(net) $(wildcard tests/*.cpp))
bin/H-Hour-server: $(call linux,$(core) $(net) $(wildcard server/*.cpp))
bin/H-Hour: $(call linux,$(core) $(net) $(client)) $(ray:%=$(OBJ)/raylib-linux/%.o)
bin/gc_tests bin/H-Hour-server bin/H-Hour:
	@mkdir -p bin
	@$(ZIG) c++ -target $(LINUX) -O2 -s $^ -lpthread -ldl -lm -lrt -o $@
	@echo "built $@"
bin/H-Hour.exe: $(call windows,$(core) $(net) $(client)) $(ray:%=$(OBJ)/raylib-windows/%.o)
	@mkdir -p bin
	@$(ZIG) c++ -target $(WINDOWS) -O2 -s $^ $(WINLIBS) -Wl,--subsystem,windows -o $@
	@rm -f bin/H-Hour.pdb
	@echo "built $@"

-include $(patsubst %.o,%.d,$(call linux,$(core) $(net) $(client) $(wildcard tests/*.cpp server/*.cpp)) $(call windows,$(core) $(net) $(client)))
