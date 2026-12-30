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

"""Compile and run GCC's torture tests. A test passes if it exits with status 0. With -c, it passes if cc compiles it.

  python3 test/corpus torture DIRECTORY/*.c          run each test at -O0 and -O1, for rv32 and Pep/10
  python3 test/corpus torture pr34154.c -march pep10 -O 1 --each-pass
                                                     report the first optional pass that makes a test fail
  python3 test/corpus torture DIRECTORY/*.c --emu    also run the Pep/10 programs on the simulator
  python3 test/corpus torture -c DIRECTORY/*.c       compile each test, but run none (e.g., gcc.c-torture/compile)
  python3 test/corpus torture pr34154.c -- --verify-each
                                                     pass the flags after -- to cc

torture prints a verdict for each run of a test: one per target and level and, with --emu, one more on the simulator. If
a test fails in tacemu, torture does not run it on the simulator at that level.
  PASS         the test exited with status 0
  FAIL         any other result, such as an internal compiler error, followed by the command's output
  UNSUPPORTED  cc rejected the test with a diagnostic, whose first error follows
  SKIP         a directive skips the run
  XFAIL        cc or the link rejected the test, as a dg-xfail-if directive expects
  XPASS        the test passed despite its dg-xfail-if directive
For each target, torture ends by counting the runs by verdict, and the unexpected failures by first error.

torture skips a test, or expects it to fail, by these DejaGnu directives, described in the GCC internals manual. In an
option list, it accepts only -O<level>.
  { dg-require-effective-target KEYWORD }        skip the test unless the target has the property (e.g., int32plus)
  { dg-do ACTION { target SELECTOR } }           skip the test unless the selector matches
  { dg-skip-if REASON { SELECTOR } [{ -O0 }] }   skip the test if the selector and the level match
  { dg-xfail-if REASON { SELECTOR } [{ -O0 }] }  expect a rejection if the selector and the level match
A selector lists target triplets (e.g., pep10-*-*) and effective-target keywords. Only the runs added by --emu match the
keyword `simulator`.

With -c, a test with a dg-error directive for the target passes only if cc rejects it with a diagnostic. torture ignores
the expected message and line.

With -c, torture assembles each Pep/10 test and writes the IL of each rv32 test, since rv32 has no backend. It ignores
--emu and --each-pass.

cc compiles each test with the -std flag of its dg-options or dg-additional-options. A test with
dg-add-options stack_size also gets a definition of STACK_SIZE.

tacemu runs the programs of both targets. It reports a call of abort, or of exit with a status other than 0, as
`@_exit ^failure: trap`, and a call of a function missing from core/crt/libc as `has no definition`.

The exit code is 1 if a run ends in FAIL, UNSUPPORTED or XPASS, 77 if every run is skipped, and otherwise 0.
"""

import argparse
import collections
import concurrent.futures
import fnmatch
import functools
import os
import pathlib
import re
import sys
import tempfile
import typing

from check import CHECKED_LEVELS, add_level_options, check_each_pass, interpret_program, simulate_program
from manifest import Program
from term import HERE, CommandFailed, add_pepp_term, build_libc, build_runtime, run_pepp

TARGETS = ["rv32", "pep10"]
# The output of cc -dumpmachine, with the vendor inserted by GNU's config.sub.
TRIPLETS = {"rv32": "riscv32-unknown-elf", "pep10": "pep10-unknown-elf"}
HEADER = HERE / "torture.h"
# The keywords of GCC's lib/target-supports.exp that do not match each target. Only the runs of --emu match simulator.
MISSING_EFFECTIVE_TARGETS = {
    "rv32": {"freestanding", "int128", "llp64", "lp64", "simulator"},
    "pep10": {"freestanding", "int128", "int32", "int32plus", "llp64", "lp64", "ptr32plus", "simulator", "size20plus",
              "size24plus", "size32plus"},
}
KNOWN_EFFECTIVE_TARGETS = set().union(*MISSING_EFFECTIVE_TARGETS.values())
SKIPPED_EXIT = 77
# Skips the function that cc's backend, or tacemu for an undefined symbol, prints before a message.
ERROR = re.compile(r"^(?:.*?: error: (?:in function '[^']*': |@\S+ \^\S+: (?=@))?|(?=internal compiler error: ))(.*)",
                   re.M)
STANDARD_FLAG = re.compile(r"-std=\w+")
# The text of a Tcl list with braces nested up to three deep.
TCL_LIST = r'(?:"[^"]*"|[^{}"])*'
for _ in range(3): TCL_LIST = rf'(?:"[^"]*"|[^{{}}"]|\{{{TCL_LIST}\}})*'
TCL_WORD = re.compile(rf'"([^"]*)"|\{{({TCL_LIST})\}}|([^\s{{}}"]+)')
DIRECTIVE = re.compile(rf"\{{\s*(dg-{TCL_LIST})\}}")
# Must not exceed the size of malloc's heap, since 960521-1 allocates STACK_SIZE bytes.
STACK_SIZE_FLAG = "-DSTACK_SIZE=1024"


def first_error(failure):
    """Returns the first error message in the failure, or the failure's first line if it has none."""
    match = ERROR.search(failure)
    return match[1] if match else failure.partition("\n")[0]


class Run(typing.NamedTuple):
    target: str
    level: int
    simulator: bool

    def __str__(self):
        return f"-march {self.target} -O{self.level}{' --emu' if self.simulator else ''}"

    def missing_effective_targets(self):
        return MISSING_EFFECTIVE_TARGETS[self.target] - ({"simulator"} if self.simulator else set())


class Result(typing.NamedTuple):
    verdict: str
    # The reason given by a directive, or the output of a failed command.
    detail: str = ""


def is_rejection(failure):
    """Returns true if cc rejected a test with a diagnostic."""
    # A sanitizer also exits with 1, so require a diagnostic from cc.
    return "cc exited with 1\n" in failure and ": error: " in failure


def is_link_error(failure):
    """Returns true if ld reported an error, or tacemu reported a function without a definition."""
    return bool(re.search(r"\bld exited with 1\n(.*\n)*?ld: |has no definition$", failure, re.M))


def tcl_words(text):
    """Returns the words of a Tcl list without their quotes or braces."""
    return [match[match.lastindex] for match in TCL_WORD.finditer(text)]


@functools.cache
def directives(source):
    """Returns the words of each DejaGnu directive in a file."""
    # Some tests contain bytes that are not UTF-8.
    return [tcl_words(match[1]) for match in DIRECTIVE.finditer(source.read_text(errors="replace"))]


def selects_run(selector, run):
    """Returns true if the run matches the selector. Exits on &&, on ! except as the first word, and on a keyword absent
    from MISSING_EFFECTIVE_TARGETS."""
    words = tcl_words(selector)
    if words == [selector]:
        if "-" in selector: return fnmatch.fnmatchcase(TRIPLETS[run.target], selector)
        elif selector in KNOWN_EFFECTIVE_TARGETS: return selector not in run.missing_effective_targets()
    elif words[0] == "!" and len(words) == 2: return not selects_run(words[1], run)
    elif "&&" not in words and "!" not in words: return any(selects_run(word, run) for word in words if word != "||")
    sys.exit(f"corpus: torture does not support the selector {selector}")


def target_selector(argument):
    """Returns the selector of a directive's { target SELECTOR } argument, or None."""
    keyword, *selector = argument.split(maxsplit=1)
    return selector[0].strip() if keyword == "target" else None


def selects_level(options, run):
    """Returns true if a directive's option list includes the level of the run, or is absent. Exits on a second list and
    on an option other than -O<level>."""
    levels = [level for option in options for level in tcl_words(option)]
    if len(options) > 1 or not all(re.fullmatch(r"-O\d", level) for level in levels):
        sys.exit(f"corpus: torture does not support the options {options}")
    return not options or f"-O{run.level}" in levels


def expected_result(test, run):
    """Returns SKIP or XFAIL with the reason, or PASS."""
    expected = Result("PASS")
    for directive in directives(test.source):
        match directive:
            # torture ignores a requirement limited by a selector (e.g., { target x86 }).
            case ["dg-require-effective-target", name] if name in run.missing_effective_targets():
                return Result("SKIP", f"requires {name}")
            case ["dg-do", _, argument] if selector := target_selector(argument):
                if not selects_run(selector, run): return Result("SKIP", f"dg-do selects {selector}")
            case ["dg-skip-if", reason, selector, *options] if selects_run(selector, run):
                if selects_level(options, run): return Result("SKIP", reason)
            case ["dg-xfail-if", reason, selector, *options] if selects_run(selector, run):
                if selects_level(options, run): expected = Result("XFAIL", reason)
    return expected


def expects_error(test, run):
    """Returns true if a dg-error directive of the test applies to the run."""
    for directive in directives(test.source):
        match directive:
            case ["dg-error", _] | ["dg-error", _, _]: return True
            case ["dg-error", _, _, argument, *_] if selector := target_selector(argument):
                if selects_run(selector, run): return True
    return False


def test_flags(test):
    """Returns the flags of cc requested by the test's dg- directives."""
    flags = []
    for directive in directives(test.source):
        match directive:
            case ["dg-options" | "dg-additional-options", options, *_]: flags += STANDARD_FLAG.findall(options)[:1]
            case ["dg-add-options", "stack_size"]: flags.append(STACK_SIZE_FLAG)
    return flags


def compile_test(test, level, out, arguments):
    """Compiles the test at the level into the output directory. Returns the failure, or None."""
    output = out / f"{test.name}.O{level}"
    output_flags = ["-c", "-o", f"{output}.o"] if arguments.target == "pep10" else ["--emit-tac", f"{output}.pept"]
    failure = None
    try:
        run_pepp(arguments.pepp_term, ["cc", f"-O{level}", *arguments.cc_args, *output_flags, test.source], quiet=True)
    except CommandFailed as error:
        failure = str(error)
    if not expects_error(test, Run(arguments.target, level, simulator=False)): return failure
    elif failure and is_rejection(failure): return None
    return failure or "cc compiled a test with a dg-error directive"


def steps(arguments):
    """Returns the checks to run per level, each paired with a flag set for the simulator."""
    if arguments.compile: return [(compile_test, False)]
    elif arguments.each_pass: return [(check_each_pass, arguments.emu)]
    return [(interpret_program, False), *([(simulate_program, True)] if arguments.emu else [])]


def result_of(failure, expected):
    """Returns the result of a run. dg-xfail-if excuses only a rejection by cc or a link error."""
    if failure is None: return Result("XPASS", expected.detail) if expected.verdict == "XFAIL" else Result("PASS")
    elif expected.verdict == "XFAIL" and (is_rejection(failure) or is_link_error(failure)): return expected
    return Result("UNSUPPORTED" if is_rejection(failure) else "FAIL", failure)


def run_test(test, out, arguments):
    """Returns a dict from each run of the test to its result."""
    # Tests run in parallel, so each needs its own flags.
    arguments = argparse.Namespace(**vars(arguments))
    arguments.cc_args = [*test_flags(test), *arguments.cc_args]
    results = {}
    for level in arguments.levels or CHECKED_LEVELS:
        for check, simulator in steps(arguments):
            run = Run(arguments.target, level, simulator)
            results[run] = expected_result(test, run)
            if results[run].verdict == "SKIP": continue
            failure = check(test, level, out, arguments)
            results[run] = result_of(failure, results[run])
            if failure: break
    return results


def print_result(test, run, result):
    line = f"{result.verdict}: {test.name} {run}"
    if result.verdict == "UNSUPPORTED": print(f"{line}: {first_error(result.detail)}")
    elif result.verdict == "FAIL": print(line, result.detail, sep="\n")
    else: print(f"{line}: {result.detail}" if result.detail else line)


def run_target(tests, target, out, pool, arguments):
    """Runs the tests for one target, and returns the number of runs with each verdict."""
    arguments = argparse.Namespace(**vars(arguments))
    arguments.target = target
    arguments.extra_modules = build_libc(out, arguments, "-march", target)
    include_flags = [] if arguments.compile else ["-include", HEADER]
    arguments.cc_args = ["-march", target, "-w", *include_flags, *arguments.cc_args]
    arguments.emu = arguments.emu and target == "pep10" and not arguments.compile
    if arguments.emu: arguments.runtime = build_runtime(out, arguments)
    verdicts, errors = collections.Counter(), collections.Counter()
    for test, results in zip(tests, pool.map(lambda test: run_test(test, out, arguments), tests)):
        for run, result in results.items():
            print_result(test, run, result)
            verdicts[result.verdict] += 1
            if result.verdict in ("FAIL", "UNSUPPORTED"): errors[first_error(result.detail)] += 1
    print(f"{target}:", ", ".join(f"{count} {verdict}" for verdict, count in sorted(verdicts.items())))
    for error, count in errors.most_common(): print(f"{count:6} {error}")
    return verdicts


def run_torture(arguments):
    tests = [Program(name=file.stem, source=file, result=0, skip=None, benchmark=False) for file in arguments.files]
    with tempfile.TemporaryDirectory() as scratch, concurrent.futures.ThreadPoolExecutor(arguments.jobs) as pool:
        verdicts = set().union(*[run_target(tests, target, pathlib.Path(scratch, target), pool, arguments)
                                 for target in arguments.targets or TARGETS])
    if verdicts & {"FAIL", "UNSUPPORTED", "XPASS"}: return 1
    return SKIPPED_EXIT if verdicts == {"SKIP"} else 0


def add_parser(commands):
    parser = commands.add_parser("torture", help="compile and run GCC's torture tests", description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("files", nargs="+", type=pathlib.Path, metavar="FILE", help="tests to run")
    add_pepp_term(parser)
    parser.add_argument("-march", dest="targets", choices=TARGETS, action="append",
                        help="repeatable target (default: rv32 and pep10)")
    add_level_options(parser)
    parser.add_argument("-c", dest="compile", action="store_true", help="compile each test, but do not run it")
    parser.add_argument("--emu", action="store_true", help="also run the Pep/10 programs on the simulator")
    parser.add_argument("-j", "--jobs", type=int, metavar="N", default=os.cpu_count(),
                        help="tests to run in parallel (default: one per CPU)")
    parser.set_defaults(run=run_torture, keep=False)
