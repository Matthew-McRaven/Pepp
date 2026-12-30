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

"""Print the counters that differ between two files written by `count --save`.

  python3 test/corpus compare before.json after.json

Compares the last pass of each program in both files, and prints a table for each counter that differs, or one line for
a counter found in only one file. A ratio is before / after, so it exceeds 1 if the counter fell. The harmonic mean of
the ratios weighs every program equally, while a long program dominates the total. Each table ends with a mean over the
programs outside the directory `corpus/benchmarks` of Pepp-Test, then one over the benchmarks. The files may come from
different levels or cc flags. Needs a checkout of Pepp-Test, but no pepp-term.

Like diff, exits with 0 if it finds no difference, with 1 if it finds one, and with 2 if it cannot read a file.
"""

import argparse
import json
import pathlib
import sys

from manifest import benchmark_names, read_programs
from tables import format_delta, harmonic_mean, print_rows


def make_row(name, before, after):
    """Returns the table row of two counts. Leaves out the delta from zero, and the ratio to zero."""
    return [name, str(before), str(after), format_delta(before, after),
            f"{before / after:.3f}x" if before and after else ""]


def mean_rows(counts, label_suffix=""):
    """Returns a list holding the row for the harmonic mean of the ratios before / after, over the programs that do not
    start at zero. The list is empty if every ratio is undefined or infinite. The caller may extend the row's label to
    say which programs the mean covers."""
    mean = harmonic_mean(counts)
    if mean is None: return []
    averaged = sum(before != 0 for before, _ in counts)
    return [[f"harmonic mean of {averaged}{label_suffix}", "", "", f"{1 / mean - 1:+.1%}", f"{mean:.3f}x"]]


def print_table(counter, counts, benchmarks):
    """Prints a row for each program whose count changed, then the number of unchanged programs, the total and the
    harmonic means. Takes the pair of counts before and after for each program, and the names of the benchmarks, which
    get a separate mean."""
    changed = {name: pair for name, pair in counts.items() if pair[0] != pair[1]}
    rows = [["", "before", "after", "delta", "ratio"],
            *(make_row(name, *pair) for name, pair in changed.items()),
            *([[f"{len(counts) - len(changed)} unchanged", "", "", "", ""]] if len(changed) < len(counts) else []),
            make_row("total", *map(sum, zip(*counts.values()))),
            *mean_rows([pair for name, pair in counts.items() if name not in benchmarks]),
            *mean_rows([pair for name, pair in counts.items() if name in benchmarks], " (benchmarks)")]
    print_rows(counter, rows)
    print()


def print_unmatched(before, after):
    """Prints a line for each program or counter found in only one file, and returns whether there are any."""
    for name in sorted(before ^ after):
        origin = "first" if name in before else "second"
        print(f"{name}: only in the {origin} file")
    return before != after


def compare_counters(before, after, benchmarks):
    """Prints each counter that differs and each program or counter in only one file. Returns whether there are any."""
    differs = print_unmatched(before.keys(), after.keys())
    pairs = {name: (before[name][-1]["counters"], after[name][-1]["counters"]) for name in after if name in before}
    before_counters = {counter for old, _ in pairs.values() for counter in old}
    after_counters = {counter for _, new in pairs.values() for counter in new}
    differs |= print_unmatched(before_counters, after_counters)
    for counter in dict.fromkeys(counter for old, _ in pairs.values() for counter in old if counter in after_counters):
        counts = {name: (old.get(counter, 0), new.get(counter, 0)) for name, (old, new) in pairs.items()}
        if any(old != new for old, new in counts.values()):
            print_table(counter, counts, benchmarks)
            differs = True
    return differs


def run_compare(arguments):
    try:
        before, after = (json.loads(path.read_text()) for path in (arguments.before, arguments.after))
    except (OSError, ValueError) as error:
        print(f"corpus: {error}", file=sys.stderr)
        return 2
    return int(compare_counters(before, after, benchmark_names(read_programs())))


def add_parser(commands):
    parser = commands.add_parser("compare", help="print the counters that differ between two saved files",
                                 description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("before", type=pathlib.Path, help="the counters saved before the change")
    parser.add_argument("after", type=pathlib.Path, help="the counters saved after the change")
    parser.set_defaults(run=run_compare)
