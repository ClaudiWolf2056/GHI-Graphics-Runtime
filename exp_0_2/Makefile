DEVKITPRO ?= /opt/devkitpro
DEVKITPPC ?= $(DEVKITPRO)/devkitPPC

CC        := $(DEVKITPPC)/bin/powerpc-eabi-gcc
ELF2RPL   := $(DEVKITPRO)/tools/bin/elf2rpl
WUHBTOOL  := $(DEVKITPRO)/tools/bin/wuhbtool
LATTE_ASM := $(DEVKITPRO)/tools/bin/latte-assembler

WUT_ROOT  := $(DEVKITPRO)/wut
SPECS     := $(WUT_ROOT)/share/wut.specs

CFLAGS    := -O2 -Wall -Wextra -mcpu=750 -meabi -mhard-float \
             -ffunction-sections -fdata-sections \
             -I$(WUT_ROOT)/include -Ibuild
LDFLAGS   := -specs=$(SPECS) -Wl,--gc-sections -L$(WUT_ROOT)/lib -lwut -lm

TARGET    := ghi_exp_0_2

.PHONY: all clean

all: $(TARGET).wuhb

build:
	mkdir -p build

shaders/tri.gsh: shaders/tri.vsh shaders/tri.psh
	$(LATTE_ASM) assemble --vsh=shaders/tri.vsh --psh=shaders/tri.psh --align $@

build/tri_gsh.h: shaders/tri.gsh | build
	bash gen_gsh_header.sh $< $@

build/main.o: src/main.c build/tri_gsh.h | build
	$(CC) $(CFLAGS) -c $< -o $@

$(TARGET).elf: build/main.o
	$(CC) $< $(LDFLAGS) -o $@

$(TARGET).rpx: $(TARGET).elf
	$(ELF2RPL) $< $@

$(TARGET).wuhb: $(TARGET).rpx
	$(WUHBTOOL) $< $@ \
		--name="GHI EXP 0.2" \
		--short-name="GHI EXP 0.2" \
		--author="ClaudiWolf2056 & Mafiacoding"

clean:
	rm -rf build $(TARGET).elf $(TARGET).rpx $(TARGET).wuhb
