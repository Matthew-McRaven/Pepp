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

"""Compile and run each program, and compare main's result with the manifest's.

  python3 test/corpus check                          check every program at -O0 and -O1
  python3 test/corpus check matrix -O 0              check one program at one level
  python3 test/corpus check collatz --emu -- -fno-peephole2
                                                     pass the flags after -- to cc
  python3 test/corpus check collatz --keep           also write each program's IL to ./corpus/NAME.O<level>.pept, and
                                                     its Pep/10 assembly to ./corpus/NAME.O<level>.pep
  python3 test/corpus check collatz --emu            also run each program on the Pep/10 simulator
  python3 test/corpus check --each-pass              add one optional pass at a time, and report the first that makes a
                                                     program fail

To inspect the passes, keep a program's unoptimized IL and give it to tac:
  python3 test/corpus check collatz -O 0 --keep
  pepp-term tac -O1 --print-changed --side-by-side -o /dev/null corpus/collatz.O0.pept

--keep also writes the library's IL to ./corpus/libc. If the backend rejects a program, --keep reports the error without
failing the check. To run a kept IL file:
  pepp-term tacemu corpus/collatz.O0.pept --extra-module=test/corpus/_exit.pept \\
    $(printf -- '--extra-module=%s ' corpus/libc/*.pept)

check prints the stderr of cc. --each-pass limits cc with --opt-bisect and discards the stderr of each command that
exits with 0. cc then restores SSA form with gcm if needed. cc legalizes the IL only for the backend, so only --emu
checks legalization.

--emu links each program with compiler-rt and the C library, and runs it under the Pep/10 OS, so a failure that appears
only there points to a bug in the backend, the assembler or the linker. With --keep, it also writes each executable to
./corpus. To try a change to compiler-rt or core/crt/libc without rebuilding pepp-term, run from the repository's root
and add `-- -resource-dir core/crt`.

The exit code is 0 if every program that runs passes.
"""

import argparse
import pathlib
import re
import tempfile

from manifest import find_programs
from term import LEVELS, CommandFailed, build_libc, optional_passes, run_executable, run_il, run_pepp

KEEP = pathlib.Path("corpus")
# The levels check runs by default. -O2 differs from -O1 only in the register allocator's limit, so CTest runs it once.
CHECKED_LEVELS = [0, 1]
# tacemu prints this message when a program calls exit(0).
EXIT_SUCCESS_MESSAGE = "@_exit ^success: trap"
# The OS prints this message last, unless main returns 0.
MAIN_FAILED = re.compile(r"Main failed with return value (-?\d+)$")
# The OS prints one of these messages last when it stops a program. emu still exits with 0.
OS_ERROR = re.compile(r"(?:Could not find system call|ERROR: Invalid (?:trap addressing mode|DECI input)).*$")


def write_assembly(program, level, asm, flags, arguments):
    """Compiles the program to Pep/10 assembly. Prints the error if the backend rejects the program."""
    # A failing cc leaves the previous file in place.
    asm.unlink(missing_ok=True)
    try:
        run_pepp(arguments.pepp_term, ["cc", *flags, "-S", "-o", asm, program.source], quiet=True)
    except CommandFailed as error:
        print(f"NOTE: {program.name} -O{level}: no assembly: {error}")


def main_result(il, arguments):
    """Returns the result of main printed by tacemu, or 0 if the program calls exit(0)."""
    try:
        return run_il(il, arguments, quiet=True).stdout.strip()
    except CommandFailed as error:
        if EXIT_SUCCESS_MESSAGE in str(error): return "0"
        raise


def emulated_result(elf, arguments, quiet):
    """Returns the result of main reported by the OS. Raises CommandFailed if the OS stops the program."""
    printed = run_executable(elf, arguments, quiet=quiet).stdout.strip()
    if os_error := OS_ERROR.search(printed): raise CommandFailed(f"the OS stopped the program: {os_error[0]}")
    main_failed = MAIN_FAILED.search(printed)
    return main_failed[1] if main_failed else "0"


def interpret_program(program, level, out, arguments, limits=(), quiet=True):
    """Compiles the program at the level into the output directory and interprets the IL. The limits go to cc. If quiet,
    captures stderr. Returns the failure, or None if main returns the expected result."""
    il = out / f"{program.name}.O{level}.pept"
    flags = [f"-O{level}", *limits, *arguments.cc_args]
    try:
        run_pepp(arguments.pepp_term, ["cc", *flags, "--emit-tac", il, program.source], quiet)
        # cc writes neither output if one fails, so the assembly takes a second run.
        if arguments.keep: write_assembly(program, level, il.with_suffix(".pep"), flags, arguments)
        returned = main_result(il, arguments)
    except CommandFailed as error:
        return str(error)
    if returned != str(program.result): return f"returned {returned or 'nothing'}, expected {program.result}"
    return None


def simulate_program(program, level, out, arguments, limits=(), quiet=True):
    """Links the program and runs it on the simulator, with the parameters and result of interpret_program."""
    elf = out / f"{program.name}.O{level}.elf"
    try:
        flags = [f"-O{level}", *limits, *arguments.cc_args]
        run_pepp(arguments.pepp_term, ["cc", *flags, "-o", elf, program.source], quiet)
        returned = emulated_result(elf, arguments, quiet)
    except CommandFailed as error:
        return str(error)
    return None if returned == str(program.result) else f"emu returned {returned}, expected {program.result}"


def check_program(program, level, out, arguments, limit=None):
    """Interprets the program and, if --emu is given, simulates it. If limit is set, runs only that many optional passes
    and captures stderr. Returns the first failure, or None."""
    limits = [] if limit is None else [f"--opt-bisect=0-{limit}"]
    options = {"limits": limits, "quiet": limit is not None}
    failure = interpret_program(program, level, out, arguments, **options)
    if failure or not arguments.emu: return failure
    return simulate_program(program, level, out, arguments, **options)


def check_each_pass(program, level, out, arguments):
    """Checks the program with no optional passes, then with one more each time. Returns the first failure, prefixed by
    the last pass run, or None."""
    try:
        passes = optional_passes(program, [f"-O{level}", *arguments.cc_args], arguments)
    except CommandFailed as error:
        return str(error)
    if level and not passes: return "cc listed no passes"
    for count in range(len(passes) + 1):
        if failure := check_program(program, level, out, arguments, count):
            last = f"after {passes[count - 1]}" if count else "with no optional pass"
            return f"{last}: {failure}"
    return None


def check_levels(program, out, arguments):
    """Prints a verdict per level, and returns the number of failures."""
    check = check_each_pass if arguments.each_pass else check_program
    failures = 0
    for level in arguments.levels or CHECKED_LEVELS:
        failure = check(program, level, out, arguments)
        if failure and not arguments.each_pass:
            failure += f"\nTo find the pass, run: python3 test/corpus check {program.name} -O {level} --each-pass"
        print(f"{'FAIL' if failure else 'PASS'}: {program.name} -O{level}", *[failure] if failure else [], sep="\n")
        failures += failure is not None
    return failures


def check_programs(programs, out, arguments):
    """Checks each program that can run, and returns 1 if any fails."""
    failures = 0
    for program in programs:
        if program.skip and program.name not in arguments.programs: print(f"SKIP: {program.name}: {program.skip}")
        elif program.result is None: print(f"SKIP: {program.name}: check cannot run io fixtures yet")
        else: failures += check_levels(program, out, arguments)
    return 1 if failures else 0


def run_check(arguments):
    programs = find_programs(arguments.programs)
    with tempfile.TemporaryDirectory() as scratch:
        out = KEEP.resolve() if arguments.keep else pathlib.Path(scratch)
        arguments.extra_modules = build_libc(out, arguments)
        return check_programs(programs, out, arguments)


def add_level_options(parser):
    parser.add_argument("-O", dest="levels", type=int, choices=LEVELS, action="append",
                        help="repeatable optimization level (default: 0 and 1)")
    parser.add_argument("--each-pass", action="store_true",
                        help="report the first optional pass that makes a program fail")


def add_parser(commands, common):
    parser = commands.add_parser("check", parents=[common], help="compile and run programs, and compare each result",
                                 description=__doc__, epilog=common.epilog,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    add_level_options(parser)
    parser.add_argument("--keep", action="store_true", help="write the IL and assembly to ./corpus/")
    parser.set_defaults(run=run_check)
