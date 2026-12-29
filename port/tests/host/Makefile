# Test host: the recompiled game for Linux on PowerPC. See README.md.
#   make -j2                               translates and compiles the game with port/gen.mk first
#   make STRICT=1                          checks, slower; separate object directory
#   make test                              runtime tests, need only the ROM
ROOT   := ../../..
LIB    ?= $(ROOT)/build/gc/obj-ppc-linux$(if $(STRICT),-strict)/librecomp.a
OUT    ?= ../../../build/host$(if $(STRICT),-strict)
ROM    ?= ../../../roms/us.z64
CC     := powerpc-linux-gnu-gcc
RUN    ?= qemu-ppc-static
CFLAGS := -std=gnu11 -O2 -g1 -mcpu=750 -fno-pie -fno-strict-aliasing -fwrapv -I../../include -I../../runtime -I. $(if $(STRICT),-DRT_STRICT) $(EXTRA)
WARN   := -Wall -Wextra
LDFLAGS := -static -no-pie -Wl,--wrap=hle_osRecvMesg
GAMEWRAP := -Wl,--wrap=N_heap_alloc,--wrap=N_heap_alloc_tagged,--wrap=hle_inflate_wrapper
RT     := threads os lib inflate boot textures pictures
RTOBJ  := $(RT:%=$(OUT)/rt_%.o) $(OUT)/rt_switch.o
HOST   := $(OUT)/host.o $(OUT)/stubs.o

$(OUT)/game: $(HOST) $(RTOBJ) $(LIB)
	$(CC) $(LDFLAGS) $(GAMEWRAP) -o $@ $^ -lm
$(OUT)/rt_%.o: ../../runtime/%.c ../../runtime/rt.h ../../include/port.h | $(OUT)
	$(CC) $(CFLAGS) $(WARN) -c -o $@ $<
$(OUT)/rt_switch.o: ../../runtime/switch.S | $(OUT)
	$(CC) -c -o $@ $<
$(OUT)/%.o: %.c host.h ../../include/port.h | $(OUT)
	$(CC) $(CFLAGS) $(WARN) -c -o $@ $<
$(OUT):
	mkdir -p $@

$(OUT)/test_runtime: host.c stubs.c test_runtime.c $(RTOBJ)
	$(CC) $(CFLAGS) $(WARN) $(LDFLAGS) -DTEST_RUNTIME -o $@ host.c stubs.c test_runtime.c $(filter-out %boot.o %textures.o,$(RTOBJ))
ifeq ($(origin LIB),file)
$(LIB): FORCE
	$(MAKE) -C $(ROOT) -f port/gen.mk HOST=ppc-linux $(if $(STRICT),STRICT=1)
endif
FORCE:

test: $(OUT)/test_runtime
	python3 inflate_list.py $(ROM) > $(OUT)/inflate.txt
	QUIET=1 INFLATE_LIST=$(OUT)/inflate.txt ROM=$(ROM) VBLANKS=100000 $(RUN) $<
	QUIET=1 ROM_DELAY=2000 ROM=$(ROM) VBLANKS=100000 $(RUN) $<
.PHONY: test FORCE
