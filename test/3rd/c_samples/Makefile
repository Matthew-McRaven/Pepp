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

# `make expected` records each program's output with a host C compiler. `make runtime` builds the Pep/10 OS and
# compiler-rt for test/corpus/corpus.py.
#
#   make expected
#   make runtime PEPP=<pepp-term file or PATH command> BUILD=<output directory>
HERE     := $(dir $(abspath $(lastword $(MAKEFILE_LIST))))
PEPP     ?= pepp-term
# Make cannot check a bare name such as pepp-term, so products depend on the file or PATH command named by PEPP.
PEPP_BIN := $(firstword $(wildcard $(PEPP)) $(shell command -v $(PEPP) 2>/dev/null))
RTDIR    ?= $(HERE)../../../core/crt/compiler-rt
BUILD    ?= build
HOST_CC  ?= cc
# Programs whose behavior is undefined on the host, so their expected output is written by hand.
NO_HOST  := div0
HOST_PROGRAMS := $(filter-out $(NO_HOST),$(basename $(notdir $(wildcard $(HERE)*.d))))

RT_SRC := $(wildcard $(RTDIR)/*.c)
RT_OBJ := $(addprefix $(BUILD)/obj/rt/,$(notdir $(RT_SRC:.c=.o)))
LIBRT  := $(BUILD)/librt.a

.PHONY: runtime expected $(HOST_PROGRAMS:%=expected-%) clean

runtime: $(LIBRT) $(BUILD)/user.ld $(BUILD)/os.elf

$(BUILD)/obj/rt/%.o: $(RTDIR)/%.c $(wildcard $(RTDIR)/*.h) $(PEPP_BIN)
	@mkdir -p $(dir $@)
	$(PEPP) cc -O2 -c -o $@ $<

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

expected: $(HOST_PROGRAMS:%=expected-%)
$(HOST_PROGRAMS:%=expected-%): expected-%:
	@mkdir -p $(BUILD)/host
	$(HOST_CC) $(HERE)$*.c $(HERE)host_io.c -o $(BUILD)/host/$*
	$(BUILD)/host/$* > $(HERE)$*.txt

clean:
	rm -rf $(BUILD)
