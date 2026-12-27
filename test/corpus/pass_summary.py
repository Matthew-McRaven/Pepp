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

"""Print how each pass changes the counters saved by `count --save`.

  python3 test/corpus pass-summary counts.json

Write the file with `count --save` and either --each-pass or --without-each-pass. Prints a table for each of steps,
text_bytes, emu_steps and stack_usage in the file. A row shows the programs' total before and after a pass, the delta in
percent, how many programs improved, how many regressed and the three worst regressions. A program regresses if its
count rises. With --each-pass, "before" counts the build up to the previous pass and "after" the build up to this one.
With --without-each-pass, "before" counts the build without the pass and "after" the full build. A pass has an empty row
if any program fails the build measuring it. With --each-pass, the next row then compares against the last pass built by
every program. Needs no pepp-term.
"""

import argparse
import json
import pathlib
import sys

from tables import counts_by_run, each_pass_pairs, format_delta, left_out_pairs, print_rows

COUNTERS = ["steps", "text_bytes", "emu_steps", "stack_usage"]


def pass_pairs(counter, tables):
    """Returns each pass's name and (before, after) counts, or an empty list if the file has no counts per pass."""
    names = [run["pass"] for run in next(iter(tables.values()))]
    if names[-1] == "none":
        return [(name, left_out_pairs(counter, index, tables)) for index, name in enumerate(names[:-1])]
    counts = counts_by_run(counter, len(names), tables)
    # Only count --each-pass counts the input.
    if not counts[0]: return []
    return list(zip(names[1:], each_pass_pairs(counts)))


def make_row(name, pairs):
    """Returns the table row of a pass, blank after the name if a program failed with it."""
    if pairs is None: return [name, "", "", "", "", "", ""]
    before, after = sum(old for old, _ in pairs.values()), sum(new for _, new in pairs.values())
    regressions = sorted((program for program, (old, new) in pairs.items() if old and new > old),
                         key=lambda program: pairs[program][1] / pairs[program][0], reverse=True)
    return [name, str(before), str(after), format_delta(before, after),
            str(sum(new < old for old, new in pairs.values())), str(sum(new > old for old, new in pairs.values())),
            ", ".join(f"{program} {format_delta(*pairs[program])}" for program in regressions[:3])]


def print_table(counter, passes):
    rows = [["", "before", "after", "delta", "improved", "regressed", "worst regressions"],
            *(make_row(name, pairs) for name, pairs in passes)]
    # Pad to one width, since print_rows aligns every column but the first to the right.
    width = max(len(row[-1]) for row in rows)
    print_rows(counter, [[*row[:-1], row[-1].ljust(width)] for row in rows])
    print()


def run_pass_summary(arguments):
    tables = json.loads(arguments.file.read_text())
    found = {counter for runs in tables.values() for run in runs for counter in run["counters"]}
    summaries = {counter: pass_pairs(counter, tables) for counter in COUNTERS if counter in found}
    if not any(summaries.values()):
        sys.exit(f"corpus: {arguments.file}: has no counts per pass. Use count --each-pass or --without-each-pass.")
    for counter, passes in summaries.items(): print_table(counter, passes)
    return 0


def add_parser(commands):
    parser = commands.add_parser("pass-summary", help="print how each pass changes the counters",
                                 description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("file", type=pathlib.Path, metavar="FILE", help="the counters saved by count")
    parser.set_defaults(run=run_pass_summary)
