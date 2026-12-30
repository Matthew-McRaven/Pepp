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

"""Reads the manifests of the corpus, and implements `list`."""

import dataclasses
import json
import os
import pathlib
import sys

from term import HERE

SUBMODULE = HERE.parent / "3rd" / "pepp-test"
CORPUS_MANIFEST = pathlib.Path(os.environ.get("PEPP_TEST_DIR") or SUBMODULE).resolve() / "corpus" / "manifest.json"
FIGURES_MANIFEST = HERE / "manifest.json"


@dataclasses.dataclass
class Program:
    name: str
    source: pathlib.Path
    # main's result, or None for a program with only io fixtures.
    result: int | None
    # Why harnesses skip the program, or None.
    skip: str | None
    # True for a program written independently of the compiler's passes.
    benchmark: bool


def read_manifest(path):
    """Returns the manifest's programs. Paths in the manifest are relative to its directory."""
    data = json.loads(path.read_text())
    if data["version"] != 1: sys.exit(f"corpus: {path}: unsupported version {data['version']}")
    return [Program(name=entry["name"], source=path.parent / entry["source"], result=entry.get("result"),
                    skip=entry.get("skip"), benchmark=entry.get("benchmark", False)) for entry in data["programs"]]


def read_manifests():
    """Returns the programs of Pepp-Test, then the book figures. Exits if Pepp-Test is not checked out."""
    if not CORPUS_MANIFEST.is_file():
        print(f"corpus: {CORPUS_MANIFEST} is missing. Run git submodule update --init test/3rd/pepp-test, or update "
              "the checkout in PEPP_TEST_DIR.", file=sys.stderr)
        sys.exit(2)
    return [*read_manifest(CORPUS_MANIFEST), *read_manifest(FIGURES_MANIFEST)]


def benchmark_names(programs):
    return {program.name for program in programs if program.benchmark}


def find_programs(names):
    """Returns the named programs, or every program if no name is given. Exits on an unknown name."""
    programs = read_manifests()
    if unknown := set(names) - {program.name for program in programs}:
        sys.exit(f"corpus: not in a manifest: {', '.join(sorted(unknown))}")
    return [program for program in programs if not names or program.name in names]


def run_list(arguments):
    for program in read_manifests():
        print(f"{program.name}: skipped, {program.skip}" if program.skip else program.name)
    return 0


def add_parser(commands):
    parser = commands.add_parser("list", help="print each program, and why any is skipped")
    parser.set_defaults(run=run_list)
