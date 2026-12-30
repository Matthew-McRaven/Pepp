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
"""Compare RISC-V programs compiled by Pepp with the same programs compiled by another compiler.

  test/fuzz_rv32.py build/output/pepp-term 0 100         try the seeds from 0 to 99
  test/fuzz_rv32.py build/output/pepp-term 7 8 -o bad    try seed 7, and save it in bad/7 if it fails
  test/fuzz_rv32.py build/output/pepp-term 0 100 --host  compare with a compiler for the host instead of Clang

Each seed gives one random C program, split into a.c, b.c and main.c. Its functions call each other and mix 32-bit and
64-bit integers, a few _BitInt types, records, variadic arguments, switches, loops and up to 45 live variables.

By default, Clang for rv32i gives the expected output. At each optimization level, Pepp compiles only a.c, only b.c, or
all three files, and Clang compiles the rest. A seed thus fails if Pepp and Clang disagree about the calling
convention, even if Pepp's caller and callee agree. With --host, a compiler for the host gives the expected output, and
Pepp compiles all three files. Only --host finds errors in Pepp's runtime library, since every rv32i program uses it.

Prints one line for each failure, such as
  seed 7 -O1 b.c: expected '2166136261', got '84696351'
  seed 9 -O0 all: pepp-term exited with 134: terminate called after throwing an instance of 'std::logic_error'
The first means that Pepp compiled b.c wrongly, or that it disagrees with Clang about a call. To shorten a saved
program, run a reducer (e.g., C-Vise) on the files compiled by Pepp. Exits with 1 if any seed fails.

Needs qemu-riscv32 and Clang with its RISC-V target. With --host, needs a C compiler for the host with _BitInt
(e.g., GCC 14) instead of Clang. The programs contain no undefined behavior except signed overflow and left shifts of
negative values, which compilers define with -fwrapv. They contain no floating point and no calls through pointers. A
change to the generator changes the program of each seed.
"""

import argparse
import concurrent.futures
import os
import pathlib
import random
import shutil
import subprocess
import sys
import tempfile

RUN_QEMU = pathlib.Path(__file__).with_name("run_qemu.py")
CLANG_FLAGS = ["--target=riscv32-unknown-elf", "-march=rv32i", "-mabi=ilp32", "-mno-relax", "-ffreestanding", "-w",
               "-fwrapv", "-O1", "-c"]
FILES = ["a.c", "b.c", "main.c"]
TIMEOUT = 60

# Chooses long long twice as often, since most of its operations take several instructions.
INTEGER_TYPES = ["int", "unsigned", "signed char", "unsigned char", "short", "unsigned short", "long long",
            "unsigned long long", "long long"]
PROMOTED_TYPES = ["int", "unsigned", "long long", "unsigned long long"]
# Values at or near the limits of shift counts, immediate operands, words and double words.
CONSTANTS = ["0", "1", "-1", "2", "7", "31", "32", "33", "63", "255", "2047", "2048", "-2048", "-2049", "4096",
             "65535", "0x7fffffff", "0x80000000u", "0xffffffffll", "0x100000000ll", "-0x100000001ll",
             "0x7fffffffffffffffll", "0x8000000000000000ull", "0x123456789abcdefll"]
COMPARISONS = ["<", ">", "<=", ">=", "==", "!="]


def width_of(bit_int):
    return int(bit_int[:-1].split("(")[1])


def tag_of(ctype):
    """Returns the tag of a record type (e.g., r3)."""
    return ctype.removeprefix("struct ")


class Generator:
    """One random C program."""

    def __init__(self, seed):
        self.random = random.Random(seed)
        self.bit_ints = [self.bit_int() for _ in range(4)]
        self.integers = INTEGER_TYPES + self.bit_ints
        # The psABI extends a _BitInt passed or returned by value, but Clang 20 skips signed widths 33 to 63.
        signature_bit_ints = [ctype for ctype in self.bit_ints if width_of(ctype) <= 32 or width_of(ctype) == 64]
        signature_types = INTEGER_TYPES + signature_bit_ints
        self.records = []
        for _ in range(self.random.randint(3, 6)): self.records.append(self.record())
        # Tuples of result type, parameter types and variadic argument types.
        self.functions = [(self.random_type(signature_types), self.random_types(0, signature_types), [])
                          for _ in range(6)]
        for _ in range(3):
            parameters = self.random_types(1, signature_types)
            variadic = self.random_types(1, PROMOTED_TYPES + signature_bit_ints)
            self.functions.append(("long long", parameters, variadic))

    def chance(self, probability): return self.random.random() < probability

    def bit_int(self):
        """Returns a _BitInt type of any width up to 64."""
        width = self.random.randint(1, 64)
        return f"unsigned _BitInt({width})" if width == 1 or self.chance(.5) else f"_BitInt({width})"

    def record_type(self): return f"struct r{self.random.randrange(len(self.records))}"

    def record(self):
        """Returns an alignment specifier, and a type, name and array length (or 0) per member of a random record."""
        alignment = self.random.choice(["", "", "", "_Alignas(8) ", "_Alignas(16) "])
        members = []
        for index in range(self.random.randint(1, 5)):
            roll = self.random.random()
            if roll < .75 or not self.records: member = self.random.choice(self.integers), f"m{index}", 0
            elif roll < .9: member = self.random.choice(self.integers), f"m{index}", self.random.choice([1, 2, 3, 5, 9])
            else: member = self.record_type(), f"m{index}", 0
            members.append(member)
        # The specifier applies to the first member, and _Alignas cannot weaken the alignment of a nested record.
        return "" if members[0][0].startswith("struct") else alignment, members

    def random_type(self, integers):
        if self.chance(.3): return self.record_type()
        return self.random.choice(integers)

    def random_types(self, minimum, integers):
        return [self.random_type(integers) for _ in range(self.random.randint(minimum, 9))]

    def integers_of(self, ctype, expression):
        """Given an lvalue of the type, returns an lvalue for each integer inside it."""
        if not ctype.startswith("struct"): return [expression]
        found = []
        for member, name, length in self.records[int(tag_of(ctype)[1:])][1]:
            for suffix in [f"[{index}]" for index in range(length)] or [""]:
                found += self.integers_of(member, f"{expression}.{name}{suffix}")
        return found

    def atom(self):
        roll = self.random.random()
        if roll < .62: return self.random.choice(self.variables + self.counters)
        elif roll < .68: return f"words[{self.random.randrange(8)}]"
        elif roll < .74: return f"doubles[{self.random.randrange(8)}]"
        elif roll < .84 and self.objects:
            return self.random.choice(self.integers_of(*self.random.choice(self.objects)))
        return self.constant()

    def constant(self): return self.random.choice(CONSTANTS)

    def bit_int_expression(self, a, b):
        """Returns a random operation on operands cast to a _BitInt type."""
        ctype = self.random.choice(self.bit_ints)
        roll = self.random.random()
        if roll < .5: return f"(({ctype})({a}) {self.random.choice('+-*&|^')} ({ctype})({b}))"
        elif roll < .7:
            return f"(({ctype})({a}) {self.random.choice(['<<', '>>'])} (({b}) & {width_of(ctype) - 1}))"
        elif roll < .8: return f"(({ctype})({a}) {self.random.choice(COMPARISONS)} ({ctype})({b}))"
        # Divide only unsigned operands, since -fwrapv leaves the least signed value divided by -1 undefined.
        elif roll < .9 and ctype.startswith("unsigned"):
            return f"(({ctype})({a}) {self.random.choice('/%')} ({ctype})(({b}) | 1))"
        return f"({self.random.choice('-~')}({ctype})({a}))"

    def expression(self, depth):
        if depth == 0: return self.atom()
        a, b = self.expression(depth - 1), self.expression(depth - 1)
        if self.chance(.2): return self.bit_int_expression(a, b)
        unsigned = self.random.choice(["(unsigned)", "(unsigned long long)", "(unsigned long long)"])
        roll = self.random.random()
        if roll < .45: return f"({unsigned}({a}) {self.random.choice('+-*&|^')} {unsigned}({b}))"
        elif roll < .53: return f"((unsigned long long)({a}) {self.random.choice(['<<', '>>'])} (({b}) & 63))"
        elif roll < .58: return f"((long long)({a}) >> (({b}) & 63))"
        elif roll < .61: return f"((unsigned long long)({a}) >> {self.random.choice([0, 1, 31, 32, 33, 63])})"
        elif roll < .64: return f"((unsigned)({a}) {self.random.choice(['<<', '>>'])} (({b}) & 31))"
        elif roll < .74: return f"((long long)({a}) {self.random.choice(COMPARISONS)} (long long)({b}))"
        elif roll < .82: return f"({unsigned}({a}) {self.random.choice(COMPARISONS)} {unsigned}({b}))"
        elif roll < .86: return f"({unsigned}({a}) {self.random.choice('/%')} ({unsigned}({b}) | 1))"
        elif roll < .89: return f"((long long)({a}) {self.random.choice('/%')} ((long long)({b}) & 0xffffffffff | 1))"
        elif roll < .94: return f"(({a}) ? ({b}) : ({self.expression(depth - 1)}))"
        return f"(({self.random.choice(self.integers)})({a}))"

    def value(self, ctype, integer):
        """Returns a random expression of the type, built from the expressions returned by integer()."""
        if not ctype.startswith("struct"): return f"({ctype})({integer()})"
        same = [name for object_type, name in self.objects if object_type == ctype]
        if same and self.chance(.6): return self.random.choice(same)
        elif self.chance(.5): return f"array_{tag_of(ctype)}[({integer()}) & 3]"
        return f"make_{tag_of(ctype)}({integer()})"

    def call(self, integer):
        """Returns a call of a random function, and its result type."""
        index = self.random.randrange(len(self.functions))
        result, parameters, variadic = self.functions[index]
        return f"f{index}({', '.join(self.value(ctype, integer) for ctype in parameters + variadic)})", result

    def block(self, depth, count): return "{\n" + "".join(self.statement(depth) for _ in range(count)) + "}\n"

    def assignment(self): return f"{self.random.choice(self.variables)} = {self.expression(2)};\n"

    def call_statement(self):
        """Returns a call guarded by fuel, which bounds the recursion between the functions."""
        call, result = self.call(lambda: self.expression(1))
        if result.startswith("struct"): call = self.random.choice(self.integers_of(result, call))
        return f"if (fuel > 0) {{ --fuel; {self.random.choice(self.variables)} = {call}; }}\n"

    def record_statement(self):
        if not self.objects: return self.assignment()
        ctype, name = self.random.choice(self.objects)
        roll = self.random.random()
        if roll < .5: return f"{name} = {self.value(ctype, lambda: self.expression(1))};\n"
        elif roll < .7: return f"array_{tag_of(ctype)}[({self.atom()}) & 3] = {name};\n"
        return f"{self.random.choice(self.integers_of(ctype, name))} = {self.expression(2)};\n"

    def rotation(self):
        """Returns statements rotating the values of a few variables, or of all variables in groups."""
        size = self.random.randint(2, 6)
        moved = self.random.sample(self.variables, len(self.variables))
        if self.chance(.6): moved = moved[:size]
        text = ""
        for start in range(0, len(moved), size):
            group = moved[start:start + size]
            moves = "".join(f"{to} = {source}; " for to, source in zip(group, group[1:]))
            text += f"{{ long long first = {group[0]}; {moves}{group[-1]} = first; }}\n"
        return text

    def for_statement(self, depth):
        counter = f"i{len(self.loops)}"
        self.loops.append(counter)
        self.counters.append(counter)
        body = self.block(depth - 1, self.random.randint(1, 3))
        leave = f"if ({self.atom()}) {self.random.choice(['break', 'continue'])};\n" if self.chance(.3) else ""
        self.counters.remove(counter)
        ctype = self.random.choice(["int", "int", "long long", "unsigned char"])
        return (f"for ({ctype} {counter} = 0; {counter} < {self.random.randint(1, 5)}; ++{counter}) {{\n"
                f"{body}{leave}{self.rotation() if self.chance(.5) else ''}}}\n")

    def loop_with_two_entries(self, depth):
        count = f"i{len(self.loops)}"
        self.loops.append(count)
        return (f"{{\nint {count} = 0;\nif ({self.atom()}) goto middle_{count};\n"
                f"top_{count}:;\n{self.statement(depth - 1)}middle_{count}:;\n{self.statement(depth - 1)}"
                f"if (++{count} < {self.random.randint(1, 4)}) goto top_{count};\n}}\n")

    def switch_statement(self):
        base = self.random.choice([0, 0, 1, -3, 100, -2])
        ctype = self.random.choice(["int", "int", "long long", "signed char", "_BitInt(9)"])
        cases = "".join(f"case {base + index}: {self.random.choice(self.variables)} += {index * 37 + 1};"
                        f"{self.random.choice([' break;', ' break;', ''])}\n"
                        for index in range(self.random.randint(4, 11)) if self.chance(.9))
        return f"switch (({ctype})((({self.atom()}) & 15) + {base})) {{\n{cases}default: ++words[1];\n}}\n"

    def statement(self, depth):
        roll = self.random.random()
        if roll < .26: return self.assignment()
        elif roll < .34:
            return f"{self.random.choice(['words', 'doubles'])}[{self.random.randrange(8)}] = {self.expression(2)};\n"
        elif roll < .47: return self.call_statement()
        elif roll < .56: return self.record_statement()
        elif roll < .67: return self.switch_statement()
        elif depth == 0: return self.assignment()
        elif roll < .81:
            return f"if ({self.expression(1)}) {self.block(depth - 1, 2)}else {self.block(depth - 1, 1)}"
        elif roll < .95: return self.for_statement(depth)
        return self.loop_with_two_entries(depth)

    def prototype(self, index):
        result, parameters, variadic = self.functions[index]
        declarations = [f"{ctype} p{position}" for position, ctype in enumerate(parameters)] + ["..."] * bool(variadic)
        return f"{result} f{index}({', '.join(declarations) or 'void'})"

    def read_variadic(self, parameters, variadic):
        """Returns the declaration of a hash of the variadic arguments."""
        text = f"va_list list;\nva_start(list, p{len(parameters) - 1});\nunsigned long long hash = 0;\n"
        for ctype in variadic:
            text += f"{{ {ctype} argument = va_arg(list, {ctype}); "
            for integer in self.integers_of(ctype, "argument"): text += f"hash = hash * 31 + {integer}; "
            text += "}\n"
        return text + "va_end(list);\n"

    def function(self, index):
        result, parameters, variadic = self.functions[index]
        self.objects, self.variables = [], []
        for position, ctype in enumerate(parameters):
            if ctype.startswith("struct"): self.objects.append((ctype, f"p{position}"))
            else: self.variables.append(f"p{position}")
        self.counters, self.loops = [], []
        text = self.read_variadic(parameters, variadic) if variadic else ""
        if variadic: self.variables.append("hash")
        # The caller must align its copy of a record passed by reference, so mix any misalignment into the hash.
        for ctype, name in self.objects:
            if self.chance(.2): text += f"words[7] ^= (unsigned)((unsigned long)&{name} & (_Alignof({ctype}) - 1));\n"
        # Push later objects past the reach of a 12-bit offset from the stack pointer.
        if self.chance(.3):
            size = self.random.choice([700, 3000])
            text += f"volatile int padding[{size}];\npadding[{size - 1}] = 5;\nwords[4] ^= padding[{size - 1}];\n"
        # Sometimes gives every local one type, so that the copies of a rotation form a cycle.
        integers = self.random.choice([self.integers, self.integers, ["int"], ["long long"]])
        for variable in range(self.random.choice([2, 5, 9, 20, 34, 45])):
            value = self.expression(1) if self.variables and variable < 6 else f"doubles[{variable % 8}] + {variable}"
            text += f"{self.random.choice(integers)} v{variable} = {value};\n"
            self.variables.append(f"v{variable}")
        for variable in range(self.random.randint(0, 2)):
            ctype = self.record_type()
            text += f"{ctype} s{variable} = {self.value(ctype, self.atom)};\n"
            self.objects.append((ctype, f"s{variable}"))
        text += "".join(self.statement(2) for _ in range(self.random.randint(2, 7)))
        # Read every variable at the end to keep it live throughout the function.
        text += "".join(f"words[5] = words[5] * 31u + (unsigned){variable};\n" for variable in self.variables)
        return f"{self.prototype(index)} {{\n{text}return {self.value(result, lambda: self.expression(1))};\n}}\n"

    def declarations(self):
        text = "#include <stdarg.h>\nextern int words[8], fuel;\nextern long long doubles[8];\n"
        for index, (alignment, members) in enumerate(self.records):
            body = " ".join(f"{ctype} {name}{f'[{length}]' if length else ''};" for ctype, name, length in members)
            text += f"struct r{index} {{ {alignment}{body} }};\nextern struct r{index} array_r{index}[4];\n"
            text += f"struct r{index} make_r{index}(unsigned long long);\n"
        return text + "".join(f"{self.prototype(index)};\n" for index in range(len(self.functions)))

    def main(self):
        self.objects = []
        text = "int printf(const char *, ...);\nint words[8] = {1, -2, 3, 400, -50000, 6, 7, 0x7ffffff}, fuel;\n"
        text += "long long doubles[8] = {1, -2, 0x123456789, -0x7777777777, 5, 6, 7, 8};\nstatic unsigned hash = 17;\n"
        text += "static void mix(unsigned long long x) {\n"
        text += "hash = ((hash ^ (unsigned)x) * 16777619u ^ x >> 32) * 16777619u;\n}\n"
        for index in range(len(self.records)):
            ctype = f"struct r{index}"
            integers = self.integers_of(ctype, "x")
            text += f"{ctype} array_r{index}[4];\n{ctype} make_r{index}(unsigned long long seed) {{\n{ctype} x;\n"
            text += "".join(f"{integer} = seed;\nseed = seed * 0x5851f42d4c957f2d + 1;\n" for integer in integers)
            text += f"return x;\n}}\nstatic void mix_r{index}({ctype} x) {{\n"
            text += "".join(f"mix({integer});\n" for integer in integers) + "}\n"
        each_element = "for (int i = 0; i < 4; ++i)"
        text += "int main(void) {\n"
        for index in range(len(self.records)): text += f"{each_element} array_r{index}[i] = make_r{index}(i * 77);\n"
        for _ in range(20):
            call, result = self.call(self.constant)
            text += f"fuel = 6;\nmix{'_' + tag_of(result) if result.startswith('struct') else ''}({call});\n"
        text += "for (int i = 0; i < 8; ++i) { mix(words[i]); mix(doubles[i]); }\n"
        text += "".join(f"{each_element} mix_r{index}(array_r{index}[i]);\n" for index in range(len(self.records)))
        return text + 'printf("%u\\n", hash);\nreturn 0;\n}\n'

    def files(self):
        """Returns the text of each of FILES."""
        bodies = [self.function(index) for index in range(len(self.functions))]
        return [self.declarations() + text for text in ("".join(bodies[::2]), "".join(bodies[1::2]), self.main())]


class CommandFailed(Exception): pass


def run(command, directory):
    """Returns the standard output of a command, or raises CommandFailed."""
    name = pathlib.Path(command[-1 if command[0] == sys.executable else 0]).name
    try:
        ran = subprocess.run(command, cwd=directory, capture_output=True, text=True, errors="replace", timeout=TIMEOUT)
    except subprocess.TimeoutExpired: raise CommandFailed(f"{name} timed out") from None
    if ran.returncode == 0: return ran.stdout.strip()
    raise CommandFailed(f"{name} exited with {ran.returncode}: {(ran.stderr.strip() or '?').splitlines()[0]}")


def link_and_run(options, objects, directory):
    """Links the objects with cc, and returns the program's output under qemu-riscv32."""
    run([options.pepp_term, "cc", "-march=rv32i", "-o", "rv32", *objects], directory)
    return run([sys.executable, RUN_QEMU, "-march=rv32i", "rv32"], directory)


def expected_output(options, directory):
    """Returns the reference compiler's output. Without --host, also writes a .clang.o for each file."""
    if options.host:
        run([options.host_cc, "-O1", "-w", "-fwrapv", "-o", "host", *FILES], directory)
        return run([os.path.join(directory, "host")], directory)
    for name in FILES: run([options.clang, *CLANG_FLAGS, "-o", f"{name}.clang.o", name], directory)
    return link_and_run(options, [f"{name}.clang.o" for name in FILES], directory)


def check(options, seed):
    """Returns one line per failure of the seed's program. With -o, saves a failing program."""
    with tempfile.TemporaryDirectory() as scratch:
        for name, text in zip(FILES, Generator(seed).files()): pathlib.Path(scratch, name).write_text(text)
        try: expected = expected_output(options, scratch)
        except CommandFailed as error: return [f"seed {seed}: {error}"]
        splits = [("all", FILES)] if options.host else [("a.c", ["a.c"]), ("b.c", ["b.c"]), ("all", FILES)]
        failures = []
        for level in options.levels:
            for label, compiled in splits:
                try:
                    for name in compiled:
                        run([options.pepp_term, "cc", "-march=rv32i", f"-O{level}", "-c", "-o", f"{name}.pepp.o", name],
                            scratch)
                    objects = [f"{name}.{'pepp' if name in compiled else 'clang'}.o" for name in FILES]
                    actual = link_and_run(options, objects, scratch)
                    problem = None if actual == expected else f"expected '{expected}', got '{actual}'"
                except CommandFailed as error: problem = error
                if problem: failures.append(f"seed {seed} -O{level} {label}: {problem}")
        if failures and options.output:
            shutil.copytree(scratch, options.output / str(seed), dirs_exist_ok=True)
        return failures


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("pepp_term", type=os.path.abspath)
    parser.add_argument("first", type=int, help="first seed")
    parser.add_argument("last", type=int, help="seed after the last one tried")
    parser.add_argument("-O", dest="levels", type=int, action="append", choices=[0, 1, 2],
                        help="level of the files compiled by Pepp, repeatable (default: 0, 1 and 2)")
    parser.add_argument("-o", "--output", type=pathlib.Path, metavar="DIR",
                        help="save each failing program in DIR/SEED")
    parser.add_argument("-j", "--jobs", type=int, metavar="N", default=os.cpu_count(),
                        help="number of programs to run at once (default: the number of CPUs)")
    parser.add_argument("--clang", default="clang", help="Clang with the RISC-V target (default: %(default)s)")
    parser.add_argument("--host", action="store_true", help="compare with a compiler for the host instead of Clang")
    parser.add_argument("--host-cc", default="cc", help="C compiler used by --host (default: %(default)s)")
    options = parser.parse_args()
    options.levels = options.levels or [0, 1, 2]
    failed = 0
    with concurrent.futures.ThreadPoolExecutor(options.jobs) as pool:
        for failures in pool.map(lambda seed: check(options, seed), range(options.first, options.last)):
            for failure in failures: print(failure, flush=True)
            failed += bool(failures)
    print(f"{options.last - options.first} programs, {failed} failed")
    return failed != 0


if __name__ == "__main__":
    sys.exit(main())
