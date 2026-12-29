# Translate the N64 code and compile it.   make -f port/gen.mk [HOST=ppc-linux] [STRICT=1] [OPT=-Os] -j2
#   build/gc/gen/               generated C (about 14 MB, translated game code: never commit)
#   build/gc/obj-<host>/        objects and librecomp.a
# HOST=gc (default): powerpc-eabi-gcc from devkitPPC. HOST=ppc-linux: powerpc-linux-gnu-gcc, for tests with qemu-ppc-static.
ROM  ?= roms/us.z64
HOST ?= gc
OPT  ?= -O2
GEN  := build/gc/gen
DEVKITPPC ?= /opt/devkitpro/devkitPPC

ifeq ($(HOST),gc)
GEN_CC := $(DEVKITPPC)/bin/powerpc-eabi-gcc
GEN_AR := $(DEVKITPPC)/bin/powerpc-eabi-gcc-ar
GEN_CPU := -mogc -mcpu=750 -meabi -mhard-float
else
GEN_CC := powerpc-linux-gnu-gcc
GEN_AR := powerpc-linux-gnu-ar
GEN_CPU := -mcpu=750 -mhard-float -mno-altivec -fno-pic -no-pie -fno-stack-protector
endif
OBJ := build/gc/obj-$(HOST)$(if $(STRICT),-strict)

# r14 holds the N64 stack pointer in this code. No fused multiply-add: results must equal the N64's.
GEN_CFLAGS := $(GEN_CPU) $(OPT) -std=gnu11 -w -G0 -ffixed-r14 -ffp-contract=off -fno-trapping-math -fno-math-errno \
	-fno-asynchronous-unwind-tables -fno-ident -ffunction-sections -Iport/include -I$(GEN) $(if $(STRICT),-DPORT_STRICT)

.PHONY: all gen clean
all: gen
	$(MAKE) -f port/gen.mk $(OBJ)/librecomp.a

gen: $(GEN)/files.mk
$(GEN)/files.mk: cbfd/recomp.py cbfd/disasm.py port/runtime/hle.def port/runtime/patch.def $(ROM)
	python3 -m cbfd.recomp $(ROM) -o $(GEN)
	@touch $@

-include $(wildcard $(GEN)/files.mk)
$(OBJ)/librecomp.a: $(GEN_C:%.c=$(OBJ)/%.o)
	rm -f $@
	$(GEN_AR) rcs $@ $^

# rc_decl.h holds what every function takes and returns: when that changes, all callers must be compiled again
$(OBJ)/%.o: $(GEN)/%.c $(GEN)/rc_decl.h port/include/rc.h port/include/port.h
	@mkdir -p $(@D)
	$(GEN_CC) $(GEN_CFLAGS) -c $< -o $@

clean:
	rm -rf $(OBJ) $(GEN)
