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

"""Runs pepp-term."""

import os
import pathlib
import re
import subprocess
import sys

HERE = pathlib.Path(__file__).resolve().parent
CRT = HERE.parents[1] / "core" / "crt"
# Defines _exit and charOut for tacemu, since their only other definitions are in Pep/10 assembly.
EXIT_MODULE = HERE / "_exit.pept"
LEVELS = [0, 1, 2]


class CommandFailed(Exception):
    """A pepp-term command that exited with an error or timed out."""


def add_pepp_term(parser):
    parser.add_argument("--pepp-term", default=os.environ.get("PEPP_TERM", "pepp-term"),
                        help="pepp-term executable")


def run_pepp(pepp_term, arguments, quiet=False):
    """Returns the completed pepp-term run, or raises CommandFailed. If quiet, the failure's message includes stderr."""
    sys.stdout.flush()
    try:
        # A mutant can print bytes that are not UTF-8.
        ran = subprocess.run([pepp_term, *map(str, arguments)], stdout=subprocess.PIPE,
                             stderr=subprocess.PIPE if quiet else None, text=True, errors="replace", timeout=60)
    except subprocess.TimeoutExpired:
        raise CommandFailed(f"{arguments[0]} timed out")
    if ran.returncode != 0:
        detail = f"\n{ran.stderr.rstrip()}" if ran.stderr else ""
        raise CommandFailed(f"{arguments[0]} exited with {ran.returncode}{detail}")
    return ran


def build_libc(out, arguments, *flags):
    """Returns _exit.pept and the C library compiled to IL under a directory's libc/. Exits if cc fails."""
    libc = out / "libc"
    libc.mkdir(parents=True, exist_ok=True)
    modules = [EXIT_MODULE]
    for source in sorted((CRT / "libc").glob("*.c")):
        modules.append(libc / f"{source.stem}.pept")
        # cc builds its library archive at -O2 without the user's flags.
        try:
            run_pepp(arguments.pepp_term, ["cc", "-O2", *flags, "--emit-tac", modules[-1], source], quiet=True)
        except CommandFailed as error:
            sys.exit(f"corpus: {error}")
    return modules


def run_il(il, arguments, *options, quiet):
    """Returns the completed tacemu run of the IL linked with the C library."""
    return run_pepp(arguments.pepp_term,
                    ["tacemu", *options, il, *(f"--extra-module={module}" for module in arguments.extra_modules)],
                    quiet)


def run_executable(elf, arguments, *options, max_steps=30_000_000, quiet):
    """Returns the completed emu run of the executable under the OS. The options go to emu."""
    return run_pepp(arguments.pepp_term, ["emu", "--system", "pep10", "--max-steps", max_steps, *options, elf,
                                          "--mmo", "charOut=-"], quiet)


def pipeline_passes(program, flags, arguments):
    """Returns cc's optimization and code generation passes as a comma-separated list for tac --passes."""
    return run_pepp(arguments.pepp_term, ["cc", *flags, "--print-pipeline-passes", "-S", program.source],
                    quiet=True).stdout.strip()


def optional_passes(program, flags, arguments):
    """Returns cc's optional passes with the flags, in order. cc lists them on stderr."""
    listed = run_pepp(arguments.pepp_term, ["cc", *flags, "--opt-bisect=0", "--print-pipeline-passes",
                                            program.source], quiet=True)
    return re.findall(r"^BISECT: NOT running pass \(\d+\) (\S+)$", listed.stderr, re.M)
