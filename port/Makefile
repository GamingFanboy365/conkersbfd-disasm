# The whole port.   make -f port/Makefile -j2 [ROM=roms/us.z64] [STRICT=1] [STUBS="gfx audio rt"] [KEEP_GAME=1] [MODEL=1] [EARLY=old]
#   dol (default)  build/gc/conker.dol          packed; copy it to the SD card next to your ROM
#   iso            build/gc/conker.iso, .gcm    disc image with the ROM in it (for you only: it holds the game). The program also
#                                               finds the ROM inside this file when it lies on the SD card
#   hwtest         build/gc/hwtest-new.dol      console test without game data
# STRICT=1 adds checks to all parts but the translated game and fills memory with a pattern; directory build/gc-strict.
# The game with all checks is 20 MB, too much for the console: it runs in the test host only (port/gen.mk HOST=ppc-linux STRICT=1).
DEVKITPRO ?= /opt/devkitpro
DEVKITPPC ?= $(DEVKITPRO)/devkitPPC
export DEVKITPRO DEVKITPPC
ROM   ?= roms/us.z64
STUBS ?=
OUT   := build/gc$(if $(STRICT),-strict)$(if $(MODEL),-model)$(if $(EXTRA),-test)
O     := $(OUT)/obj-port
CC    := $(DEVKITPPC)/bin/powerpc-eabi-gcc
NM    := $(DEVKITPPC)/bin/powerpc-eabi-nm
OBJCOPY := $(DEVKITPPC)/bin/powerpc-eabi-objcopy
ELF2DOL := $(DEVKITPRO)/tools/bin/elf2dol
PY    := python3
BUILD ?= $(shell date -u +%m%d-%H%M)$(if $(STRICT),S)
SHA1  := $(shell $(PY) -c "import json;s=json.load(open('config/builds.json'))['us']['sha1'];print(','.join('0x'+s[i:i+8] for i in range(0,40,8)))")

CFLAGS := -mogc -mcpu=750 -meabi -mhard-float -DGEKKO -std=gnu11 -O2 -g1 -Wall -Wextra -ffunction-sections -fdata-sections \
	-Iport/include -I$(DEVKITPRO)/libogc/include $(if $(STRICT),-DPORT_STRICT -DRT_STRICT) $(EXTRA)
LIBS   := -L$(DEVKITPRO)/libogc/lib/cube -lfat -logc -lm
LINK   := -mogc -mcpu=750 -meabi -mhard-float -Wl,--gc-sections -Wl,--section-start,.init=0x80400000 -Wl,--wrap=PPCEarlyInit

# meter.c times these functions of the other parts
METER := -Wl,--wrap=gfx_run_task,--wrap=gfx_present,--wrap=audio_run_task,--wrap=GX_SetDrawDoneCallback
PLATFORM := crash di early gcmod main meter mmu pads rom romfile save screen sd sdlog sha1 stubs
OBJ := $(PLATFORM:%=$(O)/platform/%.o)
RECOMP :=
ifeq ($(filter gfx,$(STUBS)),)
OBJ += $(patsubst port/%.c,$(O)/%.o,$(wildcard port/gx/*.c)) $(patsubst port/%.S,$(O)/%.o,$(wildcard port/gx/*.S))
endif
ifeq ($(filter audio,$(STUBS)),)
OBJ += $(patsubst port/%.c,$(O)/%.o,$(wildcard port/audio/*.c)) $(patsubst port/%.S,$(O)/%.o,$(wildcard port/audio/*.S))
endif
ifeq ($(filter rt,$(STUBS)),)
OBJ += $(patsubst port/%.c,$(O)/%.o,$(wildcard port/runtime/*.c)) $(patsubst port/%.S,$(O)/%.o,$(wildcard port/runtime/*.S))
RECOMP := build/gc/obj-gc/librecomp.a
endif
# MODEL=1: an SD card in slot B made in software from the file sd.img or sdhc.img of the disc image (for Dolphin, which has no SD adapter)
ifneq ($(MODEL),)
OBJ += $(O)/tests/sdmodel.o
comma := ,
LINK += $(foreach f,ProbeEx GetID Lock LockSync Unlock Select SelectSD Deselect Attach Detach GetState ImmEx,-Wl$(comma)--wrap=EXI_$f)
CFLAGS += -DSD_MODEL -DMODEL_CHANNEL=1
endif
STUB_DEFS := $(if $(filter gfx,$(STUBS)),-DSTUB_GFX) $(if $(filter audio,$(STUBS)),-DSTUB_AUDIO) $(if $(filter rt,$(STUBS)),-DSTUB_RT)

.PHONY: dol iso hwtest clean FORCE
.DELETE_ON_ERROR:
dol: $(OUT)/conker.dol
iso: $(OUT)/conker.gcm
# the same file under the other usual name
$(OUT)/conker.gcm: $(OUT)/conker.iso
	ln -f $< $@

$(OUT)/conker.dol: $(OUT)/conker.elf $(OUT)/unpack.bin port/tools/packdol.py
	$(ELF2DOL) $< $(OUT)/conker-plain.dol
	$(PY) port/tools/packdol.py $(OUT)/conker-plain.dol $(OUT)/unpack.bin $@
$(OUT)/conker.iso: $(OUT)/conker.dol $(OUT)/apploader.bin port/tools/mkdisc.py port/tools/gcfiles.py port/tools/art.py $(ROM)
	$(PY) port/tools/mkdisc.py $< --rom $(ROM) --apploader $(OUT)/apploader.bin -o $@

# linked twice: the function names for the crash screen come from the first link, and lie behind all code
$(OUT)/conker.elf: $(OBJ) $(RECOMP) port/tools/names.py port/tools/memmap.py
	$(CC) $(LINK) $(METER) -Wl,--defsym,names_pass=1 -o $(O)/first.elf $(OBJ) $(RECOMP) $(LIBS)
	$(NM) $(O)/first.elf | grep -i ' t ' > $(O)/first.txt
	$(PY) port/tools/names.py $(O)/first.txt $(O)/names.c
	$(CC) $(CFLAGS) -c $(O)/names.c -o $(O)/names.o
	$(CC) $(LINK) $(METER) -Wl,--defsym,names_pass=2 -Wl,-Map,$(OUT)/conker.map -o $@ $(OBJ) $(O)/names.o $(RECOMP) $(LIBS)
	$(NM) $@ | grep -i ' t ' | cmp - $(O)/first.txt
	$(PY) port/tools/memmap.py $(OUT)/conker.map $@

# KEEP_GAME=1: link the translated game as it was built last, without looking for changes
ifneq ($(if $(KEEP_GAME),,$(RECOMP)),)
$(RECOMP): FORCE
	$(MAKE) -f port/gen.mk ROM=$(ROM)
endif

$(O)/platform/main.o: CFLAGS += -DBUILD_ID='"$(BUILD)"'
$(O)/platform/main.o: $(filter-out $(O)/platform/main.o,$(OBJ))
$(O)/platform/rom.o: CFLAGS += -DROM_SHA1=$(SHA1)
$(O)/platform/stubs.o: CFLAGS += $(STUB_DEFS)
$(O)/platform/stubs.o: FORCE
$(O)/platform/save.o: $(O)/card_art.h
$(O)/platform/save.o: CFLAGS += -I$(O)
$(O)/platform/gcmod.o: $(O)/gcmod.h
$(O)/platform/gcmod.o: CFLAGS += -I$(O)
# The processor set-up is platform/early.S. EARLY=old: libogc's own, which stopped on a real console (hardware test 3).
EARLY ?= new
EARLY_DEFS := $(if $(filter old,$(EARLY)),-DOLD_INIT)
$(O)/platform/early.o: CFLAGS += $(EARLY_DEFS)
$(O)/platform/early.o: FORCE
$(O)/platform/sd.o $(O)/tests/sdmodel.o: CFLAGS += -Wno-unused-parameter
$(O)/gx/%.o: CFLAGS += -Wno-unused-parameter
# the sound code allows fused multiply-add and paired singles
$(O)/audio/%.o: CFLAGS += -DAUDIO_GC -DAUDIO_FAST -ffp-contract=fast
$(O)/runtime/%.o: CFLAGS += -fno-strict-aliasing -fwrapv
$(O)/gx/%.o: CFLAGS += -fno-strict-aliasing

HEADERS := $(wildcard port/include/*.h port/platform/*.h port/gx/*.h port/audio/*.h port/runtime/*.h)
$(O)/%.o: port/%.c $(HEADERS) port/Makefile
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -c $< -o $@
$(O)/%.o: port/%.S $(HEADERS) port/Makefile
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -c $< -o $@
$(O)/card_art.h: port/tools/art.py cbfd/rom.py cbfd/sprites.py $(ROM)
	@mkdir -p $(@D)
	$(PY) $< --header $@ $(ROM)

$(O)/gcmod.h: port/tools/gcmod.py cbfd/rom.py cbfd/audio.py cbfd/textures.py $(ROM)
	@mkdir -p $(@D)
	$(PY) $< $(ROM) -o $@

BARE := -O2 -mcpu=750 -meabi -mno-sdata -ffreestanding -fno-builtin -fno-tree-loop-distribute-patterns -fno-asynchronous-unwind-tables -nostdlib -Wall -Wextra
$(OUT)/unpack.bin: port/platform/unpack/unpack.c port/platform/unpack/unpack.ld port/platform/bars.h
	@mkdir -p $(O)
	$(CC) $(BARE) -T port/platform/unpack/unpack.ld $< -o $(O)/unpack.elf
	$(OBJCOPY) -O binary -j .all $(O)/unpack.elf $@
$(OUT)/apploader.bin: port/platform/apploader/apploader.c port/platform/apploader/apploader.ld
	@mkdir -p $(O)
	$(CC) $(BARE) -T port/platform/apploader/apploader.ld $< -o $(O)/apploader.elf
	$(OBJCOPY) -O binary $(O)/apploader.elf $@

HW := hwtest crash screen mmu sdlog sd di
hwtest: $(OUT)/unpack.bin $(OUT)/apploader.bin
	@mkdir -p $(O)
	$(CC) $(CFLAGS) -Os -DBUILD_ID='"$(BUILD)"' -DAUDIO_GC $(EARLY_DEFS) $(HW:%=port/platform/%.c) port/platform/early.S port/audio/ai_gc.c port/audio/ai_ring.c port/audio/kernels_ps.S $(if $(MODEL),port/tests/sdmodel.c) $(LINK) -o $(OUT)/hwtest.elf $(LIBS)
	$(ELF2DOL) $(OUT)/hwtest.elf $(OUT)/hwtest-new-plain.dol
	$(PY) port/tools/packdol.py $(OUT)/hwtest-new-plain.dol $(OUT)/unpack.bin $(OUT)/hwtest-new.dol

clean:
	rm -rf $(O) $(OUT)/conker.elf $(OUT)/conker.map $(OUT)/conker*.dol $(OUT)/conker.iso $(OUT)/conker.gcm
