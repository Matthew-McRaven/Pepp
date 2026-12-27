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

"""Selects the counts of each pass, computes their deltas and harmonic means, and prints aligned tables."""


def print_rows(title, rows):
    """Prints a table with its first column aligned left and the others aligned right."""
    widths = [max(map(len, column)) for column in zip(*rows)]
    print(title)
    for name, *cells in rows:
        print(f"  {name.ljust(widths[0])}  {'  '.join(map(str.rjust, cells, widths[1:]))}".rstrip())


def harmonic_mean(counts):
    """Returns the harmonic mean of the ratios before / after, or None if every ratio is undefined or infinite. Takes
    pairs of counts, and leaves out those that start at zero."""
    inverse_ratios = [after / before for before, after in counts if before]
    return len(inverse_ratios) / sum(inverse_ratios) if any(inverse_ratios) else None


def format_delta(before, after):
    """Returns the percentage delta between two counts, or an empty cell if the first is zero."""
    return f"{after / before - 1:+.1%}" if before else ""


def counts_by_run(counter, length, tables):
    """Returns the counts by program of the first runs. Omits a program lacking the counter there or in run 0."""
    return [{program: runs[index]["counters"][counter] for program, runs in tables.items()
             if counter in runs[index]["counters"] and counter in runs[0]["counters"]}
            for index in range(length)]


def each_pass_pairs(counts):
    """Yields each program's (before, after) counts for each run after the first, or None for a run lacking a program.
    "Before" is the last run with every program."""
    previous = counts[0]
    for after in counts[1:]:
        if len(after) < len(counts[0]): yield None
        else:
            yield {program: (previous[program], after[program]) for program in after}
            previous = after


def left_out_pairs(counter, index, tables):
    """Returns each program's counts without and with the pass left out of a run, or None if that build failed for any
    program. The last run must be the full build."""
    pairs = {program: (runs[index]["counters"].get(counter), runs[-1]["counters"][counter])
             for program, runs in tables.items() if counter in runs[-1]["counters"]}
    return None if any(without is None for without, _ in pairs.values()) else pairs
