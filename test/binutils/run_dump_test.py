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

"""Run an assemble+link unit test against pepp-term.

The test reads the environment variable PEPP_TERM to find pepp-term.
Commands run in a temporary copy of the test file's directory.
All paths are relative to that temp directory.

A test definition is composed of two parts: options and expected outputs.

Valid options lines are as follows:
    #name: TEST-NAME          Reported instead of the test file's path.
    #source: SOURCE [FLAGS]   Assemble SOURCE with the "as" flags plus FLAGS. May repeat.
    #as: FLAGS                Flags for every `pepp-term as`.
    #ld: FLAGS                Run `pepp-term ld FLAGS -o <DUMPED> <OBJECTS>`, where <OBJECTS> are
                              the assembled sources. FLAGS may list prebuilt inputs to link.
    #addr2line: FLAGS         Run `pepp-term addr2line FLAGS <DUMPED>`.
    #readelf: FLAGS           Run `pepp-term readelf FLAGS <DUMPED>`.
    #error: REGEX             Some command must fail, and REGEX must match somewhere in its stdout
                              or stderr. May repeat. The expected outputs are then not checked.
    # <any non-: here>        Comments.
- <DUMPED> is appended by the runner. It is the linked output if #ld is present, otherwise the
  only object. FLAGS that take a file (e.g., addr2line's -e) must therefore come last.
- At least one of {source, ld} must be present.
- At most one of {addr2line, readelf} may be present.
- At least one of {addr2line, readelf, error} must be present.

The first line not starting with #, including a blank line, begins the expected outputs.
Each line is a regular expression which must match an entire line of output.
For this reason, regex metacharacters (e.g., +*.) need escaping.
In this section, any line beginning with # is a comment, except for #..., which skips any number
of output lines up until the next match.
Blank lines are ignored.

The language was derived from binutils/testsuite/lib/binutils-common.exp.
"""

import argparse
import collections
import dataclasses
import difflib
import itertools
import os
import pathlib
import re
import shlex
import shutil
import subprocess
import sys
import tempfile

DUMP_PROGRAMS = ("addr2line", "readelf")
SINGLE = {"name", "as", "ld", *DUMP_PROGRAMS}
REPEATABLE = {"source", "error"}
OPTION_LINE = re.compile(r"#\s*(\w+):\s*(.*)")


class DumpTestError(Exception):
    """A malformed .d file."""


class CommandFailed(Exception):
    def __init__(self, command, result):
        super().__init__(f"{shlex.join(command)} exited with {result.returncode}")
        self.output = result.stdout + result.stderr


@dataclasses.dataclass
class DumpTest:
    path: pathlib.Path
    name: str
    sources: list[list[str]]
    as_flags: list[str]
    ld_flags: list[str] | None
    dumper: list[str] | None
    errors: list[str]

    @classmethod
    def parse(cls, path):
        options = read_options(path)
        dumpers = [program for program in DUMP_PROGRAMS if program in options]
        if len(dumpers) > 1:
            raise DumpTestError(f"needs at most one of {', '.join(DUMP_PROGRAMS)}")
        if not dumpers and "error" not in options:
            raise DumpTestError(f"needs one of {', '.join(DUMP_PROGRAMS)}, or error")
        if "source" not in options and "ld" not in options:
            raise DumpTestError("needs a source or ld option")
        return cls(
            path=path,
            name=options.get("name", str(path)),
            sources=[shlex.split(source) for source in options.get("source", [])],
            as_flags=shlex.split(options.get("as", "")),
            ld_flags=shlex.split(options["ld"]) if "ld" in options else None,
            dumper=[dumpers[0], *shlex.split(options[dumpers[0]])] if dumpers else None,
            errors=options.get("error", []),
        )

    def commands(self):
        """Yields each pepp-term command line, ending with the dump tool's."""
        objects = []
        for index, (source, *flags) in enumerate(self.sources):
            objects.append(f"dump{index}.o")
            yield ["as", *self.as_flags, *flags, "-o", objects[-1], source]
        if self.ld_flags is not None:
            yield ["ld", *self.ld_flags, "-o", "dump", *objects]
            dumped = "dump"
        elif len(objects) == 1: dumped = objects[0]
        else: raise DumpTestError("several sources need an ld option")
        if self.dumper: yield [*self.dumper, dumped]


def read_options(path):
    options = collections.defaultdict(list)
    header = itertools.takewhile(lambda line: line.startswith("#"), path.read_text().splitlines())
    for match in filter(None, map(OPTION_LINE.fullmatch, header)):
        key, value = match.groups()
        if key not in SINGLE | REPEATABLE: raise DumpTestError(f"unknown option {key}")
        options[key].append(value)
    for key in SINGLE & options.keys():
        if len(options[key]) > 1: raise DumpTestError(f"option {key} appears more than once")
        options[key] = options[key][0]
    return options


def pepp_term(command, scratch):
    result = subprocess.run([os.environ["PEPP_TERM"], *command], cwd=scratch,
                            capture_output=True, text=True, timeout=60)
    if result.returncode != 0: raise CommandFailed(command, result)
    return result.stdout


def regexp_diff(actual, expected):
    """Returns a unified diff of actual against expected, empty if actual matches.

    Similar to GNU's regexp_diff, each expected line is a regex matching a whole output line, "#..."
    skips output lines, other # lines are comments, and blank lines are ignored.
    """
    actual = [line for line in actual if line]
    expected = [line for line in expected if line and (line == "#..." or line[0] != "#")]
    pattern = "".join(r"(?:.*\n)*?" if line == "#..." else f"(?:{line})\n" for line in expected)
    if re.fullmatch(pattern, "".join(line + "\n" for line in actual)): return []
    return list(difflib.unified_diff(expected, actual, "expected", "actual", lineterm=""))


def run(test):
    """Returns the failures of test, empty if it passes."""
    with tempfile.TemporaryDirectory() as scratch:
        shutil.copytree(test.path.parent, scratch, dirs_exist_ok=True)
        try:
            for command in test.commands(): output = pepp_term(command, scratch)
        except CommandFailed as failure:
            if not test.errors: return [f"{failure}\n{failure.output}"]
            return [f"error /{regex}/ does not match: {failure}\n{failure.output}"
                    for regex in test.errors if not re.search(regex, failure.output)]
    if test.errors: return ["every command succeeded, but an error was expected"]
    return regexp_diff(output.splitlines(), test.path.read_text().splitlines())


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("test", type=pathlib.Path, metavar="FILE.d")
    path = parser.parse_args().test
    try:
        test = DumpTest.parse(path)
        name, failures = test.name, run(test)
    except DumpTestError as error:
        name, failures = str(path), [str(error)]
    print(f"{'FAIL' if failures else 'PASS'}: {name}", *failures, sep="\n")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
