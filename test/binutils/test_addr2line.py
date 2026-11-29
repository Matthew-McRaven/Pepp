# Copyright (c) 2026 J. Stanley Warford, Matthew McRaven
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

"""Assembles and links a Pep/10 program with `pepp-term`, checking that addr2line produces a sane output.

The test reads PEPP_TERM (the pepp-term executable) from the environment.
"""

import os
import pathlib
import subprocess
import tempfile
import unittest


SOURCE = """;Addresses for addr2line
         LDWA    5,i ; Offset 0, address 0x100, line 2
         ADDA    1,i ; Offset 3, address 0x103, line 3
         RET         ; Offset 6, address 0x106, line 4
"""
# Place the program away from 0, so that linked addresses differ from section offsets.
SCRIPT = "SECTIONS { . = 0x100; }\n"


def run(cwd, *arguments):
    out = subprocess.run([os.environ["PEPP_TERM"], *arguments], cwd=cwd, capture_output=True, text=True, timeout=60)
    if out.returncode != 0:
        raise AssertionError(" ".join(arguments) + "\n" + out.stdout + out.stderr)
    return out.stdout


class Addr2Line(unittest.TestCase):
    def setUp(self):
        scratch = tempfile.TemporaryDirectory()
        self.addCleanup(scratch.cleanup)
        self.dir = pathlib.Path(scratch.name)
        (self.dir / "prog.pep").write_text(SOURCE)
        (self.dir / "prog.ld").write_text(SCRIPT)
        run(self.dir, "as", "-march", "pep10", "-a=prog.lst", "-o", "prog.o", "prog.pep")
        run(self.dir, "ld", "-T", "prog.ld", "-o", "prog", "prog.o")

    def addr2line(self, *arguments):
        return run(self.dir, "addr2line", *arguments).splitlines()

    def test_object_reports_section_offsets(self):
        # A row covers addresses up to the next row, so 0x1 inside LDWA reports LDWA's line. 0x7 is past RET.
        self.assertEqual(self.addr2line("-e", "prog.o", "0x0", "0x1", "0x3", "0x6", "0x7"),
                         ["0000 => 2", "0001 => 2", "0003 => 3", "0006 => 4", "0007 => ??"])

    def test_executable_reports_linked_addresses(self):
        self.assertEqual(self.addr2line("-e", "prog", "0x100", "0x106", "0x0"),
                         ["0100 => 2", "0106 => 4", "0000 => ??"])

    def test_listing_numbers(self):
        listing = (self.dir / "prog.lst").read_text().splitlines()
        adda = next(index for index, line in enumerate(listing, 1) if "ADDA" in line)
        self.assertEqual(self.addr2line("-l", "-e", "prog", "0x103"), [f"0103 => {adda}"])

    def test_unreadable_file_fails(self):
        out = subprocess.run([os.environ["PEPP_TERM"], "addr2line", "-e", "prog.pep", "0x0"], cwd=self.dir,
                             capture_output=True, text=True, timeout=60)
        self.assertNotEqual(out.returncode, 0)


if __name__ == "__main__":
    unittest.main(verbosity=2)
