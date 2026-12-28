# Draws captured graphics tasks. Captures (4 MB of N64 memory + 64 bytes OSTask, made with an emulator) hold game data: keep them in build/.
#   make -f port/tests/gfx/Makefile SCENE=name [CAPTURES=dir] [OUT=dir] [DEFS=-DTEST_SYNC] [STRICT=1]     OUT/name.dol, for Dolphin or a console
#   make -f port/tests/gfx/Makefile count [OUT=dir]                         OUT/count, CPU side for qemu-ppc-static
DEVKITPRO ?= /opt/devkitpro
DEVKITPPC ?= $(DEVKITPRO)/devkitPPC
SCENE ?= scene
CAPTURES ?= build/gfx/captures
OUT ?= build/gfx
GC := $(DEVKITPPC)/bin/powerpc-eabi-gcc
FLAGS := -mogc -mcpu=750 -meabi -mhard-float -DGEKKO -O2 -Wall -std=gnu11 -Iport/include -I$(DEVKITPRO)/libogc/include $(if $(STRICT),-DPORT_STRICT) $(DEFS)
GFX := $(wildcard port/gx/*.c)
HDR := port/gx/gfx_int.h port/include/port.h
OBJ := $(patsubst port/gx/%.c,$(OUT)/o$(STRICT)/%.o,$(GFX)) $(OUT)/o$(STRICT)/gfx_ps.o $(OUT)/o$(STRICT)/screen.o

$(OUT)/$(SCENE).dol: $(OBJ) port/tests/gfx/scene.c port/tests/gfx/scene.S FORCE
	$(GC) $(FLAGS) -DSCENE_RAM='"$(CAPTURES)/$(SCENE).ram"' -DSCENE_TASK='"$(CAPTURES)/$(SCENE).task"' \
	  port/tests/gfx/scene.c port/tests/gfx/scene.S $(OBJ) -L$(DEVKITPRO)/libogc/lib/cube -Wl,-Map,$(OUT)/scene.map -Wl,--section-start,.init=0x80400000 -logc -lm -o $(OUT)/$(SCENE).elf
	$(DEVKITPRO)/tools/bin/elf2dol $(OUT)/$(SCENE).elf $@
	@rm $(OUT)/$(SCENE).elf

$(OUT)/o$(STRICT)/%.o: port/gx/%.c $(HDR)
	@mkdir -p $(@D)
	$(GC) $(FLAGS) -c $< -o $@
$(OUT)/o$(STRICT)/gfx_ps.o: port/gx/gfx_ps.S
	@mkdir -p $(@D)
	$(GC) $(FLAGS) -c $< -o $@
$(OUT)/o$(STRICT)/screen.o: port/platform/screen.c
	@mkdir -p $(@D)
	$(GC) $(FLAGS) -c $< -o $@

# everything of the graphics library that is still missing becomes an empty function
CC_L := powerpc-linux-gnu-gcc
FLAGS_L := -mcpu=750 -mhard-float -mno-altivec -fno-pic -no-pie -DGEKKO -D__gamecube__ -DGFX_PLAIN_C -fno-strict-aliasing -O2 -g1 -std=gnu11 -Iport/include -I$(DEVKITPRO)/libogc/include $(DEFS)
count: $(OUT)/count
$(OUT)/count: $(GFX) $(HDR) port/tests/gfx/count.c port/tests/gfx/Makefile
	@mkdir -p $(OUT)/l
	cd $(OUT)/l && $(CC_L) $(patsubst -I%,-I$(CURDIR)/%,$(filter-out -I/%,$(FLAGS_L))) $(filter -I/%,$(FLAGS_L)) -c $(addprefix $(CURDIR)/,$(GFX) port/tests/gfx/count.c)
	powerpc-linux-gnu-nm $(OUT)/l/*.o | awk '$$1 == "U" && $$2 ~ /^(GX_|PPC|VIDEO_|DC|IRQ_|gu|ps_gu|c_gu)/ { u[$$2] = 1 } $$2 == "T" { d[$$3] = 1 } END { for (s in u) if (!(s in d)) print ".globl " s "\n" s ":" ; print "li 3,0\nblr" }' > $(OUT)/l/stubs.s
	$(CC_L) -static -no-pie -Wl,-Ttext-segment=0x10000000 -Wl,--wrap=vtx_load $(OUT)/l/*.o $(OUT)/l/stubs.s -lm -o $@

.PHONY: FORCE count
FORCE:
