#Both clang & gcc work, but clang produces faster code
#.NET 10 SDK is required to build.
#SDL2 (.so/.dylib only) is required for audio.
#Run "make" to build, "make run" to run

UNAME_S := $(shell uname -s)

MESENFLAGS=

ifeq ($(USE_GCC),true)
	CXX := g++
	CC := gcc
	PROFILE_GEN_FLAG := -fprofile-generate
	PROFILE_USE_FLAG := -fprofile-use
else
	CXX := clang++
	CC := clang
	ifeq ($(UNAME_S),Linux)
		MESENFLAGS += -Werror -Wno-undefined-inline -Wno-return-type-c-linkage
	endif
	PROFILE_GEN_FLAG := -fprofile-instr-generate=$(CURDIR)/PGOHelper/pgo.profraw
	PROFILE_USE_FLAG := -fprofile-instr-use=$(CURDIR)/PGOHelper/pgo.profdata
endif

LINKCHECKUNRESOLVED := -Wl,-z,defs

LINKOPTIONS :=
MESENOS :=

ifeq ($(UNAME_S),Linux)
	MESENOS := linux
	SHAREDLIB := MesenCore.so
endif

ifeq ($(UNAME_S),Darwin)
	MESENOS := osx
	SHAREDLIB := MesenCore.dylib
	LTO := false
	STATICLINK := false
	LINKCHECKUNRESOLVED :=
endif

MESENFLAGS += -m64

# No fused multiply-add contraction: arm64 compilers contract a*b+c by default, x86-64 baseline
# code cannot, so floating-point audio/video filters would round differently per architecture.
# Headless captures must be bit-identical across hosts (docs/headless.md).
MESENFLAGS += -ffp-contract=off

MACHINE := $(shell uname -m)
ifeq ($(MACHINE),x86_64)
	MESENPLATFORM := $(MESENOS)-x64
endif
ifneq ($(filter %86,$(MACHINE)),)
	MESENPLATFORM := $(MESENOS)-x64
endif
# TODO: this returns `aarch64` on one of my machines...
ifneq ($(filter arm%,$(MACHINE)),)
	MESENPLATFORM := $(MESENOS)-arm64
endif
ifeq ($(MACHINE),aarch64)
	MESENPLATFORM := $(MESENOS)-arm64
	ifeq ($(USE_GCC),true)
		#don't set -m64 on arm64 for gcc (unrecognized option)
		MESENFLAGS=
	endif
endif

DEBUG ?= 0

ifeq ($(DEBUG),0)
	MESENFLAGS += -O3
	ifneq ($(LTO),false)
		MESENFLAGS += -DHAVE_LTO
		ifneq ($(USE_GCC),true)
			MESENFLAGS += -flto=thin
		else
			MESENFLAGS += -flto=auto
		endif
	endif
else
	MESENFLAGS += -O0 -g
	# Note: if compiling with a sanitizer, you will likely need to `LD_PRELOAD` the library `libMesenCore.so` will be linked against.
	ifneq ($(SANITIZER),)
		ifeq ($(SANITIZER),address)
			# Currently, `-fsanitize=address` is not supported together with `-fsanitize=thread`
			MESENFLAGS += -fsanitize=address
		else ifeq ($(SANITIZER),thread)
			# Currently, `-fsanitize=address` is not supported together with `-fsanitize=thread`
			MESENFLAGS += -fsanitize=thread
		else
$(warning Unrecognised $$(SANITIZER) value: $(SANITIZER))
		endif
		# `-Wl,-z,defs` is incompatible with the sanitizers in a shared lib, unless the sanitizer libs are linked dynamically; hence `-shared-libsan` (not the default for Clang).
		# It seems impossible to link dynamically against two sanitizers at the same time, but that might be a Clang limitation.
		ifneq ($(USE_GCC),true)
			MESENFLAGS += -shared-libsan
		endif
	endif
endif

ifeq ($(PGO),profile)
	MESENFLAGS += ${PROFILE_GEN_FLAG}
endif

ifeq ($(PGO),optimize)
	MESENFLAGS += ${PROFILE_USE_FLAG}
endif

ifneq ($(STATICLINK),false)
	LINKOPTIONS += -static-libgcc -static-libstdc++ -Wl,--export-dynamic,--exclude-libs=libstdc++.a
endif

ifeq ($(MESENOS),osx)
	LINKOPTIONS += -framework Foundation -framework Cocoa -framework GameController -framework CoreHaptics -Wl,-rpath,/opt/local/lib
endif

CXXFLAGS = -fPIC -Wall --std=c++17 $(MESENFLAGS) -I $(realpath ./) -I $(realpath ./Core) -I $(realpath ./Utilities) -I $(realpath ./Sdl) -I $(realpath ./Linux) -I $(realpath ./MacOS)
OBJCXXFLAGS = $(CXXFLAGS)
CFLAGS = -fPIC -Wall $(MESENFLAGS)

OBJFOLDER := obj.$(MESENPLATFORM)
DEBUGFOLDER := bin/$(MESENPLATFORM)/Debug
RELEASEFOLDER := bin/$(MESENPLATFORM)/Release
ifeq ($(DEBUG), 0)
	OUTFOLDER = $(RELEASEFOLDER)
	BUILD_TYPE := Release
	OPTIMIZEUI := -p:OptimizeUi=true
else
	OUTFOLDER = $(DEBUGFOLDER)
	BUILD_TYPE := Debug
	OPTIMIZEUI :=
endif


ifeq ($(USE_AOT),true)
	PUBLISHFLAGS ?=  -r $(MESENPLATFORM) -p:PublishSingleFile=false -p:PublishAot=true -p:SelfContained=true
else
	PUBLISHFLAGS ?=  -r $(MESENPLATFORM) --no-self-contained -p:PublishSingleFile=true
endif


CORESRC := $(shell find Core -name '*.cpp')
COREOBJ := $(CORESRC:.cpp=.o)

#Nintendo DS: melonDS's files (MelonDS/src) are used as they are, with their own options
MELONDSSRC := $(shell find MelonDS -name '*.cpp' -o -name '*.c')
MELONDSOBJ := $(addsuffix .o,$(basename $(MELONDSSRC)))
MELONDSFLAGS := -fPIC -w -fwrapv -DGDBSTUB_ENABLED $(filter-out -Werror -Wno-%,$(MESENFLAGS)) -I MelonDS/src -I MelonDS/src/teakra/include -I MelonDS/src/teakra/src -I MelonDS/Interface
ifeq ($(USE_GCC),true)
	# NdsEngine::operator new fills the memory with zeros before the constructor
	MELONDSFLAGS += -fno-lifetime-dse
endif

#Saturn: Beetle Saturn's files (BeetleSaturn/src), with their own options. The files of the 68000 are included by
#Interface/M68k.c, and retro_waitable_spsc.c by thread_queue.c.
SATURNSRC := $(shell find BeetleSaturn -name '*.cpp' -o -name '*.c' -not -path '*/m68k/*' -not -name 'retro_waitable_spsc.c')
SATURNOBJ := $(addsuffix .o,$(basename $(SATURNSRC)))
SATURNDEFINES := -DWANT_THREADING -DHAVE_THREADS -DNEED_DEINTERLACER -DWANT_32BPP -DNEED_CD -DHAVE_CHD -DHAVE_RCHD_DEFLATE -DHAVE_RCHD_LZMA -DHAVE_RCHD_FLAC -DHAVE_RCHD_ZSTD -DNEED_TREMOR -DNDEBUG -DSTDC_HEADERS -D__STDC_LIMIT_MACROS -D__STDC_CONSTANT_MACROS -D__LIBRETRO__ -DWANT_JIT -DHAVE_MMAP
SATURNFLAGS := -fPIC -w -fno-strict-aliasing $(SATURNDEFINES) $(filter-out -Werror -Wno-% -O3,$(MESENFLAGS)) -I BeetleSaturn/src -I BeetleSaturn/src/mednafen -I BeetleSaturn/src/mednafen/hw_cpu -I BeetleSaturn/src/libretro-common/include -I BeetleSaturn/Interface
ifeq ($(DEBUG),0)
	SATURNFLAGS += -O2
endif

#Dreamcast: Flycast's files (Flycast/src), with their own options. CHD files are read with Beetle Saturn's libretro-common.
DREAMCASTSRC := $(filter-out Flycast/src/core/rend/dx11/% Flycast/src/core/windows/% Flycast/src/fonts/%,$(shell find Flycast -name '*.cpp' -o -name '*.c'))
DREAMCASTOBJ := $(addsuffix .o,$(basename $(DREAMCASTSRC)))
#Flycast and MesenSP have different classes with the same names: the linker must not mix their functions
DREAMCASTNAMES := -DEmulator=FlycastEmulator -DCheatManager=FlycastCheatManager -DRenderer=FlycastRenderer -DSerializer=FlycastSerializer -DDeserializer=FlycastDeserializer
DREAMCASTDEFINES := -DLIBRETRO -DHAVE_OPENGL -DUSE_OPENGL -DNDEBUG -DXXH_NAMESPACE=Flycast_ $(DREAMCASTNAMES)
ifeq ($(filter %-x64,$(MESENPLATFORM)),)
	# The recompilers for other processors aren't a part of this project (slow, not tested)
	DREAMCASTDEFINES += -DTARGET_NO_REC
endif
DREAMCASTFLAGS := -fPIC -w -fno-strict-aliasing -ffp-contract=off $(DREAMCASTDEFINES) $(filter-out -Werror -Wno-% -O3,$(MESENFLAGS)) -I Flycast/Interface/compat -I Flycast/Interface -I Flycast/src/core -I Flycast/src/core/deps -I Flycast/src/core/deps/glm -I Flycast/src/core/deps/libelf/include -I Flycast/src/core/deps/nowide/include -I Flycast/src/core/deps/xbyak -I Flycast/src/core/deps/xxHash -I Flycast/src/shell/libretro -I BeetleSaturn/src/libretro-common/include
ifeq ($(DEBUG),0)
	DREAMCASTFLAGS += -O2
endif

#PlayStation: Mednafen's files (MednafenPsx/src), with their own options. The discs are read by Beetle Saturn's code.
PSXSRC := $(shell find MednafenPsx -name '*.cpp')
PSXOBJ := $(PSXSRC:.cpp=.o)
PSXDEFINES := -DMESENSP -DLSB_FIRST=1 -DSIZEOF_VOID_P=8 -DMDFN_DISABLE_PICPIE_ERRWARN -DMDFN_DISABLE_NO_OPT_ERRWARN
PSXFLAGS := -fPIC -w -fno-strict-aliasing -fwrapv $(PSXDEFINES) $(filter-out -Werror -Wno-% -O3,$(MESENFLAGS)) -I MednafenPsx/Interface/compat -I MednafenPsx/src -I MednafenPsx/Interface -I BeetleSaturn/src/libretro-common/include
ifeq ($(DEBUG),0)
	PSXFLAGS += -O2
endif

#Nintendo 64: ares' files (AresN64/src), with their own options (C++20). The other .cpp files of its folders are parts of these ones.
N64RDP := AresN64/src/ares/n64/vulkan/parallel-rdp
N64SRC := $(foreach name,memory system cartridge cic controller dd mi vi ai pi pif ri si rdram cpu rsp rdp aleck64,AresN64/src/ares/n64/$(name)/$(name).cpp)
N64SRC += $(wildcard AresN64/Interface/*.cpp) $(shell find $(N64RDP) -name '*.cpp' -o -name '*.c') AresN64/src/thirdparty/sljit/sljit_src/sljitLir.c
N64OBJ := $(addsuffix .o,$(basename $(N64SRC)))
N64DEFINES := -DVULKAN -DBUILD_RELEASE -DPROFILE_PERFORMANCE -DSLJIT_HAVE_CONFIG_PRE=1 -DSLJIT_HAVE_CONFIG_POST=1
N64INCLUDES := $(addprefix -I AresN64/,Interface/compat src/ares src/nall src/thirdparty src Interface) $(addprefix -I $(N64RDP)/,parallel-rdp volk vulkan vulkan-headers/include util)
N64FLAGS := -fPIC -w -fno-strict-aliasing -fwrapv $(N64DEFINES) $(filter-out -Werror -Wno-% -O3,$(MESENFLAGS)) $(N64INCLUDES)
ifeq ($(DEBUG),0)
	N64FLAGS += -O2
endif
ifneq ($(filter %-x64,$(MESENPLATFORM)),)
	#The RSP's vector instructions use SSE4.1
	N64FLAGS += -march=x86-64-v2
endif

UTILSRC := $(shell find Utilities -name '*.cpp' -o -name '*.c')
UTILOBJ := $(addsuffix .o,$(basename $(UTILSRC)))

SDLSRC := $(shell find Sdl -name '*.cpp')
SDLOBJ := $(SDLSRC:.cpp=.o)

SEVENZIPSRC := $(shell find SevenZip -name '*.c')
SEVENZIPOBJ := $(SEVENZIPSRC:.c=.o)

LUASRC := $(shell find Lua -name '*.c')
LUAOBJ := $(LUASRC:.c=.o)

ifeq ($(MESENOS),linux)
	LINUXSRC := $(shell find Linux -name '*.cpp')	
else
	LINUXSRC :=
endif
LINUXOBJ := $(LINUXSRC:.cpp=.o)

ifeq ($(MESENOS),osx)
	MACOSSRC := $(shell find MacOS -name '*.mm')	
else
	MACOSSRC :=
endif
MACOSOBJ := $(MACOSSRC:.mm=.o)

DLLSRC := $(shell find InteropDLL -name '*.cpp')
DLLOBJ := $(DLLSRC:.cpp=.o)

ifeq ($(SYSTEM_LIBEVDEV), true)
	LIBEVDEVLIB := $(shell pkg-config --libs libevdev)
	LIBEVDEVINC := $(shell pkg-config --cflags libevdev)
else
	LIBEVDEVSRC := $(shell find Linux/libevdev -name '*.c')
	LIBEVDEVOBJ := $(LIBEVDEVSRC:.c=.o)
	LIBEVDEVINC := -I../
endif

FSLIB := -lstdc++fs

ifeq ($(MESENOS),osx)
	LIBEVDEVOBJ := 
	LIBEVDEVINC := 
	LIBEVDEVSRC := 
	FSLIB := 
	ifeq ($(USE_AOT),true)
		PUBLISHFLAGS := -t:BundleApp -p:UseAppHost=true -p:RuntimeIdentifier=$(MESENPLATFORM) -p:PublishSingleFile=false -p:PublishAot=true -p:SelfContained=true
	else
		PUBLISHFLAGS := -t:BundleApp -p:UseAppHost=true -p:RuntimeIdentifier=$(MESENPLATFORM) -p:SelfContained=true -p:PublishSingleFile=false -p:PublishReadyToRun=false
	endif
endif

all: ui

ui: InteropDLL/$(OBJFOLDER)/$(SHAREDLIB)
	mkdir -p $(OUTFOLDER)/Dependencies
	rm -fr $(OUTFOLDER)/Dependencies/*
	cp InteropDLL/$(OBJFOLDER)/$(SHAREDLIB) $(OUTFOLDER)/$(SHAREDLIB)
	#Called twice because the first call copies native libraries to the bin folder which need to be included in Dependencies.zip
	#Don't run with AOT flags the first time to reduce build duration
	cd UI && dotnet publish -c $(BUILD_TYPE) $(OPTIMIZEUI) -r $(MESENPLATFORM)
	cd UI && dotnet publish -c $(BUILD_TYPE) $(OPTIMIZEUI) $(PUBLISHFLAGS)

core: InteropDLL/$(OBJFOLDER)/$(SHAREDLIB)

pgohelper: InteropDLL/$(OBJFOLDER)/$(SHAREDLIB)
	mkdir -p PGOHelper/$(OBJFOLDER) && cd PGOHelper/$(OBJFOLDER) && $(CXX) $(CXXFLAGS) $(LINKCHECKUNRESOLVED) -o pgohelper ../PGOHelper.cpp ../../bin/pgohelperlib.so -pthread $(FSLIB) $(LIBEVDEVLIB)

MelonDS/%.o: MelonDS/%.c
	$(CC) $(MELONDSFLAGS) -c $< -o $@

MelonDS/%.o: MelonDS/%.cpp
	$(CXX) --std=c++17 $(MELONDSFLAGS) -c $< -o $@

BeetleSaturn/%.o: BeetleSaturn/%.c
	$(CC) $(SATURNFLAGS) -c $< -o $@

#These files are a part of ss.c
BeetleSaturn/src/mednafen/ss/ss.o: $(wildcard BeetleSaturn/Interface/*.inc) $(wildcard BeetleSaturn/src/mednafen/ss/*.inc)
BeetleSaturn/Interface/M68k.o: $(wildcard BeetleSaturn/src/mednafen/hw_cpu/m68k/*)

BeetleSaturn/%.o: BeetleSaturn/%.cpp
	$(CXX) --std=c++17 $(SATURNFLAGS) -c $< -o $@

Flycast/%.o: Flycast/%.c
	$(CC) $(DREAMCASTFLAGS) -c $< -o $@

Flycast/%.o: Flycast/%.cpp
	$(CXX) --std=c++17 $(DREAMCASTFLAGS) -c $< -o $@

MednafenPsx/%.o: MednafenPsx/%.cpp
	$(CXX) --std=c++17 $(PSXFLAGS) -c $< -o $@

#These files are a part of psx.cpp
MednafenPsx/src/mednafen/psx/psx.o: $(wildcard MednafenPsx/Interface/*.inc) MednafenPsx/OpenBios/openbios.bin.h

AresN64/%.o: AresN64/%.c
	$(CC) $(N64FLAGS) -c $< -o $@

AresN64/%.o: AresN64/%.cpp
	$(CXX) --std=c++20 -fno-char8_t $(N64FLAGS) -c $< -o $@

%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@
	
%.o: %.cpp
	$(CXX) $(CXXFLAGS) -c $< -o $@

%.o: %.mm
	$(CXX) $(OBJCXXFLAGS) -c $< -o $@

InteropDLL/$(OBJFOLDER)/$(SHAREDLIB): $(SEVENZIPOBJ) $(LUAOBJ) $(UTILOBJ) $(COREOBJ) $(MELONDSOBJ) $(SATURNOBJ) $(DREAMCASTOBJ) $(PSXOBJ) $(N64OBJ) $(SDLOBJ) $(LIBEVDEVOBJ) $(LINUXOBJ) $(DLLOBJ) $(MACOSOBJ)
	mkdir -p bin
	mkdir -p InteropDLL/$(OBJFOLDER)
	$(CXX) $(CXXFLAGS) $(LINKOPTIONS) $(LINKCHECKUNRESOLVED) -shared -o $(SHAREDLIB) $(DLLOBJ) $(SEVENZIPOBJ) $(LUAOBJ) $(LINUXOBJ) $(MACOSOBJ) $(LIBEVDEVOBJ) $(UTILOBJ) $(SDLOBJ) $(COREOBJ) $(MELONDSOBJ) $(SATURNOBJ) $(DREAMCASTOBJ) $(PSXOBJ) $(N64OBJ) -pthread $(FSLIB) $(LIBEVDEVLIB)
	cp $(SHAREDLIB) bin/pgohelperlib.so
	mv $(SHAREDLIB) InteropDLL/$(OBJFOLDER)

pgo:
	./buildPGO.sh

run:
	$(OUTFOLDER)/$(MESENPLATFORM)/publish/Mesen

clean:
	rm -r -f $(COREOBJ)
	rm -r -f $(MELONDSOBJ)
	rm -r -f $(SATURNOBJ)
	rm -r -f $(DREAMCASTOBJ)
	rm -r -f $(PSXOBJ)
	rm -r -f $(N64OBJ)
	rm -r -f $(UTILOBJ)
	rm -r -f $(LINUXOBJ) $(LIBEVDEVOBJ)
	rm -r -f $(SDLOBJ)
	rm -r -f $(SEVENZIPOBJ)
	rm -r -f $(LUAOBJ)
	rm -r -f $(MACOSOBJ)
	rm -r -f $(DLLOBJ)
	rm -r -f $(OUTFOLDER)

# Native headless runner (tools/headless-runner): links only the emulation core, Lua and
# SevenZip - no InteropDLL, SDL, X11 or MacOS objects - so it runs without a UI or display.
HEADLESS_GIT_COMMIT := $(shell git rev-parse HEAD 2>/dev/null || echo unknown)
HEADLESS_GIT_DIRTY := $(shell git diff --quiet HEAD -- 2>/dev/null && echo 0 || echo 1)
headless: $(SEVENZIPOBJ) $(LUAOBJ) $(UTILOBJ) $(COREOBJ) $(MELONDSOBJ) $(SATURNOBJ) $(DREAMCASTOBJ) $(PSXOBJ) $(N64OBJ)
	mkdir -p bin
	$(CXX) $(CXXFLAGS) -DMESEN_GIT_COMMIT=\"$(HEADLESS_GIT_COMMIT)\" -DMESEN_GIT_DIRTY=$(HEADLESS_GIT_DIRTY) -o bin/mesen-headless tools/headless-runner/main.cpp $(SEVENZIPOBJ) $(LUAOBJ) $(UTILOBJ) $(COREOBJ) $(MELONDSOBJ) $(SATURNOBJ) $(DREAMCASTOBJ) $(PSXOBJ) $(N64OBJ) -pthread $(FSLIB)
