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

"""Run a sequence of pepp-term commands and check the output of the last one.

The test reads the environment variable PEPP_TERM to find pepp-term.
Commands run in a temporary copy of the test file's directory.
All paths are relative to that temp directory.

A test definition is composed of two parts: options and expected outputs.

Valid options lines are as follows:
    #name: TEST-NAME          Reported instead of the test file's path.
    #run: [not] ARGS          Run `pepp-term ARGS`. Must exit with 0, or with non-zero after "not".
                              Required, may repeat. Commands run in order, and the first to exit
                              unexpectedly fails the test.
    # <any non-: here>        Comments.
- ARGS are split like a shell would, but there are no pipes, redirections, or substitutions.

The expected outputs are matched against the stdout followed by the stderr of the last command.
The first line not starting with #, including a blank line, begins the expected outputs.
Each line is a regular expression which must match an entire line of output.
For this reason, regex metacharacters (e.g., +*.) need escaping.
In this section, any line beginning with # is a comment, except for #..., which skips any number
of output lines up until the next match.
Blank lines are ignored.

The language was derived from binutils/testsuite/lib/binutils-common.exp and LLVM's lit.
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

SINGLE = {"name"}
REPEATABLE = {"run"}
OPTION_LINE = re.compile(r"#\s*(\w+):\s*(.*)")


class TestError(Exception):
    """A malformed test file."""


@dataclasses.dataclass
class Command:
    arguments: list[str]
    fails: bool

    @classmethod
    def parse(cls, line):
        arguments = shlex.split(line)
        if arguments[:1] == ["not"]: return cls(arguments[1:], True)
        return cls(arguments, False)


@dataclasses.dataclass
class Test:
    path: pathlib.Path
    name: str
    commands: list[Command]

    @classmethod
    def parse(cls, path):
        options = read_options(path)
        if "run" not in options: raise TestError("needs a run option")
        return cls(path=path, name=options.get("name", str(path)),
                   commands=[Command.parse(line) for line in options["run"]])


def read_options(path):
    options = collections.defaultdict(list)
    header = itertools.takewhile(lambda line: line.startswith("#"), path.read_text().splitlines())
    for match in filter(None, map(OPTION_LINE.fullmatch, header)):
        key, value = match.groups()
        if key not in SINGLE | REPEATABLE: raise TestError(f"unknown option {key}")
        options[key].append(value)
    for key in SINGLE & options.keys():
        if len(options[key]) > 1: raise TestError(f"option {key} appears more than once")
        options[key] = options[key][0]
    return options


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
        for command in test.commands:
            result = subprocess.run([os.environ["PEPP_TERM"], *command.arguments], cwd=scratch,
                                    capture_output=True, text=True, timeout=60)
            if (result.returncode != 0) != command.fails:
                return [f"{shlex.join(command.arguments)} exited with {result.returncode}\n"
                        f"{result.stdout}{result.stderr}"]
    output = result.stdout + result.stderr
    return regexp_diff(output.splitlines(), test.path.read_text().splitlines())


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("test", type=pathlib.Path, metavar="FILE.d")
    path = parser.parse_args().test
    try:
        test = Test.parse(path)
        name, failures = test.name, run(test)
    except TestError as error:
        name, failures = str(path), [str(error)]
    print(f"{'FAIL' if failures else 'PASS'}: {name}", *failures, sep="\n")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
