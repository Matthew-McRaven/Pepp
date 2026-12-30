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
"""Run a static RISC-V Linux executable under QEMU, on a CPU with only the extensions given.

  test/run_qemu.py -march=rv32i hello ARG...

Needs qemu-riscv32 on the PATH (e.g., from Ubuntu's qemu-user package). Exits with the program's status, or with 1 after
printing the signal that killed it (e.g., SIGILL for an instruction outside the extensions).
"""

import argparse
import signal
import subprocess
import sys

# Unprivileged extensions on by default in QEMU's rv32 CPU, without those consisting of hints (e.g., zihintpause).
QEMU_DEFAULTS = "m a f d c zicsr zifencei zicntr zihpm zawrs zfa zba zbb zbc zbs zicbom zicboz".split()
# The defaults left on for each value of -march.
EXTENSIONS = {"rv32i": set()}


def cpu(march):
    """Returns the argument of QEMU's -cpu."""
    return ",".join(["rv32"] + [f"{name}=false" for name in QEMU_DEFAULTS if name not in EXTENSIONS[march]])


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("-march", required=True, choices=EXTENSIONS)
    parser.add_argument("program")
    parser.add_argument("arguments", nargs=argparse.REMAINDER, metavar="ARG")
    options = parser.parse_args()
    command = ["qemu-riscv32", "-cpu", cpu(options.march), options.program, *options.arguments]
    status = subprocess.run(command).returncode
    if status >= 0: return status
    print(f"{options.program}: killed by {signal.Signals(-status).name}", file=sys.stderr)
    return 1


if __name__ == "__main__":
    sys.exit(main())
