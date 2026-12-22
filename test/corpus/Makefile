# Copyright (c) 2026 J. Stanley Warford, Matthew McRaven
#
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

# `make results` compiles each program in programs/ with the host compiler and prints the result of `main`. Copy each
# result into manifest.json. Pep/10's int has 16 bits, so a program computing a wider value prints a different result
# on the host.
CC ?= cc
OUT ?= build
PROGRAMS := $(basename $(notdir $(wildcard programs/*.c)))

results: $(addprefix $(OUT)/,$(PROGRAMS))
	@for p in $(PROGRAMS); do printf '%s %s\n' "$$p" "$$($(OUT)/$$p)"; done

$(OUT)/%: programs/%.c | $(OUT)
	printf '#include <stdio.h>\nint corpus_main(void);\nint main(void) { printf("%%d", corpus_main()); }\n' > $@.wrap.c
	$(CC) -std=c2x -Wall -Wextra -fsanitize=undefined -fno-sanitize-recover=all -Dmain=corpus_main -c -o $@.o $<
	$(CC) -fsanitize=undefined -o $@ $@.o $@.wrap.c

$(OUT):
	mkdir -p $@

.PHONY: results
