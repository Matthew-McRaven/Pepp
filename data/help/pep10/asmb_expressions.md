# Expressions

> **Applies to:** Asmb3, OS4, Asmb5

The assembler accepts arithmetic **expressions** written in the syntax of C, such as `vec+2` or `SIZE*2+1`.

An expression combines the following operands with the operators listed under Operator Precedence:

* **Integers** — Decimal integers (e.g., `10`) and hexadecimal integers (e.g., `0x1F`).
* **Character constants** — A single character in single quotes (e.g., `'A'`, `'\n'`, `'\x41'`).
* **Symbols** — Any symbol in your program. A symbol starts with a letter, `_`, or `$` and may continue with letters, digits, `_`, `$`, or `.`. Letters include accented letters and letters of other alphabets (e.g., `é`, `π`).
* **Location counter** — The character `.`, which stands for the address of the current statement.

## Constant and Non-Constant Expressions

A **constant expression** has a value that does not depend on the memory addresses of the program.
A constant expression is one of the following:
* An integer or character.
* A symbol defined with the `.EQUATE` pseudo-op.
* An operator whose operands are themselves constant expressions.

Any other symbol is **non-constant**, and expressions containing such symbols are **non-constant expressions**.

## Where You Can Use Expressions

An instruction operand may be any constant expression, or a non-constant expression of the form described under Non-Constant Operands.

The `.EQUATE`, `.BLOCK`, and `.ALIGN` pseudo-ops require constant expressions.
A `.EQUATE` defines a constant, so its value cannot depend on where the program is in memory.
A `.BLOCK` or `.ALIGN` reserves bytes, so a non-constant argument would make its size vary with its own location in memory.
The argument of `.ALIGN` must be a power of two from 1 to 32768.

An instruction operand may use an equate defined on a later line.
However, a `.EQUATE` may only use equates defined before it.

## Non-Constant Operands

After the assembler combines the constant parts of a non-constant operand, the operand must have one of the following forms:

* `symbol`
* `symbol + constant`
* `symbol - constant`
* `constant + symbol`

For example, `1 + vec - SIZE*3` is valid when `SIZE` is an equate, because it combines to `constant + symbol`.
Each operand in the following program assembles correctly.

```
SIZE:    .EQUATE 4           ;Bytes in vec
         LDWA    SIZE*2+1,i  ;Constant 9
         LDWA    vec,d       ;symbol
         LDWA    vec+2,d     ;symbol + constant
         LDWA    vec+SIZE-2,d ;Combines to symbol + 2
         LDWA    vec-1,d     ;symbol - constant
         RET
vec:     .BLOCK  8
tail:    .BLOCK  2
```

If an operand does not have one of these forms, the assembler reports the error *Operands referencing symbols must be of the form symbol [+ constant]*.
Each operand in the following table produces this error:

| **Operand** | **Reason** |
|-------------|------------|
| `vec+tail` | It contains two non-constant symbols. |
| `tail-vec` | It contains two non-constant symbols, even though both are in the same program. |
| `8-vec` | It subtracts the symbol. |
| `(vec+1)*2` | It multiplies the symbol. |

## Operator Precedence

The following table lists the operators from highest to lowest precedence.
Operators in the same row group according to their associativity.

| **Precedence** | **Operators** | **Description** | **Associativity** |
|----------------|---------------|-----------------|-------------------|
| 1 (highest) | `( )` | Grouping | |
| 2 | `+` `-` `~` `!` | Unary plus, negation, bitwise NOT, logical NOT | Right to left |
| 3 | `*` `/` `%` | Multiplication, division, remainder | Left to right |
| 4 | `+` `-` | Addition, subtraction | Left to right |
| 5 | `<<` `>>` | Shift left, shift right | Left to right |
| 6 | `<` `<=` `>` `>=` | Relational | Left to right |
| 7 | `==` `!=` | Equality | Left to right |
| 8 | `&` | Bitwise AND | Left to right |
| 9 | `^` | Bitwise XOR | Left to right |
| 10 | `\|` | Bitwise OR | Left to right |
| 11 | `&&` | Logical AND | Left to right |
| 12 (lowest) | `\|\|` | Logical OR | Left to right |

The precedence of each operator is the same as in C, so `&`, `^`, and `|` bind more loosely than `==`.
For example, write `(x & 1) == 0`, because `x & 1 == 0` means `x & (1 == 0)`.

## Evaluating Expressions

The assembler evaluates expressions as C would on a computer whose `int` is 16 bits, and arithmetic wraps around when it overflows.
The relational, equality, and logical operators produce 1 for true and 0 for false.
The `&&` and `||` operators short-circuit.

Integer and character constants do not have a sign of their own.
Division, remainder, right shift, and the relational operators take the sign of the other operand, and treat both operands as unsigned when neither has a sign.
Unary `-` always produces a signed value.
For example, `0xFFFE >> 1` is `0x7FFF`, but `-2 >> 1` is `-1`.

The assembler reports an error if an expression divides by zero, takes a remainder by zero, or shifts by 16+ bits.

## Differences from C

* **Operators** — There are no assignment operators, and no `++`, `--`, `?:`, comma operator, casts, `sizeof`, or pointer operators (unary `*` and `&`).
* **Integers** — Integers are decimal or hexadecimal only, so `010` is ten, not eight.
  There are no binary or floating-point constants, and no suffixes such as `10u`.
* **Strings** — String constants are not expressions.
  They appear only as the argument of `.ASCII` and `.SECTION`.
* **Types** — Integer and character constants do not have the type `int`, as described under Evaluating Expressions.

See also: [Macros](slug://p10/asmb/macros).
