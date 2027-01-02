# Records GCC's assembly for one program and the objects assembled from it by GNU as.
# The committed files are from GCC 15.2.0 and binutils 2.45.1.
# Override PREFIX to select a different GCC and binutils
PREFIX ?= riscv64-elf-
CC := $(PREFIX)gcc
AS := $(PREFIX)as
TARGET := -march=rv32i -mabi=ilp32
LEVELS := O0 O1 O2

all: $(LEVELS:%=program.%.o)

# medany makes GCC fill the jump table of select() with label differences.
program.O2.s: MODEL := -mcmodel=medany
program.%.s: program.c
	$(CC) $(TARGET) $(MODEL) -std=c23 -$* -S $< -o $@

# Pepp has no linker relaxation.
program.%.o: program.%.s
	$(AS) $(TARGET) -mno-relax $< -o $@

clean:
	rm -f $(LEVELS:%=program.%.s) $(LEVELS:%=program.%.o)

.PHONY: all clean
.SECONDARY:
