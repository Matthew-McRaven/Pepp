# notes.o holds an SHT_NOTE section, which the pepp assembler cannot write.
# Override PREFIX to select a different binutils
PREFIX ?= riscv64-elf-
AS := $(PREFIX)as
ASFLAGS := -march=rv32i -mabi=ilp32

all: notes.o

%.o: %.s
	$(AS) $(ASFLAGS) $< -o $@

.PHONY: all
