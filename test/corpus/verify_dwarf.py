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

"""Check the debug information written by `cc -g` with the DWARF readers of LLVM and GNU binutils.

  python3 test/corpus verify-dwarf                   check every program at -O0 and -O1
  python3 test/corpus verify-dwarf matrix -O 0       check one program at one level

verify-dwarf links each program, since neither reader knows the relocations of a Pep/10 object. A program fails if a
function's st_size differs from its DW_AT_high_pc, or if `llvm-dwarfdump --verify` or GNU `readelf --debug-dump=info`
exits with an error or finds no debug information. A warning from GNU readelf also fails the program, while one from
llvm-dwarfdump does not. The program itself does not run.

The exit code is 0 if every program passes, 1 if any fails and 2 if a reader is missing.
"""

import argparse
import concurrent.futures
import os
import pathlib
import re
import shutil
import subprocess
import sys
import tempfile

from manifest import find_programs
from term import LEVELS, CommandFailed, add_pepp_term, run_pepp

# -O2 differs from -O1 only in the register allocator's limit.
CHECKED_LEVELS = [0, 1]


def find_tool(names, vendor):
    """Returns the first executable on PATH printing the vendor for --version, or None. Tries each name in turn."""
    for directory in os.get_exec_path():
        for name in names:
            if not (tool := shutil.which(name, path=directory)): continue
            if vendor in subprocess.run([tool, "--version"], capture_output=True, text=True).stdout: return tool
    return None


def find_readers():
    """Returns the paths of llvm-dwarfdump and GNU readelf. Exits with 2 if one is missing."""
    # In `scripts/fuzz shell`, Pepp's readelf precedes GNU's on PATH, so check the vendor.
    readers = {"llvm-dwarfdump": find_tool(["llvm-dwarfdump", "llvm-dwarfdump-20"], "LLVM"),
               "GNU readelf": find_tool(["readelf", "riscv64-elf-readelf"], "GNU readelf")}
    if missing := [name for name, path in readers.items() if not path]:
        print(f"corpus: not on PATH: {', '.join(missing)}", file=sys.stderr)
        sys.exit(2)
    return readers["llvm-dwarfdump"], readers["GNU readelf"]


def run_reader(command, allow_warnings):
    """Returns the reader's output, then its message if it rejects the file or None."""
    ran = subprocess.run(command, capture_output=True, text=True, errors="replace")
    reader = pathlib.Path(command[0]).name
    if ran.returncode: return ran.stdout, f"{reader} exited with {ran.returncode}\n{(ran.stdout + ran.stderr).rstrip()}"
    elif ran.stderr and not allow_warnings: return ran.stdout, f"{reader} printed a warning\n{ran.stderr.rstrip()}"
    else: return ran.stdout, None


def compare_function_sizes(dump):
    """Returns why the sizes of the functions printed by GNU readelf fail the comparison, or None."""
    sizes = {name: int(size, 0) for size, name in re.findall(r"^ *\d+: \w+ +(\w+) FUNC .* (\S+)$", dump, re.MULTILINE)}
    # A DW_AT_high_pc of class constant is the offset from DW_AT_low_pc (DWARF 5 Section 2.17.2).
    high_pcs = re.findall(r"\(DW_TAG_subprogram\)\n.*DW_AT_name .* (\S+)\n"
                          r"(?:(?!.*Abbrev Number).*\n)*?.*DW_AT_high_pc .* (\S+)\n", dump)
    differing = [name for name, high_pc in high_pcs if sizes.get(name) != int(high_pc, 0)]
    # GNU readelf exits with 0 for a file without debug information.
    if not high_pcs: return "no function has a DW_AT_high_pc"
    elif differing: return f"st_size differs from DW_AT_high_pc: {', '.join(differing)}"
    else: return None


def verify_program(program, level, out, readers, arguments):
    """Links the program at the level into the output directory. Returns the failures, or an empty list."""
    elf = out / f"{program.name}.O{level}.elf"
    try:
        run_pepp(arguments.pepp_term, ["cc", "-g", f"-O{level}", *arguments.cc_args, "-o", elf, program.source],
                 quiet=True)
    except CommandFailed as error:
        return [str(error)]
    dwarfdump, readelf = readers
    _, dwarfdump_message = run_reader([dwarfdump, "--verify", elf], allow_warnings=True)
    dump, readelf_message = run_reader([readelf, "--wide", "--syms", "--debug-dump=info", elf], allow_warnings=False)
    messages = [dwarfdump_message, readelf_message or compare_function_sizes(dump)]
    return [message for message in messages if message]


def run_verify_dwarf(arguments):
    readers = find_readers()
    programs = find_programs(arguments.programs)
    failures = 0
    with tempfile.TemporaryDirectory() as scratch, concurrent.futures.ThreadPoolExecutor() as pool:
        verifying = []
        for program in programs:
            if program.skip and program.name not in arguments.programs:
                print(f"SKIP: {program.name}: {program.skip}")
                continue
            for level in arguments.levels or CHECKED_LEVELS:
                verifying.append((f"{program.name} -O{level}", pool.submit(
                    verify_program, program, level, pathlib.Path(scratch), readers, arguments)))
        for name, verified in verifying:
            messages = verified.result()
            print(f"{'FAIL' if messages else 'PASS'}: {name}", *messages, sep="\n")
            failures += bool(messages)
    return 1 if failures else 0


def add_parser(commands):
    parser = commands.add_parser("verify-dwarf", help="check the output of cc -g with other DWARF readers",
                                 description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("programs", nargs="*", metavar="PROGRAM", help="programs to compile (default: all)")
    parser.add_argument("-O", dest="levels", type=int, choices=LEVELS, action="append",
                        help="repeatable optimization level (default: 0 and 1)")
    add_pepp_term(parser)
    parser.set_defaults(run=run_verify_dwarf)
