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
RUN_QEMU = HERE.parent / "run_qemu.py"
OS = HERE.parents[1] / "data" / "books" / "cs6e" / "os" / "full"
# A copy of cc's default linker script, pep_user_script() in core/core/link/link_options.cpp.
USER_SCRIPT = """SECTIONS {
  . = 0;
  .text : { *(.text) }
  .rodata : { *(.rodata) }
  .data : { *(.data) }
  .bss : { *(.bss) }
}
"""
# Defines _exit and charOut for tacemu, since their only other definitions are in Pep/10 assembly.
EXIT_MODULE = HERE / "_exit.pept"
LIBC_SOURCES = sorted((CRT / "libc").glob("*.c"))
LEVELS = [0, 1, 2]


class CommandFailed(Exception):
    """A pepp-term command that exited with an error or timed out."""


def add_pepp_term(parser):
    parser.add_argument("--pepp-term", default=os.environ.get("PEPP_TERM", "pepp-term"),
                        help="pepp-term executable")


def run_pepp(pepp_term, arguments, quiet=False):
    """Returns the completed pepp-term run, or raises CommandFailed with its output. If quiet, captures stderr."""
    sys.stdout.flush()
    try:
        # A mutant can print bytes that are not UTF-8.
        ran = subprocess.run([pepp_term, *map(str, arguments)], stdout=subprocess.PIPE,
                             stderr=subprocess.PIPE if quiet else None, text=True, errors="replace", timeout=60)
    except subprocess.TimeoutExpired:
        raise CommandFailed(f"{arguments[0]} timed out")
    if ran.returncode != 0:
        output = [text.rstrip() for text in (ran.stderr, ran.stdout) if text]
        raise CommandFailed("\n".join([f"{arguments[0]} exited with {ran.returncode}", *output]))
    return ran


def libc_modules(out):
    """Returns the paths of _exit.pept and of the C library's IL files under a directory's libc/."""
    return [EXIT_MODULE, *(out / "libc" / f"{source.stem}.pept" for source in LIBC_SOURCES)]


def build_libc(out, arguments, *flags):
    """Compiles the C library to IL under a directory's libc/, and returns libc_modules. Exits if cc fails."""
    (out / "libc").mkdir(parents=True, exist_ok=True)
    modules = libc_modules(out)
    for source, module in zip(LIBC_SOURCES, modules[1:]):
        # cc builds its library archive at -O2 without the user's flags.
        try:
            run_pepp(arguments.pepp_term, ["cc", "-O2", *flags, "--emit-tac", module, source], quiet=True)
        except CommandFailed as error:
            sys.exit(f"corpus: {error}")
    return modules


def build_library(archive, sources, arguments):
    """Compiles Pep/10 sources into an archive, as cc builds its libraries."""
    objects = archive.with_suffix("")
    objects.mkdir(exist_ok=True)
    members = [objects / f"{source.stem}.o" for source in sources]
    for source, member in zip(sources, members):
        run_pepp(arguments.pepp_term, ["cc", "-O2", "-c", "-o", member, source], quiet=True)
    # ar adds to an existing archive, and check --keep and build-libraries leave one behind.
    archive.unlink(missing_ok=True)
    run_pepp(arguments.pepp_term, ["ar", "rcs", archive, *members], quiet=True)


def build_runtime(out, arguments):
    """Builds the OS and each file linked by cc into a Pep/10 program, and returns the directory holding them. Exits if
    a command fails."""
    runtime = out / "runtime"
    runtime.mkdir(parents=True, exist_ok=True)
    (runtime / "user.ld").write_text(USER_SCRIPT)
    # A Pep/10 routine replaces the C file of the same name.
    routines = {source.stem: source for directory in ("", "pep10")
                for source in (CRT / "compiler-rt" / directory).iterdir() if source.suffix in (".c", ".pep")}
    try:
        run_pepp(arguments.pepp_term, ["cc", "-c", "-o", runtime / "os.o", OS / "os.pep"], quiet=True)
        run_pepp(arguments.pepp_term, ["ld", "-T", OS / "os.ld", "-o", runtime / "os.elf", runtime / "os.o"],
                 quiet=True)
        run_pepp(arguments.pepp_term, ["cc", "-c", "-o", runtime / "crt1.o", CRT / "pep10" / "crt1.pep"], quiet=True)
        build_library(runtime / "libc.a", LIBC_SOURCES, arguments)
        build_library(runtime / "libgcc.a", [source for _, source in sorted(routines.items())], arguments)
    except CommandFailed as error:
        sys.exit(f"corpus: {error}")
    return runtime


def link_program(elf, obj, arguments, quiet):
    """Links a Pep/10 object with the files built by build_runtime, in the order used by cc."""
    runtime = arguments.runtime
    run_pepp(arguments.pepp_term, ["ld", "-T", runtime / "user.ld", "-o", elf, runtime / "crt1.o", obj,
                                   runtime / "libgcc.a", runtime / "libc.a", "-R", runtime / "os.elf"], quiet)


def run_il(il, arguments, *options, quiet):
    """Returns the completed tacemu run of the IL linked with the C library."""
    return run_pepp(arguments.pepp_term,
                    ["tacemu", *options, il, *(f"--extra-module={module}" for module in arguments.extra_modules)],
                    quiet)


def run_executable(elf, arguments, *options, max_steps=30_000_000, quiet):
    """Returns the completed emu run of the executable under the OS. The options go to emu."""
    return run_pepp(arguments.pepp_term, ["emu", "--system", "pep10", "--max-steps", max_steps, *options, elf,
                                          "--mmo", "charOut=-"], quiet)


def run_under_qemu(elf):
    """Returns the exit status of an rv32i Linux executable. Raises CommandFailed on a timeout or output to stderr."""
    try:
        ran = subprocess.run([sys.executable, "-I", RUN_QEMU, "-march=rv32i", elf], capture_output=True, text=True,
                             errors="replace", timeout=60)
    except subprocess.TimeoutExpired:
        raise CommandFailed("qemu timed out")
    if ran.stderr: raise CommandFailed(f"qemu exited with {ran.returncode}\n{ran.stderr.rstrip()}")
    return ran.returncode


def pipeline_passes(program, flags, arguments):
    """Returns cc's optimization and code generation passes as a comma-separated list for tac --passes."""
    return run_pepp(arguments.pepp_term, ["cc", *flags, "--print-pipeline-passes", "-S", program.source],
                    quiet=True).stdout.strip()


def optional_passes(program, flags, arguments):
    """Returns cc's optional passes with the flags, in order. cc lists them on stderr."""
    listed = run_pepp(arguments.pepp_term, ["cc", *flags, "--opt-bisect=0", "--print-pipeline-passes",
                                            program.source], quiet=True)
    return re.findall(r"^BISECT: NOT running pass \(\d+\) (\S+)$", listed.stderr, re.M)
