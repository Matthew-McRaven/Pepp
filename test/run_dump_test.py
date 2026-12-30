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

"""Run a sequence of pepp-term commands and check their output.

The test reads the environment variable PEPP_TERM to find pepp-term.
Commands run in a temporary copy of the test file's directory.
All paths are relative to that temp directory.

A test definition is composed of two parts: options and expected outputs.

Valid options lines are as follows:
    #name: TEST-NAME          Reported instead of the test file's path.
    #run: [not] ARGS          Run `pepp-term ARGS`. Must exit with 0, or with 1 to 98 after "not".
                              Required, may repeat. Commands run in order, and the first to exit
                              unexpectedly fails the test.
    #cmp: PRODUCED EXPECTED   After the commands, PRODUCED must equal EXPECTED byte for byte.
                              May repeat.
    #stream: STREAM           Match the expected outputs against only stdout or only stderr.
    #fsize: BYTES             Fail each write past BYTES of a file. Needs a POSIX system.
    # <any non-: here>        Comments.
- ARGS are split like a shell would, but there are no pipes, redirections, or substitutions.

The expected outputs are matched against each command in order, its stdout before its stderr.
The first line not starting with #, including a blank line, begins the expected outputs.
Each line is a regular expression which must match an entire line of output.
For this reason, regex metacharacters (e.g., +*.) need escaping.
In this section, any line beginning with # is a comment, except for #..., which skips any number
of output lines up until the next match.
Blank lines are ignored.

Runner options:
    --redirect SUBCOMMAND PROGRAM   Run `PROGRAM ARGS...` instead of `pepp-term SUBCOMMAND ARGS...`.
                                    May repeat (e.g., `--redirect ar riscv64-elf-ar` checks a test
                                    against GNU ar).
    --record                        Copy each PRODUCED file over its EXPECTED file instead of
                                    comparing them. Record from a reference tool via --redirect, or
                                    from pepp-term when no other tool reads the output (e.g., IL).
    -v, --verbose                   Print each command, then copy its stdout and stderr to the runner's.
                                    The environment variable PEPP_TEST_VERBOSE=1 also enables this mode.

The language was derived from binutils/testsuite/lib/binutils-common.exp and LLVM's lit.
"""

import argparse
import collections
import dataclasses
import difflib
import functools
import itertools
import os
import pathlib
import re
import shlex
import shutil
import signal
import subprocess
import sys
import tempfile

SINGLE = {"name", "stream", "fsize"}
REPEATABLE = {"run", "cmp"}
STREAMS = ("stdout", "stderr")
OPTION_LINE = re.compile(r"#\s*(\w+):\s*(.*)")
SANITIZER_EXIT = 99  # Sanitizers exit with 1 by default, as pepp-term does for an error.


class TestError(Exception):
    """A malformed test, or a command that exited unexpectedly."""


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
    comparisons: list[tuple[str, str]]
    streams: tuple[str, ...]
    fsize: int | None

    @classmethod
    def parse(cls, path):
        options = read_options(path)
        if "run" not in options: raise TestError("needs a run option")
        comparisons = [tuple(shlex.split(line)) for line in options.get("cmp", [])]
        if any(len(pair) != 2 for pair in comparisons): raise TestError("cmp needs two files")
        streams = (options["stream"],) if "stream" in options else STREAMS
        if not set(streams) <= set(STREAMS): raise TestError(f"unknown stream {options['stream']}")
        return cls(path=path, name=options.get("name", str(path)),
                   commands=[Command.parse(line) for line in options["run"]],
                   comparisons=comparisons, streams=streams,
                   fsize=int(options["fsize"]) if "fsize" in options else None)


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


def sanitizer_environment():
    """Returns a copy of the environment in which sanitizer reports exit with SANITIZER_EXIT."""
    environment = os.environ.copy()
    for key in ("ASAN_OPTIONS", "UBSAN_OPTIONS"):
        environment[key] = ":".join(filter(None, [environment.get(key), f"exitcode={SANITIZER_EXIT}"]))
    return environment


def limit_file_size(size):
    """Limits the size of each file written by this process."""
    import resource
    signal.signal(signal.SIGXFSZ, signal.SIG_IGN)
    resource.setrlimit(resource.RLIMIT_FSIZE, (size, size))


def execute(test, scratch, argv, verbose=False):
    """Runs the commands of test in scratch, returning their output lines. argv maps ARGS to a command."""
    output = []
    environment, before_run = sanitizer_environment(), None
    if test.fsize is not None:
        before_run = functools.partial(limit_file_size, test.fsize)
        # A coverage build reports a failed write of its profile, so discard the profile.
        environment["LLVM_PROFILE_FILE"] = os.devnull
    for command in test.commands:
        result = subprocess.run(argv(command.arguments), cwd=scratch, env=environment,
                                capture_output=True, text=True, timeout=60, preexec_fn=before_run)
        if verbose:
            print(f"$ {shlex.join(argv(command.arguments))}  (exit {result.returncode})", flush=True)
            sys.stdout.write(result.stdout)
            sys.stderr.write(result.stderr)
            sys.stdout.flush(), sys.stderr.flush()
        accepted = range(1, SANITIZER_EXIT) if command.fails else (0,)
        if result.returncode not in accepted:
            raise TestError(f"{shlex.join(command.arguments)} exited with {result.returncode}\n"
                            f"{result.stdout}{result.stderr}")
        output += "".join(getattr(result, stream) for stream in test.streams).splitlines()
    return output


def compare(scratch, produced, expected):
    """Returns how produced differs from expected, or None if their bytes are equal."""
    paths = pathlib.Path(scratch, produced), pathlib.Path(scratch, expected)
    if missing := [str(path.name) for path in paths if not path.is_file()]:
        return f"cmp {produced} {expected}: {', '.join(missing)} does not exist"
    actual, wanted = (path.read_bytes() for path in paths)
    if actual == wanted: return None
    first = next((i for i, (a, b) in enumerate(zip(actual, wanted)) if a != b), min(len(actual), len(wanted)))
    return f"cmp {produced} {expected}: differ at byte {first} ({len(actual)} vs {len(wanted)} bytes)"


def run(test, argv, record=False, verbose=False):
    """Returns the failures of test, empty if it passes. If record, copies each produced file over its expected file."""
    with tempfile.TemporaryDirectory() as scratch:
        shutil.copytree(test.path.parent, scratch, dirs_exist_ok=True)
        output = execute(test, scratch, argv, verbose)
        if record:
            for produced, expected in test.comparisons:
                shutil.copyfile(pathlib.Path(scratch, produced), test.path.parent / expected)
            failures = []
        else:
            failures = [failure for pair in test.comparisons if (failure := compare(scratch, *pair))]
    return failures + regexp_diff(output, test.path.read_text().splitlines())


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("test", type=pathlib.Path, metavar="FILE.d")
    parser.add_argument("--redirect", nargs=2, action="append", default=[], metavar=("SUBCOMMAND", "PROGRAM"))
    parser.add_argument("--record", action="store_true")
    parser.add_argument("-v", "--verbose", action="store_true", default=os.environ.get("PEPP_TEST_VERBOSE") == "1")
    arguments = parser.parse_args()
    redirects = dict(arguments.redirect)

    def argv(command):
        if command[0] in redirects: return [redirects[command[0]], *command[1:]]
        return [os.environ["PEPP_TERM"], *command]

    path = arguments.test
    try:
        test = Test.parse(path)
        name, failures = test.name, run(test, argv, arguments.record, arguments.verbose)
    except TestError as error:
        name, failures = str(path), [str(error)]
    print(f"{'FAIL' if failures else 'PASS'}: {name}", *failures, sep="\n")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
