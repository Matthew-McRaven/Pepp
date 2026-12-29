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

verify-dwarf links each program, since neither reader knows the relocations of a Pep/10 object. The program
itself does not run. A program fails if any of these is true:
  - `llvm-dwarfdump --verify` or GNU `readelf --debug-dump=info` exits with an error or finds no debug information
  - GNU readelf prints a warning (one from llvm-dwarfdump does not count)
  - a function's st_size differs from its DW_AT_high_pc
  - the DW_OP_fbreg of a parameter or local matches no .EQUATE for a slot of that name in the text of `cc -S`
  - a named parameter has no DW_OP_fbreg at -O0

The checks of DW_OP_fbreg skip the runtime, and the others cover it too.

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


def read_slots(assembly):
    """Returns each function's stack slots as a set of pairs of a name and a DW_OP_fbreg offset."""
    slots = {}
    for function, body in re.findall(r"^(\w+):\n(.*?)^ +\.SIZE ", assembly, re.MULTILINE | re.DOTALL):
        # The peephole pass may merge a call's SUBSP into the prologue's or its ADDSP into the epilogue's, so take the
        # smaller of the two.
        adjustments = re.findall(r"\A +SUBSP +(\d+),i$|^ +ADDSP +(\d+),i\n +RET$", body, re.MULTILINE)
        frame_size = min((int(subsp or addsp) for subsp, addsp in adjustments), default=0)
        # If a label differs from its slot's name, the .EQUATE line's comment holds the name.
        equates = re.findall(r"^(\S+): *\.EQUATE (\d+) *;?(\S*)$", body, re.MULTILINE)
        # DW_OP_fbreg adds its offset to the frame base (DWARF 5 Section 2.5.1.2 item 1), which lies above the frame and
        # the 2-byte return address.
        slots[function] = {(re.sub(r"(\.addr)?(\.\d+)?$", "", comment or label), int(offset) - frame_size - 2)
                           for label, offset, comment in equates}
    return slots


def compare_locations(dump, assembly, level):
    """Returns a message listing each parameter and local with a wrong or missing DW_OP_fbreg, or None."""
    slots = read_slots(assembly)
    function, mislocated = None, []
    for entry in dump.split("Abbrev Number: "):
        name = re.search(r"DW_AT_name .* (\S+)$", entry, re.MULTILINE)
        offset = re.search(r"\(DW_OP_fbreg: (-?\d+)\)", entry)
        if "(DW_TAG_subprogram)" in entry: function = name[1]
        # The assembly holds no function of the runtime.
        elif f"\n{function}:\n" not in assembly: continue
        elif offset:
            if (name[1], int(offset[1])) not in slots[function]: mislocated.append(name[1])
        # At -O0, every named parameter has a slot.
        elif level == 0 and name and "(DW_TAG_formal_parameter)" in entry: mislocated.append(name[1])
    return f"wrong or missing DW_OP_fbreg: {', '.join(mislocated)}" if mislocated else None


def verify_program(program, level, out, readers, arguments):
    """Links the program at the level into the output directory. Returns the failures, or an empty list."""
    elf = out / f"{program.name}.O{level}.elf"
    try:
        inputs = [f"-O{level}", *arguments.cc_args, program.source]
        run_pepp(arguments.pepp_term, ["cc", "-g", *inputs, "-o", elf], quiet=True)
        assembly = run_pepp(arguments.pepp_term, ["cc", "-S", *inputs, "-o", "-"], quiet=True).stdout
    except CommandFailed as error:
        return [str(error)]
    dwarfdump, readelf = readers
    _, dwarfdump_message = run_reader([dwarfdump, "--verify", elf], allow_warnings=True)
    dump, readelf_message = run_reader([readelf, "--wide", "--syms", "--debug-dump=info", elf], allow_warnings=False)
    messages = [dwarfdump_message, readelf_message]
    if not readelf_message: messages += [compare_function_sizes(dump), compare_locations(dump, assembly, level)]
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
