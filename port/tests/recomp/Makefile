# Differential test of the recompiled code, run from the repository root:
#   make -f port/tests/recomp/Makefile IMAGE=<4 MB dump of N64 memory from the running game>      [STRICT=1] [TESTS=4]
# The dump gives the functions real global data to work on. Everything built goes to build/gc/test (ROM data: never commit).
D   := port/tests/recomp
GEN := build/gc/gen
OUT := build/gc/test$(if $(STRICT),-strict)
LIB := build/gc/obj-ppc-linux$(if $(STRICT),-strict)/librecomp.a
CC  := powerpc-linux-gnu-gcc
CF  := -mcpu=750 -mno-altivec -fno-pic -no-pie -O2 -g1 -U_FORTIFY_SOURCE -ffp-contract=off -fno-strict-aliasing -std=gnu11 -Iport/include -I$(GEN) -I$(D)
TESTS ?= 4

run: $(OUT)/difftest
	qemu-ppc-static $< $(OUT) $(IMAGE) -n $(TESTS)

$(LIB): FORCE
	$(MAKE) -f port/gen.mk HOST=ppc-linux $(if $(STRICT),STRICT=1)
$(OUT)/wrappers.c: $(D)/mktest.py $(GEN)/files.mk
	python3 $(D)/mktest.py $(GEN) $(OUT)
$(OUT)/wrappers.o: $(OUT)/wrappers.c $(D)/test.h $(D)/interp.h
	$(CC) $(CF) -ffixed-r14 -c $< -o $@
$(OUT)/%.o: $(D)/%.c $(D)/test.h $(D)/interp.h $(D)/capture.h
	@mkdir -p $(OUT)
	$(CC) $(CF) -Wall $(if $(STRICT),-DPORT_STRICT) -c $< -o $@
$(OUT)/difftest: $(OUT)/wrappers.o $(OUT)/interp.o $(OUT)/difftest.o $(LIB)
	$(CC) -static -no-pie -Wl,-Ttext-segment=0x10000000 $^ -lm -o $@
FORCE:
.PHONY: run FORCE
