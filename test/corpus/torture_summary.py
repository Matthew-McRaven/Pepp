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

"""Count the verdicts of the torture tests run by CTest.

  python3 test/corpus torture-summary build/Testing/Temporary/LastTest.log

Counts the runs of each target by verdict, then lists those with FAIL, UNSUPPORTED or XPASS. CTest overwrites the log,
so after `ctest -R` it covers only the selected tests. Needs no pepp-term.
"""

import argparse
import collections
import pathlib
import re
import sys

from torture import UNEXPECTED, print_verdicts

# A line printed by torture's print_result.
RESULT = re.compile(r"^([A-Z]+): \S+ -march (\S+) -O\d.*$", re.M)


def run_torture_summary(arguments):
    # A failed test can print bytes that are not UTF-8.
    results = list(RESULT.finditer(arguments.file.read_text(errors="replace")))
    if not results: sys.exit(f"corpus: {arguments.file}: has no torture tests")
    for target in sorted({result[2] for result in results}):
        print_verdicts(target, collections.Counter(result[1] for result in results if result[2] == target))
    failures = [result[0] for result in results if result[1] in UNEXPECTED]
    print(*failures, sep="\n", end="\n" if failures else "")
    return 1 if failures else 0


def add_parser(commands):
    parser = commands.add_parser("torture-summary", help="count the verdicts of the torture tests run by CTest",
                                 description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("file", type=pathlib.Path, metavar="FILE", help="the LastTest.log written by CTest")
    parser.set_defaults(run=run_torture_summary)
