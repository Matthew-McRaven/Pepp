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

# `make expected` compiles each program with a host C compiler, and writes its output to the .txt file that its .d test
# compares against.
HERE     := $(dir $(abspath $(lastword $(MAKEFILE_LIST))))
BUILD    ?= build
HOST_CC  ?= cc
# Programs whose behavior is undefined on the host, so their expected output is written by hand.
NO_HOST  := div0
HOST_PROGRAMS := $(filter-out $(NO_HOST),$(basename $(notdir $(wildcard $(HERE)*.d))))

.PHONY: expected $(HOST_PROGRAMS:%=expected-%) clean

expected: $(HOST_PROGRAMS:%=expected-%)
$(HOST_PROGRAMS:%=expected-%): expected-%:
	@mkdir -p $(BUILD)/host
	$(HOST_CC) $(HERE)$*.c $(HERE)host_io.c -o $(BUILD)/host/$*
	$(BUILD)/host/$* > $(HERE)$*.txt

clean:
	rm -rf $(BUILD)
