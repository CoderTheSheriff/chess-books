target_windows = no

ifeq ($(OS),Windows_NT)
	uname_S := Windows
	target_windows = yes
else
	uname_S := $(shell uname -s)
	ifeq ($(findstring MINGW,$(uname_S)),MINGW)
		target_windows = yes
	endif
	ifeq ($(findstring MSYS,$(uname_S)),MSYS)
		target_windows = yes
	endif
	ifeq ($(findstring CYGWIN,$(uname_S)),CYGWIN)
		target_windows = yes
	endif
endif

ifeq ($(COMP),mingw)
	target_windows = yes
endif

ifeq ($(target_windows),yes)
	EXE = chess-books.exe
	CLEANER = epd-cleaner.exe
else
	EXE = chess-books
	CLEANER = epd-cleaner
endif

BUILD = build
PGOBENCH = ./$(EXE) perft 7

SRCS = \
	src/main.cpp \
	src/cli.cpp \
	src/validate.cpp \
	src/engine/bitboard.cpp \
	src/engine/movegen.cpp \
	src/utils/error_handling.cpp \
	src/utils/naming.cpp \
	src/utils/chess_filters.cpp \
	src/converters/pgn_to_epd.cpp \
	src/converters/san_to_epd.cpp \
	src/converters/epd_cleaner.cpp

CLEANER_SRCS = \
	src/cli.cpp \
	src/engine/bitboard.cpp \
	src/engine/movegen.cpp \
	src/utils/error_handling.cpp \
	src/utils/naming.cpp \
	src/utils/chess_filters.cpp \
	src/converters/epd_cleaner.cpp

OBJS = $(patsubst src/%.cpp,$(BUILD)/%.o,$(SRCS))
DEPS = $(OBJS:.o=.d)

optimize = yes
debug = no
sanitize = none
bits = 64
prefetch = no
popcnt = no
pext = no
sse = no
mmx = no
sse2 = no
ssse3 = no
sse41 = no
avx2 = no
avxvnni = no
avx512 = no
vnni512 = no
avx512icl = no
altivec = no
vsx = no
neon = no
dotprod = no
arm_version = 0
lsx = no
lasx = no

STRIP = strip

ifeq ($(ARCH),)
	ARCH = native
endif

ifeq ($(ARCH),native)
	override ARCH := $(shell (sh ../scripts/arch.sh 2>/dev/null || sh scripts/arch.sh 2>/dev/null) | cut -d ' ' -f 1)
	ifeq ($(ARCH),)
		override ARCH := x86-64-avx2
	endif
endif

ifeq ($(ARCH),x86-64-modern)
	override ARCH := x86-64-sse41-popcnt
endif

ifeq ($(findstring x86-64,$(ARCH)),x86-64)
	arch = x86_64
	bits = 64
	sse = yes
	sse2 = yes

	ifeq ($(ARCH),x86-64-sse3-popcnt)
		prefetch = yes
		popcnt = yes
	endif

	ifeq ($(ARCH),x86-64-ssse3)
		prefetch = yes
		ssse3 = yes
	endif

	ifeq ($(ARCH),x86-64-sse41-popcnt)
		prefetch = yes
		popcnt = yes
		ssse3 = yes
		sse41 = yes
	endif

	ifeq ($(ARCH),x86-64-avx2)
		prefetch = yes
		popcnt = yes
		ssse3 = yes
		sse41 = yes
		avx2 = yes
	endif

	ifeq ($(ARCH),x86-64-bmi2)
		prefetch = yes
		popcnt = yes
		ssse3 = yes
		sse41 = yes
		avx2 = yes
		pext = yes
	endif

	ifeq ($(ARCH),x86-64-avxvnni)
		prefetch = yes
		popcnt = yes
		ssse3 = yes
		sse41 = yes
		avx2 = yes
		avxvnni = yes
		pext = yes
	endif

	ifeq ($(ARCH),x86-64-avx512)
		prefetch = yes
		popcnt = yes
		ssse3 = yes
		sse41 = yes
		avx2 = yes
		pext = yes
		avx512 = yes
	endif

	ifeq ($(ARCH),x86-64-vnni512)
		prefetch = yes
		popcnt = yes
		ssse3 = yes
		sse41 = yes
		avx2 = yes
		pext = yes
		avx512 = yes
		vnni512 = yes
	endif

	ifeq ($(ARCH),x86-64-avx512icl)
		prefetch = yes
		popcnt = yes
		ssse3 = yes
		sse41 = yes
		avx2 = yes
		pext = yes
		avx512 = yes
		vnni512 = yes
		avx512icl = yes
	endif
endif

ifeq ($(findstring x86-32,$(ARCH)),x86-32)
	arch = i386
	bits = 32
	mmx = yes

	ifeq ($(ARCH),x86-32-sse2)
		sse = yes
		sse2 = yes
	endif

	ifeq ($(ARCH),x86-32-sse41-popcnt)
		prefetch = yes
		popcnt = yes
		sse = yes
		sse2 = yes
		ssse3 = yes
		sse41 = yes
	endif
endif

ifeq ($(ARCH),ppc-64)
	arch = ppc64
	bits = 64
	popcnt = yes
	prefetch = yes
endif

ifeq ($(ARCH),ppc-64-altivec)
	arch = ppc64
	bits = 64
	popcnt = yes
	prefetch = yes
	altivec = yes
endif

ifeq ($(ARCH),ppc-64-vsx)
	arch = ppc64
	bits = 64
	popcnt = yes
	prefetch = yes
	altivec = yes
	vsx = yes
endif

ifeq ($(ARCH),ppc-32)
	arch = ppc
	bits = 32
endif

ifeq ($(ARCH),armv7)
	arch = armv7
	bits = 32
	arm_version = 7
endif

ifeq ($(ARCH),armv7-neon)
	arch = armv7
	bits = 32
	prefetch = yes
	popcnt = yes
	neon = yes
	arm_version = 7
endif

ifeq ($(ARCH),armv8)
	arch = arm64
	bits = 64
	prefetch = yes
	popcnt = yes
	neon = yes
	arm_version = 8
endif

ifeq ($(ARCH),armv8-dotprod)
	arch = arm64
	bits = 64
	prefetch = yes
	popcnt = yes
	neon = yes
	dotprod = yes
	arm_version = 8
endif

ifeq ($(ARCH),apple-silicon)
	arch = arm64
	bits = 64
	prefetch = yes
	popcnt = yes
	neon = yes
	dotprod = yes
	arm_version = 8
endif

ifeq ($(ARCH),e2k)
	arch = e2k
	bits = 64
	mmx = yes
	sse = yes
	sse2 = yes
	ssse3 = yes
	sse41 = yes
	popcnt = yes
	avx2 = yes
endif

ifeq ($(ARCH),general-64)
	arch = any
	bits = 64
endif

ifeq ($(ARCH),general-32)
	arch = any
	bits = 32
endif

ifeq ($(ARCH),riscv64)
	arch = riscv64
	bits = 64
endif

ifeq ($(ARCH),loongarch64)
	arch = loongarch64
	bits = 64
	prefetch = yes
	popcnt = yes
endif

ifeq ($(ARCH),loongarch64-lsx)
	arch = loongarch64
	bits = 64
	prefetch = yes
	popcnt = yes
	lsx = yes
endif

ifeq ($(ARCH),loongarch64-lasx)
	arch = loongarch64
	bits = 64
	prefetch = yes
	popcnt = yes
	lsx = yes
	lasx = yes
endif

ifeq ($(COMP),)
	COMP = gcc
endif

CXXFLAGS += -Wall -Wcast-qual -fno-exceptions -fno-rtti -std=c++20 -Isrc $(EXTRACXXFLAGS)
LDFLAGS += $(EXTRALDFLAGS)

ifeq ($(COMP),gcc)
	comp = gcc
	CXX = g++
	CXXFLAGS += -pedantic -Wextra -Wshadow

	ifeq ($(arch),$(filter $(arch),x86_64 i386))
		ifeq ($(findstring Darwin,$(uname_S)),)
			CXXFLAGS += -m$(bits)
			LDFLAGS += -m$(bits)
		endif
	endif

	ifeq ($(arch),riscv64)
		CXXFLAGS += -latomic
	endif

	ifneq ($(uname_S),Darwin)
		LDFLAGS += -Wl,--no-as-needed
	endif

	ifeq ($(target_windows),yes)
		LDFLAGS += -static
	endif
endif

ifeq ($(COMP),mingw)
	comp = mingw
	ifeq ($(bits),64)
		CXX = x86_64-w64-mingw32-g++
	else
		CXX = i686-w64-mingw32-g++
	endif
	CXXFLAGS += -pedantic -Wextra -Wshadow
	LDFLAGS += -static
endif

ifeq ($(COMP),icx)
	comp = icx
	CXX = icpx
	CXXFLAGS += -pedantic -Wextra -Wshadow -Wconditional-uninitialized
endif

ifeq ($(COMP),clang)
	comp = clang
	CXX = clang++
	CXXFLAGS += -pedantic -Wextra -Wshadow -Wconditional-uninitialized

	ifeq ($(filter $(uname_S),Darwin OpenBSD FreeBSD),)
		ifeq ($(target_windows),no)
			ifneq ($(RTLIB),compiler-rt)
				LDFLAGS += -latomic
			endif
		endif
	endif

	ifeq ($(arch),$(filter $(arch),x86_64 i386))
		ifeq ($(findstring Darwin,$(uname_S)),)
			CXXFLAGS += -m$(bits)
			LDFLAGS += -m$(bits)
		endif
	endif
endif

ifeq ($(COMP),ndk)
	comp = clang
	CXXFLAGS += -pedantic -Wextra -Wshadow
	ifeq ($(arch),armv7)
		CXX = armv7a-linux-androideabi29-clang++
		STRIP = llvm-strip
	endif
	ifeq ($(arch),arm64)
		CXX = aarch64-linux-android29-clang++
		LDFLAGS += -Wl,-z,max-page-size=16384
		STRIP = llvm-strip
	endif
	LDFLAGS += -static-libstdc++
endif

ifeq ($(comp),gcc)
	ifneq ($(findstring MINGW,$(uname_S)),)
		CXXFLAGS += -Wstack-usage=128000
	endif
	ifneq ($(findstring MSYS,$(uname_S)),)
		CXXFLAGS += -Wstack-usage=128000
	endif
endif

ifeq ($(debug),no)
	CXXFLAGS += -DNDEBUG
else
	CXXFLAGS += -g3
endif

ifeq ($(optimize),yes)
	CXXFLAGS += -O3 -funroll-loops
	ifeq ($(comp),gcc)
		ifeq ($(uname_S),Android)
			CXXFLAGS += -fno-gcse -mthumb -march=armv7-a -mfloat-abi=softfp
		endif
	endif
	ifeq ($(comp),$(filter $(comp),gcc clang icx))
		ifeq ($(uname_S),Darwin)
			CXXFLAGS += -mdynamic-no-pic
		endif
	endif
endif

ifneq ($(sanitize),none)
	CXXFLAGS += -g3 $(addprefix -fsanitize=,$(sanitize))
	LDFLAGS += $(addprefix -fsanitize=,$(sanitize))
endif

ifeq ($(STATIC),1)
	LDFLAGS += -static
endif

ifneq ($(comp),ndk)
	CXXFLAGS += -DUSE_PTHREADS
	ifneq ($(uname_S),Darwin)
		LDFLAGS += -lpthread
	endif
endif

ifeq ($(bits),64)
	CXXFLAGS += -DIS_64BIT
endif

ifeq ($(prefetch),yes)
	ifeq ($(sse),yes)
		CXXFLAGS += -msse
	endif
else
	CXXFLAGS += -DNO_PREFETCH
endif

ifeq ($(popcnt),yes)
	ifeq ($(arch),$(filter $(arch),ppc64 armv7 arm64 loongarch64))
		CXXFLAGS += -DUSE_POPCNT
	else
		CXXFLAGS += -msse3 -mpopcnt -DUSE_POPCNT
	endif
endif

ifeq ($(avx2),yes)
	CXXFLAGS += -DUSE_AVX2
	ifeq ($(comp),$(filter $(comp),gcc clang mingw icx))
		CXXFLAGS += -mavx2 -mbmi
	endif
endif

ifeq ($(avxvnni),yes)
	CXXFLAGS += -DUSE_VNNI -DUSE_AVXVNNI -mavxvnni
endif

ifeq ($(avx512),yes)
	CXXFLAGS += -DUSE_AVX512
	ifeq ($(comp),$(filter $(comp),gcc clang mingw icx))
		CXXFLAGS += -mavx512f -mavx512bw
	endif
endif

ifeq ($(vnni512),yes)
	CXXFLAGS += -DUSE_VNNI
	ifeq ($(comp),$(filter $(comp),gcc clang mingw icx))
		CXXFLAGS += -mavx512vnni -mavx512dq -mavx512vl
	endif
endif

ifeq ($(avx512icl),yes)
	CXXFLAGS += -DUSE_AVX512ICL
	ifeq ($(comp),$(filter $(comp),gcc clang mingw icx))
		CXXFLAGS += -mavx512ifma -mavx512vbmi -mavx512vbmi2 -mavx512vpopcntdq -mavx512bitalg -mavx512cd -mvpclmulqdq -mgfni -mvaes
	endif
endif

ifeq ($(sse41),yes)
	CXXFLAGS += -DUSE_SSE41
	ifeq ($(comp),$(filter $(comp),gcc clang mingw icx))
		CXXFLAGS += -msse4.1
	endif
endif

ifeq ($(ssse3),yes)
	CXXFLAGS += -DUSE_SSSE3
	ifeq ($(comp),$(filter $(comp),gcc clang mingw icx))
		CXXFLAGS += -mssse3
	endif
endif

ifeq ($(sse2),yes)
	CXXFLAGS += -DUSE_SSE2
	ifeq ($(comp),$(filter $(comp),gcc clang mingw icx))
		CXXFLAGS += -msse2
	endif
endif

ifeq ($(mmx),yes)
	ifeq ($(comp),$(filter $(comp),gcc clang mingw))
		CXXFLAGS += -mmmx
	endif
endif

ifeq ($(pext),yes)
	CXXFLAGS += -DUSE_PEXT
	ifeq ($(comp),$(filter $(comp),gcc clang mingw icx))
		CXXFLAGS += -mbmi2
	endif
endif

ifeq ($(altivec),yes)
	CXXFLAGS += -maltivec
	ifeq ($(COMP),gcc)
		CXXFLAGS += -mabi=altivec
	endif
endif

ifeq ($(vsx),yes)
	CXXFLAGS += -mvsx
	ifeq ($(COMP),gcc)
		CXXFLAGS += -DNO_WARN_X86_INTRINSICS -DUSE_SSE2
	endif
endif

ifeq ($(neon),yes)
	CXXFLAGS += -DUSE_NEON=$(arm_version)
	ifeq ($(arch),armv7)
		CXXFLAGS += -mfpu=neon
	endif
endif

ifeq ($(dotprod),yes)
	CXXFLAGS += -march=armv8.2-a+dotprod -DUSE_NEON_DOTPROD
endif

ifeq ($(lsx),yes)
	ifeq ($(comp),$(filter $(comp),gcc clang))
		CXXFLAGS += -mlsx
	endif
endif

ifeq ($(lasx),yes)
	ifeq ($(comp),$(filter $(comp),gcc clang))
		CXXFLAGS += -mlasx
	endif
endif

CXXFLAGS += -DARCH=$(ARCH)

ifeq ($(optimize),yes)
	ifeq ($(debug),no)
		ifeq ($(comp),$(filter $(comp),clang icx))
			CXXFLAGS += -flto=full
			ifeq ($(target_windows),yes)
				CXXFLAGS += -fuse-ld=lld
			endif
			LDFLAGS += $(CXXFLAGS)
		else ifeq ($(comp),gcc)
			CXXFLAGS += -flto -flto-partition=one
			LDFLAGS += $(CXXFLAGS) -flto=jobserver
		else ifeq ($(comp),mingw)
			ifeq ($(uname_S),Linux)
				CXXFLAGS += -flto -flto-partition=one
				LDFLAGS += $(CXXFLAGS) -flto=jobserver
			endif
		endif
	endif
endif

.PHONY: help build profile-build epd-cleaner perft strip clean objclean profileclean rebuild config-sanity all default

default: help

help:
	@echo ""
	@echo "To compile chess-books, type:"
	@echo ""
	@echo "make -j build [ARCH=arch] [COMP=compiler]"
	@echo "make -j profile-build [ARCH=arch] [COMP=compiler]"
	@echo ""
	@echo "Supported targets:"
	@echo ""
	@echo "help                  > Display architecture details and build instructions"
	@echo "build                 > Build the executable"
	@echo "profile-build         > Build PGO-optimized executable"
	@echo "epd-cleaner           > Build standalone epd-cleaner"
	@echo "perft                 > Build and run Perft(5)"
	@echo "strip                 > Strip symbols from the executable"
	@echo "clean                 > Remove build files and profile data"
	@echo "rebuild               > Clean and rebuild"
	@echo ""
	@echo "Supported archs:"
	@echo ""
	@echo "native                > Auto-detect host processor via scripts/arch.sh (default)"
	@echo "x86-64-avx512icl      > x86 64-bit with AVX-512 (Intel Ice Lake or AMD Zen 4+)"
	@echo "x86-64-vnni512        > x86 64-bit with 512-bit VNNI"
	@echo "x86-64-avx512         > x86 64-bit with AVX-512"
	@echo "x86-64-avxvnni        > x86 64-bit with 256-bit VNNI"
	@echo "x86-64-bmi2           > x86 64-bit with BMI2"
	@echo "x86-64-avx2           > x86 64-bit with AVX2"
	@echo "x86-64-sse41-popcnt   > x86 64-bit with SSE4.1 and POPCNT"
	@echo "x86-64-modern         > Alias for x86-64-sse41-popcnt"
	@echo "x86-64-ssse3          > x86 64-bit with SSSE3"
	@echo "x86-64-sse3-popcnt    > x86 64-bit with SSE3 and POPCNT"
	@echo "x86-64                > x86 64-bit generic (SSE2)"
	@echo "x86-32-sse41-popcnt   > x86 32-bit with SSE4.1 and POPCNT"
	@echo "x86-32-sse2           > x86 32-bit with SSE2"
	@echo "x86-32                > x86 32-bit generic (MMX)"
	@echo "ppc-64                > PowerPC 64-bit"
	@echo "ppc-64-altivec        > PowerPC 64-bit with AltiVec"
	@echo "ppc-64-vsx            > PowerPC 64-bit with VSX"
	@echo "ppc-32                > PowerPC 32-bit"
	@echo "armv7                 > ARMv7 32-bit"
	@echo "armv7-neon            > ARMv7 32-bit with POPCNT and NEON"
	@echo "armv8                 > ARMv8 64-bit with POPCNT and NEON"
	@echo "armv8-dotprod         > ARMv8 64-bit with POPCNT, NEON, and dotprod"
	@echo "apple-silicon         > Apple Silicon (ARM64)"
	@echo "e2k                   > Elbrus 2000"
	@echo "general-64            > Generic 64-bit"
	@echo "general-32            > Generic 32-bit"
	@echo "riscv64               > RISC-V 64-bit"
	@echo "loongarch64           > LoongArch 64-bit"
	@echo "loongarch64-lsx       > LoongArch 64-bit with LSX"
	@echo "loongarch64-lasx      > LoongArch 64-bit with LASX"
	@echo ""
	@echo "Supported compilers:"
	@echo ""
	@echo "gcc                   > GNU compiler (default)"
	@echo "mingw                 > GNU compiler with MinGW under Windows"
	@echo "clang                 > LLVM Clang compiler"
	@echo "icx                   > Intel oneAPI DPC++/C++ Compiler"
	@echo "ndk                   > Google NDK for Android"
	@echo ""

config-sanity:
	@echo "Config:"
	@echo "debug: '$(debug)'"
	@echo "sanitize: '$(sanitize)'"
	@echo "optimize: '$(optimize)'"
	@echo "arch: '$(arch)'"
	@echo "bits: '$(bits)'"
	@echo "kernel: '$(uname_S)'"
	@echo "os: '$(OS)'"
	@echo "prefetch: '$(prefetch)'"
	@echo "popcnt: '$(popcnt)'"
	@echo "pext: '$(pext)'"
	@echo "sse: '$(sse)'"
	@echo "mmx: '$(mmx)'"
	@echo "sse2: '$(sse2)'"
	@echo "ssse3: '$(ssse3)'"
	@echo "sse41: '$(sse41)'"
	@echo "avx2: '$(avx2)'"
	@echo "avxvnni: '$(avxvnni)'"
	@echo "avx512: '$(avx512)'"
	@echo "vnni512: '$(vnni512)'"
	@echo "avx512icl: '$(avx512icl)'"
	@echo "altivec: '$(altivec)'"
	@echo "vsx: '$(vsx)'"
	@echo "neon: '$(neon)'"
	@echo "dotprod: '$(dotprod)'"
	@echo "arm_version: '$(arm_version)'"
	@echo "lsx: '$(lsx)'"
	@echo "lasx: '$(lasx)'"
	@echo "target_windows: '$(target_windows)'"
	@echo ""
	@echo "Flags:"
	@echo "CXX: $(CXX)"
	@echo "CXXFLAGS: $(CXXFLAGS)"
	@echo "LDFLAGS: $(LDFLAGS)"
	@echo ""
	@echo "Testing config sanity..."
	@test "$(debug)" = "yes" || test "$(debug)" = "no"
	@test "$(optimize)" = "yes" || test "$(optimize)" = "no"
	@test "$(arch)" = "any" || test "$(arch)" = "x86_64" || test "$(arch)" = "i386" || \
	 test "$(arch)" = "ppc64" || test "$(arch)" = "ppc" || test "$(arch)" = "e2k" || \
	 test "$(arch)" = "armv7" || test "$(arch)" = "arm64" || test "$(arch)" = "riscv64" || \
	 test "$(arch)" = "loongarch64"
	@test "$(comp)" = "gcc" || test "$(comp)" = "mingw" || test "$(comp)" = "clang" || \
	 test "$(comp)" = "icx"
	@echo ""

build: config-sanity
	$(MAKE) -f $(firstword $(MAKEFILE_LIST)) ARCH=$(ARCH) COMP=$(COMP) all

profile-build: config-sanity
	$(MAKE) -f $(firstword $(MAKEFILE_LIST)) ARCH=$(ARCH) COMP=$(COMP) objclean profileclean
	@echo ""
	@echo "Step 1/4. Building PGO instrumented executable ..."
	$(MAKE) -f $(firstword $(MAKEFILE_LIST)) ARCH=$(ARCH) COMP=$(COMP) gcc-profile-make
	@echo ""
	@echo "Step 2/4. Running benchmark for pgo-build ..."
	$(PGOBENCH) > PGOBENCH.out 2>&1
	tail -n 4 PGOBENCH.out
	@echo ""
	@echo "Step 3/4. Building final PGO optimized executable ..."
	$(MAKE) -f $(firstword $(MAKEFILE_LIST)) ARCH=$(ARCH) COMP=$(COMP) objclean
	$(MAKE) -f $(firstword $(MAKEFILE_LIST)) ARCH=$(ARCH) COMP=$(COMP) gcc-profile-use
	@echo ""
	@echo "Step 4/4. Deleting profile data ..."
	$(MAKE) -f $(firstword $(MAKEFILE_LIST)) ARCH=$(ARCH) COMP=$(COMP) profileclean

gcc-profile-make:
	$(MAKE) -f $(firstword $(MAKEFILE_LIST)) ARCH=$(ARCH) COMP=$(COMP) \
	EXTRACXXFLAGS='-fprofile-generate=profdir' \
	EXTRALDFLAGS='-lgcov' \
	all

gcc-profile-use:
	$(MAKE) -f $(firstword $(MAKEFILE_LIST)) ARCH=$(ARCH) COMP=$(COMP) \
	EXTRACXXFLAGS='-fprofile-use=profdir -fno-peel-loops -fno-tracer' \
	EXTRALDFLAGS='-lgcov' \
	all

all: $(EXE)

$(EXE): $(OBJS)
	+$(CXX) -o $@ $(OBJS) $(LDFLAGS)

$(BUILD)/%.o: src/%.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -MMD -MP -c -o $@ $<

epd-cleaner: config-sanity
	$(CXX) $(CXXFLAGS) -DEPD_CLEANER_STANDALONE $(CLEANER_SRCS) -o $(CLEANER) $(LDFLAGS)

perft: $(EXE)
	./$(EXE) perft 5

strip:
	$(STRIP) $(EXE)

objclean:
	$(RM) -r $(BUILD)

profileclean:
	$(RM) -r profdir
	$(RM) *.gcda *.gcno PGOBENCH.out

clean: objclean profileclean

rebuild: clean build

-include $(DEPS)
