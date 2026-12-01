# gnu.elf's .debug_info cannot be decoded by CompileUnitReader. Ensures that addr2line fails gracefully.
# Override PREFIX to select a different binutils
PREFIX ?= riscv64-elf-
AS := $(PREFIX)as
LD := $(PREFIX)ld
ASFLAGS := -march=rv32i -mabi=ilp32 -gdwarf-5 --debug-prefix-map=$(CURDIR)=.

all: gnu.elf

gnu.elf: gnu.s
	$(AS) $(ASFLAGS) $< -o $@.o
	$(LD) -m elf32lriscv -Ttext=0x100 -e _start --build-id=none $@.o -o $@
	rm -f $@.o

.PHONY: all
