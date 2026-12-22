#!/usr/bin/env python3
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

"""Print the counters that differ between two files written by `corpus.py count --save`.

  compare_counts.py before.json after.json

Prints each program's changed counters, then the change in the last pass's total over the programs in both files. The
files may come from different levels or cc flags. Needs no pepp-term.
"""

import argparse
import collections
import json
import pathlib
import sys


def print_changes(title, old, new):
    """Prints each counter whose value differs between two passes' counters."""
    for name in dict.fromkeys([*old, *new]):
        before, after = old.get(name, 0), new.get(name, 0)
        if before != after: print(f"{title}: {name}: {before} -> {after} ({after - before:+})")


def last_pass_total(tables, programs):
    total = collections.Counter()
    for name in programs: total.update(tables[name][-1]["counters"])
    return total


def compare_tables(before, after):
    """Prints each changed counter of the programs in both files, then the change in their last-pass total. If a
    program's passes differ, compares only its last pass."""
    for name in sorted(before.keys() ^ after.keys()):
        origin = "first" if name in before else "second"
        print(f"{name}: only in the {origin} file")
    shared = [name for name in after if name in before]
    for name in shared:
        old, new = before[name], after[name]
        if [run["pass"] for run in old] == [run["pass"] for run in new]:
            for index, (old_run, new_run) in enumerate(zip(old, new)):
                print_changes(f"{name}: run {index} ({old_run['pass']})", old_run["counters"], new_run["counters"])
        else: print_changes(f"{name}: last pass", old[-1]["counters"], new[-1]["counters"])
    print_changes(f"total of {len(shared)} programs", last_pass_total(before, shared), last_pass_total(after, shared))


def main(argv):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("before", type=pathlib.Path, help="the counters saved before the change")
    parser.add_argument("after", type=pathlib.Path, help="the counters saved after the change")
    arguments = parser.parse_args(argv)
    compare_tables(json.loads(arguments.before.read_text()), json.loads(arguments.after.read_text()))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
