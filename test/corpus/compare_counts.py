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

Compares the last pass of each program in both files, and prints a table for each counter that differs. A ratio is
before / after, so it exceeds 1 if the counter fell. The harmonic mean of the ratios weighs every program equally, while
a long program dominates the total. The files may come from different levels or cc flags. Needs no pepp-term.
"""

import argparse
import json
import pathlib
import sys


def make_row(name, before, after):
    """Returns the table row of two counts. Leaves out the change from zero, and the ratio to zero."""
    return [name, str(before), str(after), f"{after / before - 1:+.1%}" if before else "",
            f"{before / after:.3f}x" if before and after else ""]


def mean_rows(counts):
    """Returns a list holding the row for the harmonic mean of the ratios before / after, over the programs that do not
    start at zero. The list is empty if every ratio is undefined or infinite."""
    inverse_ratios = [after / before for before, after in counts if before]
    if not any(inverse_ratios): return []
    mean = sum(inverse_ratios) / len(inverse_ratios)
    return [[f"harmonic mean of {len(inverse_ratios)}", "", "", f"{mean - 1:+.1%}", f"{1 / mean:.3f}x"]]


def print_table(counter, counts):
    """Prints a row for each program whose count changed, then the number of unchanged programs, the total and the
    harmonic mean. Takes the pair of counts before and after for each program."""
    changed = {name: pair for name, pair in counts.items() if pair[0] != pair[1]}
    rows = [["", "before", "after", "change", "ratio"],
            *(make_row(name, *pair) for name, pair in changed.items()),
            *([[f"{len(counts) - len(changed)} unchanged", "", "", "", ""]] if len(changed) < len(counts) else []),
            make_row("total", *map(sum, zip(*counts.values()))),
            *mean_rows(counts.values())]
    widths = [max(map(len, column)) for column in zip(*rows)]
    print(counter)
    for name, *cells in rows:
        print(f"  {name.ljust(widths[0])}  {'  '.join(map(str.rjust, cells, widths[1:]))}".rstrip())
    print()


def compare_counters(before, after):
    """Prints a table for each counter that differs in the last pass of a program in both files."""
    for name in sorted(before.keys() ^ after.keys()):
        origin = "first" if name in before else "second"
        print(f"{name}: only in the {origin} file")
    pairs = {name: (before[name][-1]["counters"], after[name][-1]["counters"]) for name in after if name in before}
    for counter in dict.fromkeys(counter for pair in pairs.values() for counters in pair for counter in counters):
        counts = {name: (old.get(counter, 0), new.get(counter, 0)) for name, (old, new) in pairs.items()}
        if any(old != new for old, new in counts.values()): print_table(counter, counts)


def main(argv):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("before", type=pathlib.Path, help="the counters saved before the change")
    parser.add_argument("after", type=pathlib.Path, help="the counters saved after the change")
    arguments = parser.parse_args(argv)
    compare_counters(json.loads(arguments.before.read_text()), json.loads(arguments.after.read_text()))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
