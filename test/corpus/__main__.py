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

"""Measure and test the compiler with the corpus programs, compiler-rt and GCC's torture tests.

  python3 test/corpus list                            print each program, and why any is skipped
  python3 test/corpus check matrix -O 0               check one program at one level
  python3 test/corpus verify-dwarf matrix             check the debug information written by cc -g
  python3 test/corpus build-libraries DIR             build the OS and libraries used by check and torture
  python3 test/corpus count -O 1 --emu                print the programs' counters
  python3 test/corpus compare before.json after.json  print the counters that differ between two saved files
  python3 test/corpus pass-summary counts.json        print how each pass changes the counters
  python3 test/corpus mutate muldi3                   mutation-test compiler-rt's Pep/10 assembly
  python3 test/corpus torture DIRECTORY/*.c           compile and run GCC's torture tests
  python3 test/corpus torture-summary LastTest.log    count the verdicts of the torture tests run by CTest

`python3 test/corpus SUBCOMMAND --help` explains one subcommand.
"""

import argparse
import sys

import check
import compare
import count
import libraries
import manifest
import mutate
import pass_summary
import term
import torture
import torture_summary
import verify_dwarf

CHECK_AND_COUNT_HELP = """\
Arguments after -- go to cc. Don't pass -c, -S or -o, since check and count choose cc's outputs. Both link each
program's IL with core/crt/libc, compiled to IL at -O2 without the flags after --. Each run compiles the library
once, unless check gets --libraries. check and count run the pepp-term given by --pepp-term, PEPP_TERM or PATH. In
`scripts/fuzz shell`, PATH holds the fuzz build's. count runs a skipped program only if it is named, and check never
does.
"""


def main(argv):
    split = argv.index("--") if "--" in argv else len(argv)
    parser = argparse.ArgumentParser(prog="python3 test/corpus", description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    commands = parser.add_subparsers(dest="command", required=True)
    common = argparse.ArgumentParser(add_help=False, epilog=CHECK_AND_COUNT_HELP)
    common.add_argument("programs", nargs="*", metavar="PROGRAM", help="programs to compile (default: all)")
    term.add_pepp_term(common)
    common.add_argument("--emu", action="store_true", help="also run each program on the Pep/10 simulator")
    manifest.add_parser(commands)
    check.add_parser(commands, common)
    verify_dwarf.add_parser(commands)
    count.add_parser(commands, common)
    libraries.add_parser(commands)
    compare.add_parser(commands)
    pass_summary.add_parser(commands)
    mutate.add_parser(commands)
    torture.add_parser(commands)
    torture_summary.add_parser(commands)
    arguments = parser.parse_args(argv[:split])
    arguments.cc_args = argv[split + 1:]
    return arguments.run(arguments)


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
