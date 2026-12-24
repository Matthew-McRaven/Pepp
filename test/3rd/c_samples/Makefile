# Copyright (c) 2026 J. Stanley Warford, Matthew McRaven
# This program is free software: you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation, either version 3 of the License, or
# (at your option) any later version.
#
# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
# GNU General Public License for more details.
#
# You should have received a copy of the GNU General Public License
# along with this program.  If not, see <https://www.gnu.org/licenses/>.

# Compiles each program with pepp-term and links it against the Pep/10 OS and the compiler runtime. Only make is
# required. `make expected` also needs a host C compiler, to record the output the programs must print.
#
#   make PEPP=<pepp-term file or PATH command> BUILD=<output directory>
HERE     := $(dir $(abspath $(lastword $(MAKEFILE_LIST))))
PEPP     ?= pepp-term
# Make cannot check a bare name such as pepp-term, so products depend on the file or PATH command named by PEPP.
PEPP_BIN := $(firstword $(wildcard $(PEPP)) $(shell command -v $(PEPP) 2>/dev/null))
RTDIR    ?= $(HERE)../../../core/crt/compiler-rt
BUILD    ?= build
HOST_CC  ?= cc
CFLAGS   := -march=pep10 -I$(HERE)common
PROGRAMS := $(basename $(notdir $(wildcard $(HERE)*/*.d)))
# Programs whose behavior is undefined on the host, so their expected output is written by hand.
NO_HOST  := div0
HEADERS  := $(wildcard $(HERE)common/*.h $(RTDIR)/*.h)

COMMON_OBJ := $(BUILD)/obj/common/pep10_io.o
RT_SRC     := $(wildcard $(RTDIR)/*.c)
RT_OBJ     := $(addprefix $(BUILD)/obj/rt/,$(notdir $(RT_SRC:.c=.o)))
LIBRT      := $(BUILD)/librt.a

.PHONY: all runtime expected clean
# Keep the .pep files, which show what the compiler produced.
.SECONDARY:
all:

# C -> Pep/10 assembly. Each product depends on PEPP_BIN, so a new pepp-term rebuilds them all.
$(BUILD)/obj/%.pep: $(HERE)%.c $(HEADERS) $(PEPP_BIN)
	@mkdir -p $(dir $@)
	$(PEPP) cc $(CFLAGS) -S -o $@ $<

$(BUILD)/obj/rt/%.pep: $(RTDIR)/%.c $(HEADERS) $(PEPP_BIN)
	@mkdir -p $(dir $@)
	$(PEPP) cc $(CFLAGS) -O2 -I$(RTDIR) -S -o $@ $<

$(BUILD)/obj/%.o: $(BUILD)/obj/%.pep
	$(PEPP) as -march pep10 $< -o $@

# The compiler runtime defines the functions that replace multiplication, division and variable shifts.
$(LIBRT): $(RT_OBJ)
	rm -f $@
	$(PEPP) ar rcs $@ $(RT_OBJ)

$(BUILD)/os.pep: $(PEPP_BIN)
	@mkdir -p $(dir $@)
	$(PEPP) get --ch os --fig pep10os --type pep > $@
$(BUILD)/os.ld: $(PEPP_BIN)
	@mkdir -p $(dir $@)
	$(PEPP) get --ch os --fig pep10os --type ld > $@
$(BUILD)/os.o: $(BUILD)/os.pep
	$(PEPP) as -march pep10 $< -o $@
$(BUILD)/os.elf: $(BUILD)/os.o $(BUILD)/os.ld
	$(PEPP) ld -T $(BUILD)/os.ld -o $@ $(BUILD)/os.o

# The OS calls the user program at address 0, so the text section goes first.
$(BUILD)/user.ld: $(HERE)Makefile
	@mkdir -p $(dir $@)
	printf 'SECTIONS {\n  . = 0;\n  .text : { *(.text) }\n  .rodata : { *(.rodata) }\n  .data : { *(.data) }\n  .bss : { *(.bss) }\n}\n' > $@

# Builds what each user program links against besides its own objects, for test/corpus/corpus.py.
runtime: $(LIBRT) $(BUILD)/user.ld $(BUILD)/os.elf

# Copy the program, the OS and the expected output into one directory, since a test runs in a copy of it. -R takes the
# OS's symbols (e.g., charOut) without linking the OS into the program.
define program
$(BUILD)/$(1)/$(1).elf: $(BUILD)/obj/$(1)/$(1).o $(COMMON_OBJ) $(LIBRT) $(BUILD)/user.ld $(BUILD)/os.elf
	@mkdir -p $$(dir $$@)
	$(PEPP) ld -T $(BUILD)/user.ld -R $(BUILD)/os.elf -o $$@ $(BUILD)/obj/$(1)/$(1).o $(COMMON_OBJ) $(LIBRT)
$(BUILD)/$(1)/os.elf: $(BUILD)/os.elf
	@mkdir -p $$(dir $$@)
	cp $$< $$@
$(BUILD)/$(1)/$(1).d: $(HERE)$(1)/$(1).d
	@mkdir -p $$(dir $$@)
	cp $$< $$@
$(BUILD)/$(1)/expected.txt: $(HERE)$(1)/expected.txt
	@mkdir -p $$(dir $$@)
	cp $$< $$@
all: $(BUILD)/$(1)/$(1).elf $(BUILD)/$(1)/os.elf $(BUILD)/$(1)/$(1).d $(BUILD)/$(1)/expected.txt

ifeq ($(filter $(1),$(NO_HOST)),)
# Run the program built for the host and write its output as the expected output. No other target depends on it, so a
# normal build never needs the host compiler.
.PHONY: expected-$(1)
expected-$(1):
	@mkdir -p $(BUILD)/host
	$(HOST_CC) -I$(HERE)common $(HERE)$(1)/$(1).c $(HERE)common/host_io.c -o $(BUILD)/host/$(1)
	$(BUILD)/host/$(1) > $(HERE)$(1)/expected.txt
expected: expected-$(1)
endif
endef
$(foreach name,$(PROGRAMS),$(eval $(call program,$(name))))

clean:
	rm -rf $(BUILD)
