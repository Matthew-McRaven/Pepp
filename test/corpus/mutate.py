#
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

"""Mutation-test compiler-rt's Pep/10 assembly.

  python3 test/corpus mutate                    run compiler_rt.c with the unaltered routines, then on RV32
  python3 test/corpus mutate muldi3             also run it once for each instruction of muldi3.pep, with that
                                                instruction replaced by NOP, and list the mutants that survive
  python3 test/corpus mutate udivmodsi4 divsi3  mutate several routines

A mutant is the runtime with one instruction replaced by NOP. compiler_rt.c compares each routine with its C version,
and its main returns 0 if all results match. Otherwise main returns 1000 times the number of the first failing check in
its checks array, plus the index of the first pair of operands in that check with differing results, both counted from
1. For example, "Main failed with return value 2005" means that the fifth pair of check_long, the second check, failed.
Each check varies its second operand fastest, and check_shift starts that operand, the count, at -1. The value does not
identify the routine, so read that check's comparisons.

A mutant is killed if compiler_rt.c does not build with it, main returns a value other than 0, or the program does not
halt within MAX_STEPS steps. Raise MAX_STEPS if new test values make the unaltered program exceed it. A mutant that
survives points to a missing test value, an instruction that never changes a result (e.g., a branch to a faster path),
or code that only test/core/driver/compiler_rt.cpp tests (e.g., the mask in mulsi3.pep, since C cannot set the byte it
masks). Read the code to tell which. Each survivor is listed as the file, the line number and the replaced instruction.

The unaltered routines run first, since a test that always fails would kill every mutant. compiler_rt.c then runs again
for RV32, where int has 32 bits, and compares the C versions with tacemu's operators. mutate runs the pepp-term given by
--pepp-term, PEPP_TERM or PATH. In `scripts/fuzz shell`, PATH holds the fuzz build's. The routines come from core/crt in
this repository, so a changed routine needs no rebuild.

Exits with 1 if the unaltered routines or the C versions fail, and otherwise with 0, even if mutants survive.
"""

import argparse
import concurrent.futures
import os
import pathlib
import re
import shutil
import tempfile

from term import CRT, HERE, CommandFailed, add_pepp_term, run_executable, run_pepp

ROUTINES = pathlib.Path("compiler-rt", "pep10")
TEST = HERE / "compiler_rt.c"
# The unaltered program takes about 1 million steps.
MAX_STEPS = 2_000_000
INSTRUCTION = re.compile(r"(\S+:)?\s*[A-Z]+\b.*")


def run_test(arguments, crt):
    """Returns None if the test passes with the runtime built from a directory like core/crt, or else the error."""
    with tempfile.TemporaryDirectory() as scratch:
        elf = pathlib.Path(scratch, "test.elf")
        try:
            run_pepp(arguments.pepp_term, ["cc", "-O1", "-resource-dir", crt, "-o", elf, TEST], quiet=True)
            ran = run_executable(elf, arguments, max_steps=MAX_STEPS, quiet=True)
        except CommandFailed as error:
            return str(error)
    # The OS prints main's result unless it is 0.
    return ran.stdout.strip() or None


def run_rv32_test(arguments):
    """Returns None if the C versions match tacemu's operators on RV32, or else the error."""
    with tempfile.TemporaryDirectory() as scratch:
        il = pathlib.Path(scratch, "test.pept")
        try:
            run_pepp(arguments.pepp_term, ["cc", "-march=rv32", "-O1", "--emit-tac", il, TEST], quiet=True)
            ran = run_pepp(arguments.pepp_term, ["tacemu", il], quiet=True)
        except CommandFailed as error:
            return str(error)
    result = ran.stdout.strip()
    return None if result == "0" else result


def survives(arguments, routine, index):
    """Returns whether the test passes after NOP replaces the instruction at a line index of the routine."""
    with tempfile.TemporaryDirectory() as scratch:
        crt = shutil.copytree(CRT, pathlib.Path(scratch, "crt"))
        path = crt / ROUTINES / f"{routine}.pep"
        lines = path.read_text().splitlines()
        lines[index] = f"{INSTRUCTION.fullmatch(lines[index])[1] or ''} NOP"
        path.write_text("\n".join(lines) + "\n")
        return run_test(arguments, crt) is None


def mutate_routine(pool, arguments, routine):
    lines = (CRT / ROUTINES / f"{routine}.pep").read_text().splitlines()
    mutants = [index for index, line in enumerate(lines) if INSTRUCTION.fullmatch(line)]
    passed = list(pool.map(lambda index: survives(arguments, routine, index), mutants))
    survivors = [index for index, survived in zip(mutants, passed) if survived]
    print(f"{routine}: {len(mutants)} mutants, {len(survivors)} survived")
    for index in survivors: print(f"  {routine}.pep:{index + 1}: {lines[index]}")


def run_mutate(arguments):
    if unknown := set(arguments.routines) - set(arguments.names):
        arguments.error(f"no assembly for {', '.join(sorted(unknown))}")
    if failure := run_test(arguments, CRT):
        print(f"FAIL: unaltered routines\n{failure}")
        return 1
    print("PASS: unaltered routines")
    if failure := run_rv32_test(arguments):
        print(f"FAIL: C versions on RV32\n{failure}")
        return 1
    print("PASS: C versions on RV32")
    with concurrent.futures.ThreadPoolExecutor(arguments.jobs) as pool:
        for routine in arguments.routines: mutate_routine(pool, arguments, routine)
    return 0


def add_parser(commands):
    names = sorted(path.stem for path in (CRT / ROUTINES).glob("*.pep"))
    parser = commands.add_parser("mutate", help="mutation-test compiler-rt's Pep/10 assembly", description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("routines", nargs="*", metavar="ROUTINE", help=f"one of {', '.join(names)}")
    add_pepp_term(parser)
    parser.add_argument("-j", "--jobs", type=int, metavar="N", default=os.cpu_count(),
                        help="number of mutants to run at once (default: the number of CPUs)")
    parser.set_defaults(run=run_mutate, error=parser.error, names=names)
