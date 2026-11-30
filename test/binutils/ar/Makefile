# Regenerates each group's members/ and each test's NAME.a.expected archive via GNU ar.
# Override PREFIX to select a different binutils
PREFIX ?= riscv64-elf-
AR := $(PREFIX)ar
PYTHON ?= python3
GROUPS := create modify read names duplicates

all: members
	for test in */*.d; do $(PYTHON) ../../run_dump_test.py --redirect ar $(AR) --record $$test || exit 1; done

# A test sees only its own directory, so each group gets its own copy of the members it needs. The
# members come out of a GNU-built archive. duplicates/members/dup/a.o holds odd.txt's bytes, so an
# archive can hold two different members called a.o.
members:
	for group in $(GROUPS); do rm -rf $$group/members && mkdir -p $$group/members; done
	cd read/members && $(AR) x ../../../data/ar-mixed-members/regular.a
	cp read/members/* create/members/
	cp read/members/* modify/members/
	: > create/members/empty.txt
	mkdir -p names/members/dir duplicates/members/dup
	cp read/members/a.o names/members/fifteen_chars.o
	cp read/members/a.o names/members/sixteen__chars.o
	cp read/members/a.o names/members/dir/b.o
	cp read/members/odd.txt "names/members/my file.txt"
	cp read/members/a.o duplicates/members/
	cp read/members/odd.txt duplicates/members/dup/a.o

.PHONY: all members
