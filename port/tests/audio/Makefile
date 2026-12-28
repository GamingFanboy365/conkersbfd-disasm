# Tests of port/audio.   make -C port/tests/audio [host|fuzz|dol] CAPS="a.cap b.cap"   Output: build/gc/audio-test
# Captures hold game data: keep them out of the repository.
ROOT := $(abspath ../../..)
OUT  ?= $(ROOT)/build/gc/audio-test
A    := $(ROOT)/port/audio
DEVKITPRO ?= /opt/devkitpro
DEVKITPPC ?= $(DEVKITPRO)/devkitPPC
OPT  ?= -O2
CAPS ?=
CAPTURE ?=

LCC  := powerpc-linux-gnu-gcc -mcpu=750 -Wall -Wextra $(OPT) -static -Wl,-Ttext-segment=0x10000000
TASK := $(A)/audio_task.c $(A)/mp3_synth.c $(A)/audio_fast.c
GCC  := $(DEVKITPPC)/bin/powerpc-eabi-gcc
GCF  := -mogc -mcpu=750 -meabi -mhard-float -DGEKKO -Wall -Wextra $(OPT) -ffp-contract=fast -ffunction-sections -fdata-sections \
	-I$(DEVKITPRO)/libogc/include
GSRC := $(wildcard $(A)/*.c) $(A)/kernels_ps.S

# dol: CAPTURE=file.cap builds a capture of at most 9 MB in
.PHONY: host fuzz dol replay ring
host: ring replay
replay: $(OUT)/replay $(OUT)/replay-fast
	for c in $(CAPS); do qemu-ppc-static $(OUT)/replay -q $$c || exit 1; qemu-ppc-static $(OUT)/replay-fast -q $$c || true; done
ring: $(OUT)/ring_test
	qemu-ppc-static $(OUT)/ring_test
dol: $(OUT)/audio_test.dol
# Random lists against the ROM's microcode
fuzz: $(OUT)/fuzz $(OUT)/replay
	$(OUT)/fuzz $(ROOT)/roms/us.z64 $(OUT)/fuzz.cap $(or $(N),2000) $(or $(SEED),1)
	qemu-ppc-static $(OUT)/replay -q $(OUT)/fuzz.cap
$(OUT)/fuzz: fuzz.c rsp.h | $(OUT)
	gcc -O2 -o $@ fuzz.c

$(OUT)/replay: replay.c $(TASK) $(A)/audio_int.h | $(OUT)
	$(LCC) -o $@ replay.c $(TASK)
$(OUT)/replay-fast: replay.c $(TASK) $(A)/audio_int.h | $(OUT)
	$(LCC) -DAUDIO_FAST -ffp-contract=fast -o $@ replay.c $(TASK)
$(OUT)/ring_test: ring_test.c $(A)/ai_ring.c $(A)/audio_int.h | $(OUT)
	$(LCC) -o $@ ring_test.c $(A)/ai_ring.c -lm
$(OUT)/audio_test.elf: dol_test.c $(GSRC) $(A)/audio_int.h $(CAPTURE) | $(OUT)
	$(GCC) $(GCF) $(EXTRA) $(if $(CAPTURE),-DCAPTURE='"$(abspath $(CAPTURE))"') -Wl,--gc-sections -Wl,--section-start,.init=0x80800000 \
	  -o $@ dol_test.c $(GSRC) -L$(DEVKITPRO)/libogc/lib/cube -logc -lm
$(OUT)/audio_test.dol: $(OUT)/audio_test.elf
	PATH=$(DEVKITPRO)/tools/bin:$$PATH elf2dol $< $@
$(OUT):
	mkdir -p $@
