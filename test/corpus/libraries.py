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

"""Build the OS and the libraries linked by check and torture.

  python3 test/corpus build-libraries DIR            write them to a directory
  python3 test/corpus check matrix --libraries DIR   check a program with them

Each run of check or torture without --libraries builds its own copy.
"""

import argparse
import pathlib

from term import add_pepp_term, build_libc, build_runtime, libc_modules

TARGETS = ["rv32", "pep10"]


def add_libraries(parser):
    parser.add_argument("--libraries", type=pathlib.Path, metavar="DIR",
                        help="use the OS and libraries written by build-libraries (default: build them)")


def set_libraries(out, target, arguments):
    """Sets the paths of the C library's IL for the target and of the Pep/10 runtime. Without --libraries, builds the
    C library under the output directory and, for --emu, the runtime."""
    out.mkdir(parents=True, exist_ok=True)
    if arguments.libraries:
        out = arguments.libraries / target
    else:
        build_libc(out, arguments, "-march", target)
        if arguments.emu: build_runtime(out, arguments)
    arguments.extra_modules = libc_modules(out)
    arguments.runtime = out / "runtime"


def run_build_libraries(arguments):
    for target in TARGETS: build_libc(arguments.directory / target, arguments, "-march", target)
    build_runtime(arguments.directory / "pep10", arguments)
    return 0


def add_parser(commands):
    parser = commands.add_parser("build-libraries", help="build the OS and libraries used by check and torture",
                                 description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("directory", type=pathlib.Path, metavar="DIR", help="the directory to write")
    add_pepp_term(parser)
    parser.set_defaults(run=run_build_libraries)
