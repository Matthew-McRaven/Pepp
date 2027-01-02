# Implementation-Defined Behavior in C

> **Applies to:** `cc`, for Pep/10 and RV32

The C standard leaves some choices to each compiler and requires a document that defines them (4).
This page is that document for `cc`.
A number in parentheses is a section of C23.
A heading with a number such as J.3.1 follows that section of Annex J.

## Scope

`cc` is a **freestanding implementation**, so it provides only part of the standard library (4).
The macro `__STDC_HOSTED__` is 0.

`cc` compiles to machine code for two targets, except for the features listed under Known Gaps:

* **Pep/10** — A program runs on the Pep/10 operating system.
* **RV32** — A program uses the base instruction set RV32I of RISC-V, and runs on Linux.

The default standard is C23 with GNU keywords (`-std=gnu23`).

## Translation (J.3.1)

* **Diagnostics** — A diagnostic has the form `file:line:column: error: message`, with `warning` for a warning (5.1.1.3).
  An error about a limit or a known gap may name only the file.
  A program that breaks a constraint or a syntax rule gets an error, except in the cases below and under Known Gaps.
* **White space** — Each sequence of white-space characters other than new-line becomes one space (5.1.1.2).

The following violations get a warning, as in GCC:

* A second definition of a macro that differs from the first (6.10.4).
  The later definition takes effect.
* An unknown attribute without a prefix, and a standard attribute in the wrong place (6.7.12).
  `cc` ignores both.
* The use of a `static` function without a definition in the file (6.9).
  The linker looks for the function in the other files.
* The use of an identifier with internal linkage in an inline definition (6.7.4).
* `__VA_ARGS__` or `__VA_OPT__` outside the replacement list of a macro with variable arguments (6.10.4).
* Overflow in `#if` (6.10.1, 6.6).

The following violations get a warning under `-std=c23` and other strict modes, and no diagnostic under `-std=gnu23` and other GNU modes:

* A macro parameter such as `a...`, which names the variable arguments (6.10).
* A form feed or a vertical tab in a directive (6.10).
* A variable in a part of an integer constant expression that is not evaluated, such as `x` in `case 1 ? 2 : x:` (6.6).
  Such a variable is an error in a null pointer constant, in `alignas`, in the width of a `_BitInt`, and in the initializer of a `constexpr` integer.

The following violations get no diagnostic:

* The escape sequences and the `0o` constants listed under Extensions (6.4.4.1, 6.4.4.4).
* A variable in a part of an array size that is not evaluated, such as `x` in `static int a[1 ? 2 : x]` (6.7.6.2).
  The array is not a variable length array.
* A universal character name for a character below U+00A0 other than `$`, `@`, and `` ` ``, in a string literal or a character constant, such as `'\u0041'`, or in an identifier that preprocessing removes, stringizes, or leaves in a `#pragma` (6.4.3).
* `__has_include`, `__has_embed`, or `__has_c_attribute` outside a preprocessing directive (6.10.1).
* A file without any declaration (6.9).

## Environment (J.3.2)

* **Source files** — Source files are encoded in UTF-8 (5.1.1.2).
  LF, CR, and CR LF each end a line.
  `cc` ignores a byte-order mark at the start of a file.
* **Startup** — On Pep/10, startup code calls `main` with an `argc` of 1 and an `argv[0]` that points to an empty string (5.1.2.1).
  On RV32, Linux passes `argc` and `argv` to the program.
  `main` may have other parameters or another result type, which `cc` does not check.
* **Termination** — The operating system receives the result of `main` or the argument of `exit`.
  On RV32, Linux keeps only its low 8 bits, so a result of 256 gives status 0.
  `abort` ends the program with status 134, which is 128 plus the number of the signal `SIGABRT` on Linux.
  If the result type of `main` is `void`, the status is unspecified.
* **Static storage** — Objects with static storage duration hold their initial values when the program is loaded (5.1.2).
* **Interactive devices** — `stdout` and `stderr` write each character directly, without a buffer (5.1.2.3).
  On Pep/10, both write to the terminal.
  On RV32, they write to the standard output and standard error of Linux.
* **Threads** — A program has one thread (5.1.2.4).
* **Signals and environment** — There is no `<signal.h>`, no `getenv`, and no `system`.
  On RV32, Linux may still stop a program with a signal, such as a segmentation fault.

## Identifiers (J.3.3)

* **Characters** — An identifier starts with `_`, `$`, or a character with the Unicode property `XID_Start` (6.4.2.1).
  It continues with `$` or characters with the property `XID_Continue`.
  A character may be written in UTF-8 or, from U+00A0 on, as a universal character name (6.4.3).
* **Normalization** — `cc` does not check that identifiers are in Normalization Form C.
  Two spellings of `é`, as one character and as `e` with a combining accent, are different identifiers.
* **Length** — Every character of an identifier is significant (5.2.4.1).

## Characters (J.3.4)

* **Bytes** — A byte has 8 bits (3.6).
* **Execution character set** — Characters and strings are encoded in UTF-8 (5.2.1).
  Escape sequences such as `\n` have their ASCII values (5.2.2).
  An unknown escape sequence, such as `\q`, is an error (6.4.4.4).
* **Plain `char`** — `char` is unsigned on both targets (6.2.5).
  On Pep/10, loading an unsigned byte takes fewer instructions than loading a signed one.
  Write `signed char` for a byte that can be negative.
* **Several characters in a constant** — The first character is the most significant byte, so `'ab'` is `0x6162` (6.4.4.4).
  A constant holds at most as many characters as `int` has bytes, which is 2 on Pep/10 and 4 on RV32.
* **Characters outside ASCII** — `'é'` and `'\u00e9'` are errors, because the character takes more than one byte.
  `'\xE9'` is valid.
* **Wide characters** — `wchar_t` and `char32_t` hold UTF-32, and `char16_t` holds UTF-16 (6.2.9, 6.4.5).
  A wide constant holds one character, so `L'ab'` is an error.
* **Invalid UTF-8** — A string without a prefix or with `u8` keeps bytes that are not valid UTF-8, and any other string rejects them.

## Integers (J.3.5)

* **Extended integer types** — There are none (6.2.5).
* **Conversion to a signed type** — A value out of range wraps around, so `(signed char)200` is -56 (6.3.1.3).
* **Bitwise operators** — `&`, `|`, `^`, and `~` operate on the two's complement bits (6.5).
  `>>` keeps the sign of a negative operand, so `-8 >> 1` is -4 (6.5.7).
* **Large decimal constants** — A decimal constant without a `u` suffix is an error if it does not fit `long long` (6.4.4.1).

## Floating-Point (J.3.6)

Neither target can execute floating-point operations, as listed under Known Gaps.
`cc` only evaluates floating-point constants.

* **Formats** — `float` is IEEE 754 binary32, and `double` and `long double` are binary64 (5.2.4.2.2).
  There are no decimal floating types.
* **Rounding** — Constants and conversions round to the nearest value (6.4.4.2, 6.3.1.5).
  A constant too large for its type is an error, and one too small becomes a subnormal number or zero.
* **Contraction** — `cc` never combines floating-point operations (6.5).
* **NaN** — Every NaN has the same bits, those of a positive quiet NaN.

## Arrays and Pointers (J.3.7)

* **Pointer to integer** — A pointer converts like an unsigned integer of the same size, so a wider integer type gets leading zeros (6.3.2.3).
  GCC extends the sign instead.
* **Integer to pointer** — An integer extends by its own sign or truncates to the size of a pointer (6.3.2.3).
* **Null pointer** — All bits of a null pointer are 0.
* **Constant addresses** — A pointer converted from an integer constant may point to any object, including a local one whose address the program has stored or passed.
* **Difference of pointers** — `ptrdiff_t` is `int` (6.5.6).
  The difference of two pointers may not fit, and is then undefined, if the array has more than 32,767 bytes on Pep/10 or 2,147,483,647 on RV32.

## Hints (J.3.8)

* **`register`** — `cc` ignores it, except that taking the address of the object is an error (6.7.1).
* **`inline`** — `cc` ignores it when choosing which calls to inline (6.7.4).
  From `-O1`, it inlines small functions and `static` functions that are called once, except those with the GNU attribute `noinline`.
* **Inline definitions** — A call to a function with an inline definition uses that definition if `cc` inlines the call, and otherwise the external definition (6.7.4).

## Structures, Unions, Enumerations, and Bit-Fields (J.3.9)

* **Sign of a bit-field** — A bit-field of type `int` is signed (6.7.2.1).
* **Types of a bit-field** — A bit-field may have any integer or enumerated type.
  One of type `long` or `long long` that is no wider than `int` promotes to `int`, as in GCC (6.3.1.1).
* **Placement of bit-fields** — Both targets follow the RISC-V ABI.
  Without `#pragma pack`, a bit-field that would cross a boundary of its type moves to that boundary.
  The first bit-field has the most significant bits on Pep/10 and the least significant bits on RV32.
* **Alignment of members** — Without `alignas` or `#pragma pack`, each member has the alignment of its type, given in the table under Architecture.
* **Type of an enumeration** — An enumeration without a fixed underlying type is compatible with the first of `int`, `long`, and `long long` that is wide enough, or its unsigned type if no value is negative (6.7.2.2).

## Qualifiers (J.3.10)

Each read or write of a `volatile` object is one access, which `cc` never removes, repeats, or merges with another (6.7.3).
An object larger than a word takes several instructions, in an order that depends on its type:

* **Integers** — A `long` or `long long` starts with the least significant word, which has the highest address on Pep/10 and the lowest address on RV32.
* **Structures, unions, and arrays** — A read or write of the whole object starts at the lowest address on both targets.
  It accesses each byte once, including padding.
  Each access has as many bytes as the alignment of the type, but at most a word, which is 2 bytes on Pep/10 and 4 bytes on RV32.
  For example, both targets read a structure of two `char` members and a `short` as two accesses of 2 bytes.
* **Members** — A read or write of a member accesses only that member.
  Access a structure member by member if it maps device registers of different sizes.

An assignment such as `x = v = y` does not read `v` after writing it (6.5.16).
`cc` writes a `volatile` object once to initialize it.
These rules do not apply to a copy of a structure that is not `volatile`, even if one of its members is.

A read or write of a bit-field, `volatile` or not, accesses only the bytes that hold its bits.
Before a write, `cc` reads those bytes unless the bit-field fills them.
If the number of bytes is not a power of two, `cc` makes two accesses instead of one (e.g., of 2 bytes and 1 byte for 3 bytes).
On RV32, either access may be unaligned.
Declare a device register that accepts only whole-word accesses as a plain `unsigned` member.

## Preprocessing Directives (J.3.11)

* **Header search** — `cc` searches for a name in quotes first in the directory of the including file, then in the directories of `-iquote`, `-I`, and `-isystem`, and last among the standard headers (6.10.2).
  For a name in angle brackets, it skips the directory of the including file and those of `-iquote`.
  File names are case-sensitive if the file system of the host is.
* **Header names from macros** — `cc` joins the tokens between `<` and `>`, with one space where white space separated two tokens (6.10.2).
* **Nesting** — `#include` nests at most 200 levels (6.10.2).
* **`#embed`** — `cc` searches for the resource as for a header.
  The width of a resource is 8 times its size in bytes (6.10.3.1).
* **Character constants in `#if`** — A constant has the same value as in an expression (6.10.1).
* **`#` operator** — `#` adds a `\` before a universal character name inside a string or character constant (6.10.4.2).
* **`__DATE__` and `__TIME__`** — They are always `"Jan  1 1970"` and `"00:00:00"`, so that compiling the same program twice gives the same output (6.10.9.1).
* **Pragmas** — Without a warning, `cc` ignores every pragma except the following, including the `STDC` pragmas (6.10.7):
  * `#pragma once` includes the file only once.
  * `#pragma pack` limits the alignment of members to 1, 2, 4, 8, or 16 bytes.
    0 or no number removes the limit, and `push` and `pop` save and restore it.
* **Header names in pragmas** — `cc` recognizes no header names in a pragma, so a `//` between `<` and `>` starts a comment.

## Library Functions (J.3.12)

The library has the following functions beyond those required of a freestanding implementation:

| **Header** | **Functions** |
|------------|---------------|
| `<assert.h>` | `assert` |
| `<ctype.h>` | `isdigit`, `isprint` |
| `<stdio.h>` | `printf`, `fprintf`, `sprintf`, `snprintf`, `vprintf`, `vfprintf`, `vsnprintf`, `puts` |
| `<stdlib.h>` | `abort`, `abs`, `atoi`, `calloc`, `exit`, `free`, `malloc` |

`<stdlib.h>` also has `memalignment`.
`<string.h>` has `memccpy`, `memchr`, `memcmp`, `memcpy`, `memmove`, `memset`, `memset_explicit`, `strcat`, `strchr`, `strcmp`, `strcpy`, `strcspn`, `strlen`, `strncat`, `strncmp`, `strncpy`, `strpbrk`, `strrchr`, `strspn`, `strstr`, and `strtok`.

* **`NULL`** — `NULL` is `((void *)0)` (7.21).
* **`unreachable`** — A program that reaches a call of `unreachable` calls `abort` (7.21.1).
* **`<stdbit.h>`** — The type-generic macros accept `unsigned _BitInt(N)` only if N is 8, 16, 32, or 64 (7.18).
  Where the draft N3088 differs from the published standard, the functions have the names and return types of the latter, such as `unsigned int stdc_leading_zeros_uc(unsigned char)`.
* **`assert`** — A failed assertion prints `Assertion failed: expression, function name, file name, line number.` and calls `abort` (7.2.1.1).
* **`printf`** — The conversions are `%d`, `%i`, `%u`, `%o`, `%x`, `%c`, `%s`, and `%p` (7.23.6.1).
  The integer conversions accept the length modifiers `hh` and `l`, and `%o` and `%x` accept the flag `#`.
  `printf` calls `abort` for any other conversion or modifier, including `%%`, a field width, and a precision.
* **`%p`** — A pointer prints as `0x` and lowercase hexadecimal digits, and a null pointer as `0`.
* **`malloc`** — `malloc` and `calloc` share 1,024 bytes, which `free` does not make available again (7.24.3).
  A request for 0 bytes returns a pointer different from every other pointer.
* **`abort` and `exit`** — No output is buffered, so there is nothing to flush (7.24.4).

The other items of J.3.12 appear under Environment, or concern functions that `cc` does not have.

## Architecture (J.3.13)

The following table gives the size and alignment of each type in bytes (6.2.6.1, 6.2.8):

| **Type** | **Pep/10** | **RV32** |
|----------|------------|----------|
| `bool`, `char` | 1, 1 | 1, 1 |
| `short` | 2, 2 | 2, 2 |
| `int`, pointers | 2, 2 | 4, 4 |
| `long` | 4, 2 | 4, 4 |
| `long long` | 8, 2 | 8, 8 |
| `float` | 4, 2 | 4, 4 |
| `double`, `long double` | 8, 2 | 8, 8 |

On Pep/10, `int` is one word, and no type needs an alignment of more than a word.
On RV32, the types are those of the RISC-V ABI, except that the ABI's `long double` has 16 bytes.
The alignment of `max_align_t` is 2 on Pep/10, and 16 on RV32 to match the ABI.

* **`size_t`** — `size_t` is `unsigned int` on both targets (7.21).
* **`wchar_t`** — `wchar_t` is `long` on Pep/10 and `int` on RV32, so that it can hold every Unicode character.
* **Integers** — Both targets store integers in two's complement, Pep/10 in big-endian order and RV32 in little-endian order (6.2.6).
* **`_BitInt`** — The size of `_BitInt(N)` is N/8 bytes, rounded up to a power of two, so `_BitInt(33)` has 8 bytes.
  Its alignment equals its size, but is at most 2 on Pep/10.
  Its unused bits repeat the sign bit, or are zero for an `unsigned _BitInt` (6.2.6.2).
* **Extended alignments** — `alignas` accepts an alignment up to 32,768 on Pep/10 and 268,435,456 on RV32, for every object (6.2.8).

## Locale (J.4)

The only locale is `"C"`, and there is no `<locale.h>`.
`isdigit` and `isprint` recognize ASCII characters only.

## Unspecified Behavior (J.1)

The standard does not require a compiler to document the following choices.
A portable program does not depend on them.

* **Calls** — `cc` evaluates the function first, then the arguments from left to right (6.5.2.2).
  It copies a structure argument only after evaluating every argument, so a later argument may still change the structure.
* **Strings** — Equal string literals in one source file share one array (6.4.5).
  Writing to a string literal stops the program, with a memory access error on Pep/10 and a segmentation fault on RV32.

## Undefined Behavior (J.2)

`cc` defines the behavior of the following programs, although the standard does not:

* **Signed overflow** — `+`, `-`, and `*` wrap around, so `-fwrapv` is always in effect at run time (6.5).
* **Division by zero** — The quotient is 0 and the remainder is the dividend (6.5.5).
* **Division of the least value by -1** — The quotient is the least value, and the remainder is 0 (6.5.5).
* **Pointers to different objects** — `<` and `-` work on the addresses (6.5.6, 6.5.8).
* **Access through another type** — `cc` never assumes that pointers of different types, or `restrict` pointers, refer to different objects (6.5, 6.7.3.1).
* **Endless loops** — `cc` never assumes that a loop ends (6.8.5).
* **`alignas` on some declarations** — If only some declarations of an object have an `alignas`, the strictest one applies (6.7.5).
* **Directives in macro arguments** — As in GCC, a directive between the parentheses of a macro call takes effect (6.10.4).

`cc` rejects or reports the following programs:

* **Constant expressions** — Overflow, division by zero, a left shift of a negative value, and a shift by at least the width of the type are errors in a constant expression outside `#if` (6.6).
* **`#if` arithmetic** — A shift count out of range in `#if` gets a warning (6.10.1).
* **Structures** — A structure without a named member is an error (6.7.2.1).
* **`auto`** — A declaration that infers its type and declares anything but one plain identifier is an error (6.7.9).
* **`va_arg`** — An array type is an error, and a type that the call promotes, such as `char`, gets a warning (7.16.1.1).
* **Characters** — A character that cannot start a token is an error, unless preprocessing removes it (6.4).
* **Linkage** — An identifier with both internal and external linkage is an error (6.2.2).
* **Reserved macros** — `cc` warns if a program defines or undefines a macro such as `__LINE__`, `__STDC__`, or `__has_include` (6.10.9).
  Defining or undefining `defined` is an error.

The behavior of the following programs stays undefined, and may change with the optimization level:

* **Shift count** — A shift by a negative count, or by at least the width of the promoted left operand (6.5.7).
* **Uninitialized objects** — Two reads of an uninitialized object may give different values (6.7.10).
  `cc` does not warn about them.
* **Null pointers** — On Pep/10, a null pointer points to the start of the program, and an access through it does not stop the program (6.5.3.2).
  On RV32, the access stops the program with a segmentation fault.
* **Lifetime** — An access to an object after its block or function ended (6.2.4).
* **`const` objects** — A write to a `const` object through a cast.
  If the object has static storage duration, the write stops the program (6.7.3).
* **Missing `return`** — The use of the result of a function that ended without a `return` (6.9.1).
  `cc` warns about such a function.
* **`_Noreturn`** — A return from a function declared with `_Noreturn` or `noreturn`, for which `cc` gives no warning (6.7.4).
* **Incompatible calls** — A call through a pointer to a function of another type (6.5.2.2).
* **`offsetof`** — An array index out of range (7.21).

`cc` never moves a division, or a shift by a variable count, to a path where the program does not execute it.

## Limits

* **Nesting** — At most 256 parentheses, brackets, and braces together may be open at once (5.2.4.1).
* **`case` labels** — A statement may have at most 1,023 `case` labels directly before it.
* **`_BitInt`** — A `_BitInt` has at most 64 bits (5.2.4.2.1).
* **Objects** — An object may have at most 65,535 bytes on Pep/10 and 4,294,967,295 on RV32.
* **Functions** — The local variables of a function take at most 65,535 bytes on Pep/10, and less than 2 GiB on RV32.
  On RV32, a function spills at most 1,024 bytes of values from registers to the stack.
  A jump within a function reaches at most 1 MiB on RV32, so a larger function may not link.
* **Calls** — On RV32, a call passes at most 1,024 bytes of arguments on the stack, after the first 32 bytes in registers.
  This is enough for 263 arguments of type `int`.

`cc` sets no other limit on identifiers, members, parameters, or macros.

## Declined Features

`cc` does not support the following optional features of C23 (6.10.9.3):

* **Complex numbers** — `__STDC_NO_COMPLEX__` is 1.
* **Atomics** — `__STDC_NO_ATOMICS__` is 1.
* **Threads** — `__STDC_NO_THREADS__` is 1.
* **Variable length arrays** — `__STDC_NO_VLA__` is 1.
  An object cannot be a variable length array, but a parameter or a `typedef` may use a variable length.
* **Decimal floating types** — `_Decimal32`, `_Decimal64`, and `_Decimal128` are keywords without a use.

## Extensions

The following extensions have an effect:

* **Identifiers and constants** — `$` in identifiers, `\e` for the escape character, and `\x{1b}`, `\o{33}`, and `\u{1b}`.
  `cc` accepts `0b` and `0o` constants under every `-std`.
* **Keywords** — `__typeof__`, `__inline__`, `__restrict__`, and the other names of this form, and `__FUNCTION__`.
* **Directives** — `#include_next`, `#pragma once`, `#pragma pack`, and the line markers of GCC.
* **Macros** — `__COUNTER__`, `__BASE_FILE__`, `__INCLUDE_LEVEL__`, `__has_include_next`, `__has_builtin`, and `__has_attribute`.
  A parameter such as `a...` names the variable arguments.
  `, ## __VA_ARGS__` removes the comma if there are no variable arguments, except in strict modes for a macro whose only parameter is `...`.
* **Pointers** — A function pointer converts to an object pointer and back (6.5.4).
* **Constant expressions** — The difference of two addresses in one object is a constant (6.6).
* **Attributes** — `deprecated`, `fallthrough`, `noinline`, `noreturn`, and `warn_unused_result` work as GNU attributes too.
* **Later features** — `cc` accepts attributes in `[[ ]]`, `_Generic`, and declarations after statements under an earlier `-std` without a warning.

The following have no effect:

* **Attributes** — `cc` accepts the GNU attributes that do not change the result of a program, such as `always_inline`, `pure`, and `unused`.
  It warns about names that it does not know.
* **Options** — `cc` accepts options that describe what it always does, such as `-ffreestanding`, `-fwrapv`, and `-fno-strict-aliasing`.
  It ignores the names of warnings after `-W`, except for `error`.

The following extensions of GCC and forms of earlier standards are errors:

* GNU attributes that change the result of a program, such as `aligned`, `packed`, `section`, and `weak`.
* `asm`, `__auto_type`, `__extension__`, and `__label__`.
* Statement expressions, nested functions, and the addresses of labels.
* Ranges in `case` labels and in designators.
* `?:` without its second operand, and arithmetic on `void *`.
* Arrays of length 0, and initializers for a flexible array member.
* `alignof` with an expression.
* Function definitions with a list of identifiers, and other forms that C23 removed, under every `-std`.

## Known Gaps

`cc` does not yet support the following parts of C23:

* **Floating-point** — Floating-point parameters, results, initializers, and operations do not compile for either target.
* **`thread_local`** — An object declared with `thread_local` does not compile (6.7.1).
* **Initializers** — A designator cannot change part of a structure that an earlier expression initialized (6.7.10).
* **Calls without a prototype** — Under an earlier `-std`, a function declared with `()` cannot be called unless it is also defined or declared with a prototype.
* **Headers** — `<float.h>` is missing (4).
* **Searches in `const` strings** — `memchr`, `strchr`, `strpbrk`, `strrchr`, and `strstr` always return a pointer without `const`, so `char *p = strchr(s, 'a')` gets no diagnostic if `s` points to `const` characters (7.26.5).
* **Reserved names** — On Pep/10, an object or function with external linkage cannot use the name `charIn`, `charOut`, `pwrOff`, `DECI`, `DECO`, `HEXO`, `STRO`, or `SNOP`, because the operating system defines these names (4).
