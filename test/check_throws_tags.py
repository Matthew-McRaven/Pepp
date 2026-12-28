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

"""Find Catch2 test cases with a missing or unneeded [!throws] tag.

Runs each case alone and logs its calls of __cxa_throw, including throws that the code under test catches.
Exits with 1 if an untagged case throws or any case fails.

Example: python3 test/check_throws_tags.py build/output/test-core

Needs Linux, a C++ compiler and test programs compiled with exceptions. On macOS, use the build container.
"""

import argparse
import concurrent.futures
import functools
import json
import os
import pathlib
import re
import subprocess
import sys
import tempfile

LOGGER_SOURCE = pathlib.Path(__file__).with_name("throw_logger.cpp")


def list_cases(program):
    result = subprocess.run([program, "--list-tests", "--reporter", "json"], capture_output=True, text=True, check=True)
    return json.loads(result.stdout)["listings"]["tests"]


def thrown_types(program, logger, case):
    """Runs one case in a temporary directory, returning its exit code and the types it threw."""
    pattern = re.sub(r'([\\,\[\]"*~])', r"\\\1", case["name"])
    with tempfile.TemporaryDirectory() as directory:
        log = pathlib.Path(directory, "throws.log")
        environment = os.environ | {"LD_PRELOAD": str(logger), "THROW_LOG": str(log)}
        result = subprocess.run([program, pattern], cwd=directory, env=environment, capture_output=True, timeout=600)
        return result.returncode, sorted(set(log.read_text().splitlines())) if log.exists() else []


def print_cases(title, lines):
    print(f"{title}: {len(lines)}", *sorted(lines), sep="\n  ")


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("programs", metavar="PROGRAM", type=pathlib.Path, nargs="+", help="Catch2 test programs")
    arguments = parser.parse_args()
    if sys.platform != "linux": parser.error("needs Linux for LD_PRELOAD")

    untagged, unneeded, failed = [], [], []
    with tempfile.TemporaryDirectory() as directory, concurrent.futures.ThreadPoolExecutor(os.cpu_count()) as pool:
        logger = pathlib.Path(directory, "throw_logger.so")
        subprocess.run([os.environ.get("CXX", "c++"), "-shared", "-fPIC", "-o", logger, LOGGER_SOURCE], check=True)
        for program in (path.resolve() for path in arguments.programs):
            cases = list_cases(program)
            results = pool.map(functools.partial(thrown_types, program, logger), cases)
            for case, (status, types) in zip(cases, results):
                location = case["source-location"]
                line = f"{location['filename']}:{location['line']}: {case['name']}"
                tagged = "!throws" in case["tags"]
                if status: failed.append(f"{line} (exit {status})")
                if types and not tagged: untagged.append(f"{line} ({', '.join(types)})")
                if tagged and not types: unneeded.append(line)
    print_cases("Untagged cases that threw", untagged)
    print_cases("Tagged cases that did not throw", unneeded)
    if failed: print_cases("Failed cases, which may not have reached every throw", failed)
    return 1 if untagged or failed else 0


if __name__ == "__main__":
    sys.exit(main())
