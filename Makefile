# DOOM for transputer networks -- PC build (reference renderer + simulator)
#
#   make            build/doom_pc (headless reference / render node) and
#                   build/gds_sim (GDS-II simulator, drives N render nodes)
#   make check-c89  compile the portable code (src/ gds/) in strict C89
#                   with gcc and clang, as a stand-in for the Helios compiler
#   make test       unit tests (FixedMul bit-exactness...)
#   make check-uchar  demos with unsigned plain char (as on Helios) must be
#                   frame-identical to the normal build
#   make check-align  demos + all E1 maps under UBSan alignment checks:
#                   no unaligned access (a T800 would read wrong data)
#   make M32=1      32-bit build (ILP32, like the transputer); needs gcc-multilib
#
# src/      DOOM core, strict C89 (shared with the transputer build)
# gds/      GDS-II side code (scaling, link message format), strict C89
# platform/pc/  PC platform layer (POSIX allowed)
# sim/      PC-only simulator

CC      ?= gcc
OPT     ?= -O2 -g
ARCH    := $(if $(M32),-m32,)
WARN    := -Wall -Wno-misleading-indentation -Wno-unused-but-set-variable
C89     := -std=c89 -pedantic
# DOOM relies on two's complement wrap-around of signed overflow (as on the
# transputer): tell gcc/clang not to optimise it away.
FLAGS   := -fwrapv
# rebuild objects when a header changes
DEP     := -MMD -MP
DEFS    := -DNORMALUNIX -DDOOM_PROFILE
INC     := -Isrc -Igds
B       := build$(if $(M32),32,)

CORE_SRC := $(filter-out src/i_%.c,$(wildcard src/*.c))
GDS_SRC  := gds/crc32.c gds/gds_scale.c gds/stripmsg.c
PC_SRC   := $(wildcard platform/pc/*.c)

CORE_OBJ := $(patsubst src/%.c,$(B)/core/%.o,$(CORE_SRC))
GDS_OBJ  := $(patsubst gds/%.c,$(B)/gds/%.o,$(GDS_SRC))
PC_OBJ   := $(patsubst platform/pc/%.c,$(B)/pc/%.o,$(PC_SRC))

all: $(B)/doom_pc $(B)/gds_sim

$(B)/core/%.o: src/%.c | $(B)/core
	$(CC) $(C89) $(FLAGS) $(ARCH) $(OPT) $(WARN) $(DEFS) $(INC) $(DEP) -c $< -o $@

$(B)/gds/%.o: gds/%.c | $(B)/gds
	$(CC) $(C89) $(FLAGS) $(ARCH) $(OPT) $(WARN) $(INC) $(DEP) -c $< -o $@

$(B)/pc/%.o: platform/pc/%.c | $(B)/pc
	$(CC) -std=gnu99 $(FLAGS) $(ARCH) $(OPT) $(WARN) $(DEFS) $(INC) $(DEP) -c $< -o $@

$(B)/doom_pc: $(CORE_OBJ) $(GDS_OBJ) $(PC_OBJ)
	$(CC) $(ARCH) $(OPT) $^ -o $@ -lm

$(B)/gds_sim: sim/gds_sim.c $(GDS_OBJ)
	$(CC) -std=gnu99 $(ARCH) $(OPT) $(WARN) $(INC) $^ -o $@

$(B)/core $(B)/gds $(B)/pc $(B)/test:
	mkdir -p $@

# strict C89 syntax check of the portable code with two compilers
check-c89:
	@for cc in gcc clang; do \
	  echo "== $$cc -std=c89 -pedantic"; \
	  for f in $(CORE_SRC) $(GDS_SRC); do \
	    $$cc $(C89) -Wall -Wno-misleading-indentation -Wno-unused-but-set-variable \
	      $(DEFS) $(INC) -fsyntax-only $$f || exit 1; \
	  done; \
	  $$cc $(C89) -Wall -D__TRAN -Igds -Itests/fake_helios \
	    -fsyntax-only gds/helios/gdsrecv.c gds/helios/gdsfast.c \
	    platform/pc/i_send.c platform/pc/i_lasync.c platform/pc/i_dlink.c || exit 1; \
	done; echo "C89 check: OK (no errors)"

$(B)/test/test_fixedmul: tests/test_fixedmul.c src/m_fixed.c | $(B)/test
	$(CC) -std=gnu99 $(ARCH) -O2 $(INC) -Isrc $^ -o $@

$(B)/test/test_findmark: tests/test_findmark.c platform/pc/i_mark.c | $(B)/test
	$(CC) $(C89) -Wall $(ARCH) -O2 $^ -o $@

$(B)/test/test_placestrip: tests/test_placestrip.c gds/gds_scale.c | $(B)/test
	$(CC) -std=gnu99 $(ARCH) -O2 $(INC) $^ -o $@

$(B)/test/test_snapshot: tests/test_snapshot.c src/r_snap.c | $(B)/test
	$(CC) -std=gnu99 $(ARCH) -O2 $(WARN) $(INC) $^ -o $@

test: $(B)/test/test_fixedmul $(B)/test/test_placestrip $(B)/test/test_snapshot \
      $(B)/test/test_findmark
	$(B)/test/test_fixedmul
	$(B)/test/test_placestrip
	$(B)/test/test_snapshot
	$(B)/test/test_findmark

# Helios' compiler has an unsigned plain char (limits.h: CHAR_MIN 0).
# Plays the 3 demos with -funsigned-char and compares frame by frame with
# the normal build. Needs the WAD in wad/ (doom1.wad).
check-uchar: $(B)/doom_pc
	@$(MAKE) --no-print-directory B=build_uc OPT="-O2 -funsigned-char" build_uc/doom_pc
	@cd wad && for d in 1 2 3; do \
	  ../$(B)/doom_pc -vtime -timedemo demo$$d -framelog ref_$$d.log >/dev/null 2>&1; \
	  ../build_uc/doom_pc -vtime -timedemo demo$$d -framelog uc_$$d.log >/dev/null 2>&1; \
	  cmp -s ref_$$d.log uc_$$d.log || { echo "demo$$d: DIFFERENT"; exit 1; }; \
	  echo "demo$$d: identical ($$(wc -l < uc_$$d.log) frames)"; \
	done

# A T800 has no unaligned loads (a word read at an address that is not a
# multiple of 4 silently returns the wrong word). UBSan's alignment check
# flags every such access on the PC: play the 3 demos and the 9 maps of
# episode 1 and fail on the first report. Needs the WAD in wad/.
check-align:
	@$(MAKE) --no-print-directory B=build_al \
	  OPT="-O1 -g -fsanitize=alignment -fno-sanitize-recover=alignment" build_al/doom_pc
	@cd wad && for run in "-timedemo demo1" "-timedemo demo2" "-timedemo demo3" \
	    "-warp 1 1" "-warp 1 2" "-warp 1 3" "-warp 1 4" "-warp 1 5" \
	    "-warp 1 6" "-warp 1 7" "-warp 1 8" "-warp 1 9"; do \
	  ../build_al/doom_pc -vtime -quitafter 6000 $$run >/dev/null 2>align.log; \
	  if grep -q "runtime error" align.log; then \
	    echo "$$run: MISALIGNED ACCESS"; grep "runtime error" align.log; exit 1; fi; \
	  echo "$$run: no misaligned access"; \
	done

# Central logic node (gds_sim -logic): 3 demos identical to the single
# node with 1 to 11 render nodes (tests/logique-centrale.sh)
check-logic: $(B)/doom_pc $(B)/gds_sim
	B=$(B) tests/logique-centrale.sh

clean:
	rm -rf build build32 build_uc build_al

-include $(wildcard build/*/*.d build32/*/*.d build_uc/*/*.d build_al/*/*.d)

.PHONY: check-logic all check-c89 check-uchar check-align test clean
