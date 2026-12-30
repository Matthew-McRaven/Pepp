# IL text form

## Example

```
define internal @f(%c: s8, ...) -> i16 attributes {noinline, section = ".text.f", section_flags = "rx"} {
^start:
  %x = alloc 8 {align = 2, loc = ["f.c", 3, 5]} : (i16) -> i16
  %x.1 = load.s8 %x : (i16) -> i16
  %less = cmp.slt %x.1, undef : (i16, i16) -> i16
  %0 = copy 0.1 : (f64) -> f64
  store -3, @a+2 : (i16, i16) -> ()
  blit %x, @a {size = 12} : (i16, i16) -> ()
  %r = call @"g-1"(%c, 2) : (s8, i16, ...) -> i16
  jump ^loop(%r)

^loop(%i: i16):
  brif %less, ^loop(%i), ^done

^done:
  ret %r
}
```

## Grammar

Whitespace, newlines included, only separates tokens. A comment runs from `;` to the end of its line.

Name characters are ASCII letters, digits, `$`, `.` and `_`. A value, block or type name may also hold non-ASCII UTF-8.

```
// Tokens
digit           ::= [0-9]
hex_digit       ::= [0-9a-f]
letter          ::= [a-zA-Z]
// MLIR's id-punct (LangRef "Identifiers and keywords") without `-`, which starts a symbol's offset (e.g., `@a-4`).
id-punct        ::= [$._]
non-ascii       ::= [\x80-\xff]                        // a byte of a UTF-8 sequence
bare-id         ::= (letter | `_`) (letter | digit | id-punct)*
suffix-id       ::= (letter | digit | id-punct | non-ascii)+
value-id        ::= `%` suffix-id
caret-id        ::= `^` suffix-id
type-alias      ::= `!` suffix-id
symbol-ref-id   ::= `@` ((letter | digit | id-punct)+ | string-literal)
// A dollar-id `$stack.N` is the function's stack slot N, counting from 0. Every other dollar-id is a register, given by
// its ABI or architectural name (e.g., `$a0` or `$x10`).
dollar-id       ::= `$` (letter | digit | id-punct)+
decimal-literal ::= digit+
integer-literal ::= `-`? decimal-literal
exponent        ::= `e` (`+` | `-`) decimal-literal
float-literal   ::= `-`? ( decimal-literal (`.` decimal-literal exponent? | exponent)
                         | `Inf` | `NaN` (`:0x` payload)? | `sNaN:0x` payload )
payload         ::= [1-9a-f] hex_digit*
string-literal  ::= `"` ([^"\\\x00-\x1f\x7f] | escape)* `"`
hex-byte        ::= hex_digit hex_digit
escape          ::= `\` ([nrt"\\] | `x` hex-byte | `u` hex-byte hex-byte | `U` hex-byte hex-byte hex-byte hex-byte)

// Below, each quoted word is a keyword, except a data type (e.g., i8), `call` and the terminators (e.g., ret). A
// bare-id may be a keyword.

// Module and function. Give target a name accepted by find_data_layout(). Declare or define each symbol once. Give form
// `ssa`, `non_strict_ssa`, `out_of_ssa`, `machine_ssa` or `no_vregs`, or omit the line for non-SSA IL. In `ssa`,
// `non_strict_ssa` and `machine_ssa` form, each used temporary has one definition. In `ssa` and `machine_ssa` form,
// that definition dominates every use. In `out_of_ssa` form and non-SSA IL, a temporary may have several. In
// `out_of_ssa` form, only the entry block has parameters and `alloc`s, and each `alloc` has a non-negative constant
// size. Form `no_vregs` has no temporaries and no block parameters.
//
// `machine_ssa` and `no_vregs` are the machine forms, and only they accept a dollar-id or an offset after a value-id.
// A function in a machine form receives its arguments in registers, so its `define` line lists types without names.
module          ::= target? form? (type-def | declare | data-def | function)*
target          ::= `target` bare-id
form            ::= `form` bare-id
declare         ::= `declare` symbol-ref-id `(` type-list? `)` (`->` result-type)?
type-list       ::= abi-param (`,` abi-param)* (`,` `...`)? | `...`
function        ::= `define` linkage? symbol-ref-id `(` (param-list | type-list)? `)` (`->` result-type)?
                    (`attributes` dictionary-attribute)? `{` entry-block block* `}`
linkage         ::= `internal` | `common` | `available_externally`
param-list      ::= param (`,` param)* (`,` `...`)? | `...`
param           ::= value-id `:` abi-param
// With byval, the data-type must be the signless integer type as wide as a pointer (i16 on pep10). A type-alias
// result-type also has that data-type. With byval, the argument is the address of the bytes, and the callee receives
// the address of its own copy, so a write through it never reaches the caller's object. A type-alias result is returned
// as the address of the bytes, and the caller receives the address of its own copy. That copy lasts until the same
// `call` instruction runs again or the caller returns. If an s or u data-type is narrower than its value class, the
// caller sign- or zero-extends the argument to the class, and the callee the result.
abi-param       ::= data-type dictionary-attribute?
result-type     ::= data-type | type-alias
value-class     ::= `i16` | `i32` | `i64` | `f32` | `f64`
// `s` is a signed integer, `u` is unsigned, and `i` is signless.
data-type       ::= [isu] (`8` | `16` | `32` | `64`) | `f32` | `f64`

// Aggregate types. Define each type once, before its first use. A `[1 x T]` field reads as a `T` field.
type-def        ::= type-alias `=` `{` field (`,` field)* `}` dictionary-attribute?
field           ::= element-type | `[` decimal-literal `x` element-type `]`
element-type    ::= `i8` | `i16` | `i32` | `i64` | `f32` | `f64` | type-alias

// Data. An integer literal of an integer data-type must fit its signed or unsigned range. A string must be as long as
// the decimal-literal before `x`. A symbol's address in a data-item needs a signless integer type as wide as a pointer.
data-def        ::= symbol-ref-id `=` linkage? (`global` | `constant`) `<{` data-item (`,` data-item)* `}>`
                    dictionary-attribute?
data-item       ::= data-type constant
                  | `[` decimal-literal `x` `i8` `]` (`zeroinitializer` | `c` string-literal)

// Attributes. section_flags takes only the letters r, w, x and z, and requires section in the same dictionary. An
// `alloc` requires align, and a `blit` requires size. The align of a blit is 1 if omitted, and counts as 8 if larger.
dictionary-attribute ::= `{` attribute-entry (`,` attribute-entry)* `}`
attribute-entry ::= bare-id (`=` attribute-value)?
attribute-value ::= integer-literal | string-literal | type-alias | bare-id
                  | `[` attribute-value (`,` attribute-value)* `]`
//   Key            Value                                                   Accepted by
//   align          a power of two below 2^32                               type-def, data-def, alloc, blit
//   byval          type-alias                                              abi-param
//   loc            [string-literal, line, column], line and column from 1  every instruction and terminator
//   noinline       none                                                    function
//   section        string-literal                                          function, data-def
//   section_flags  string-literal                                          function, data-def
//   size           a positive integer below 2^22                           blit
//   stack          [[size, align], ...], one entry for each stack slot     function
//                  An entry [size, align, offset] has a fixed place, offset bytes
//                  above the stack pointer on entry, or below it if negative.
//   thread_local   none                                                    data-def
//   volatile       none                                                    load, store
// The text omits the scope of a `loc`, so a function read from text has no DW_TAG_lexical_block.

// Blocks. Each is reachable from the entry block, and none repeats a parameter.
entry-block     ::= caret-id `:` instruction* terminator
block           ::= block-label instruction* terminator
block-label     ::= caret-id block-arg-list? `:`
block-arg-list  ::= `(` value-id `:` value-class (`,` value-id `:` value-class)* `)`

// Instructions
instruction     ::= (result `=`)? operation operand-list? dictionary-attribute? `:` trailing-type
                  | (result `=`)? `call` operand `(` operand-list? `)` dictionary-attribute? `:` function-type
// A dollar-id here must be a register.
result          ::= value-id | dollar-id
// An operation lexes as one bare-id. An op-name is any OpcodeInfo::name except `call`, and a predicate is any result of
// predicate_name(). A missing i or f data-type equals the class of the first operand (e.g., a `store` of an i32 writes
// 4 bytes). An operation must accept its instruction's class and data type (accepts_type(), accepts_class(),
// operand_class()). A predicate must apply to that type. A constant callee has the pointer class. A temporary passed to
// a call has its parameter's class. Any other temporary operand of an instruction has the class returned by
// operand_class(). `store`, `blit`, `vastart` and `nop` have no result, and only `nop` has no operands. Only `call` may
// discard a result. The function-type of a `call` has one abi-param for each argument, unnamed ones included.
// `...` follows the abi-params of the named arguments if and only if the callee is variadic.
operation       ::= op-name (`.` (predicate | data-type))?
operand-list    ::= operand (`,` operand)*
// A `+` or `-` directly after a name starts its offset. A register, a stack slot, or a name with an offset has the
// class returned by operand_class(). Add an offset to a value-id or dollar-id only in an instruction operand other than
// a call argument.
offset          ::= (`+` | `-`) decimal-literal
operand         ::= (value-id | dollar-id) offset? | constant
constant        ::= symbol-ref-id offset? | integer-literal | float-literal | `undef`
trailing-type   ::= `(` (value-class (`,` value-class)*)? `)` `->` (value-class | `(` `)`)
function-type   ::= `(` (type-list (`,` abi-param)*)? `)` `->` (result-type | `(` `)`)

// Terminators. The entry block is never a successor. A successor has one operand for each parameter of its block, and a
// ret has one if and only if the function has a result. A temporary in either place has the class of the parameter or
// result it fills. A brif condition is an operand of an integer class, a constant other than a float, or, in
// `out_of_ssa` form and the machine forms, a comparison. A comparison is a `cmp` without a result and follows every
// other rule of a `cmp` instruction. A switch value is a temporary of an integer class, and its case values are
// distinct and fit that class as a signed or unsigned integer. The first successor of a switch is its default.
// A ret in a machine form instead lists the registers holding the result, if any.
terminator      ::= terminator-body dictionary-attribute?
terminator-body ::= `jump` successor | `brif` condition `,` successor `,` successor | `ret` (operand (`,` operand)?)?
                  | `trap` | `switch` operand `,` successor `,` `[` (switch-case (`,` switch-case)*)? `]`
condition       ::= operand | operation operand-list `:` `(` value-class (`,` value-class)* `)`
switch-case     ::= integer-literal `:` successor
successor       ::= caret-id (`(` operand-list `)`)?
```