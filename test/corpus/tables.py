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

"""Prints aligned tables, and computes the harmonic mean of count ratios."""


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
