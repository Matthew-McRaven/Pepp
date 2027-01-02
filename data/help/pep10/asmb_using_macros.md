# Macros

> **Applies to:** Asmb3, OS4, Asmb5

A **macro** is a sequence of assembly language statements.
When you use the name of a macro in place of a mnemonic, the assembler replaces that line with the contents of the macro.
This replacement is called a **macro expansion**.

Pep/10 includes a library of macros, such as `@DECI`, `@DECO`, and `@STRO`, which the program in Figure 5.20 of the text uses for input and output.
However, you are not limited to the macros in the library.
You can define your own macros anywhere in your program, and then use them on any line following the definition.

## Defining a Macro

A macro definition begins with the `.MACRO` pseudo-op, followed by the name of the macro and a list of zero or more parameters separated by commas.
Every line after it, up to the matching `.ENDM` pseudo-op, is the **body** of the macro.
For example, the following definition creates the macro `@PRINT` with the two parameters `msg` and `num`.

```
;******* Output a label and a decimal number
.MACRO   @PRINT  msg, num
         @STRO   \msg,d      ;Output the label
         @DECO   \num,d      ;Output the number
         @CHARO  '\n',i      ;Output newline character
.ENDM
```

A macro definition does not generate any object code by itself.

By convention, the names of macros begin with the `@` character.
Because no mnemonic contains `@`, the assembler never mistakes such a macro for an instruction.

> **Note:** Nothing may follow `.ENDM` on its line, not even a comment.

## Arguments and Placeholders

Inside the body, a backslash followed by the name of a parameter is a **placeholder**.
In the definition above, `\msg` and `\num` are the placeholders for the parameters `msg` and `num`.
When you use a macro, you supply an **argument** for each parameter.
The assembler replaces each placeholder with its argument.

For example, the following program defines `@PRINT` and then uses it to output the value of `width`.

```
;******* Output a label and a decimal number
.MACRO   @PRINT  msg, num
         @STRO   \msg,d      ;Output the label
         @DECO   \num,d      ;Output the number
         @CHARO  '\n',i      ;Output newline character
.ENDM
         @DECI   width,d     ;Input width
         @PRINT  msg1, width ;Output "width: " and its value
         RET
width:   .BLOCK  2
msg1:    .ASCII  "width: \0"
```

`@PRINT msg1, width` expands to the following statements.

```
         @STRO   msg1,d      ;Output the label
         @DECO   width,d     ;Output the number
         @CHARO  '\n',i      ;Output newline character
```

`@STRO`, `@DECO`, and `@CHARO` are themselves macros, which the assembler expands in turn.
Macros may be nested up to three levels deep, so a macro that uses itself causes an error.

The following rules apply to arguments:

* **Number of arguments** — You must supply exactly as many arguments as the macro has parameters.
  You may define several macros with the same name, as long as each has a different number of parameters.
  The assembler selects the definition with the correct number of arguments.
* **Commas** — Commas separate the arguments, so an argument cannot contain a comma.
* **Text, not values** — The assembler performs textual substitution on placeholders.
  For example, if the body contains `\size*2` and you supply the argument `4+1`, the expansion contains `4+1*2`, which is 6.
  To get 10, supply the argument `(4+1)` instead.
* **Case** — Placeholders are case-sensitive, so `\Num` does not match the parameter `num`.
* **Unmatched placeholders** — A placeholder that matches no parameter remains in the body unchanged.

> **Note:** The assembler also substitutes placeholders inside character constants and strings, so a parameter `n` replaces the `\n` in `'\n'`.
> Do not give a parameter the same name as an escape sequence in the body.

## Symbols in Macros

A symbol on the line that uses a macro labels the first statement of the expansion.
For example, in the following line, `main` is the address of the first instruction that `@PRINT` generates.

```
main:    @PRINT  msg1, width
```

A symbol declared in the body of a macro is declared again by every expansion, which causes a multiply defined symbol error.
Instead, include `\@` in the symbol, which the assembler replaces with a number unique to each expansion.
For example, the following macro replaces the word at `var` with its absolute value.

```
;******* var <- |var|
.MACRO   @ABS    var
         LDWA    \var,d      ;A <- var
         BRGE    pos\@       ;Skip the negation if var >= 0
         NEGA                ;A <- -A
pos\@:   STWA    \var,d      ;var <- A
.ENDM
```

The number increases with every macro expansion in your program, not only with expansions of `@ABS`.
The assembler warns when a symbol exceeds eight characters, so keep the rest of the name short.

In addition to your parameters, the assembler recognizes the following special placeholders:

| **Placeholder** | **Replacement** |
|-----------------|-----------------|
| `\param` | The text of the argument for the parameter `param` |
| `\@` | A number unique to each expansion of any macro |
| `\+` | The number of earlier expansions of this macro, starting at 0 |
| `\()` | Nothing. It separates a placeholder from the text that follows it, as in `\name\()X` |

## Macros That Define Macros

The body of a macro may contain a complete macro definition.
When the assembler expands the outer macro, it defines the inner macro.
The Pep/10 operating system uses this technique to define one macro for each system call.

```
;******* SCALL macro
.MACRO  @SCALL   name
.MACRO   @\name  opr, addr
         LDWA    \name,i
         SCALL   \opr, \addr
.ENDM
.ENDM
```

When the operating system uses `@SCALL DECO`, the assembler replaces `\name` with `DECO` and defines the following macro.

```
.MACRO   @DECO  opr, addr
         LDWA    DECO,i
         SCALL   \opr, \addr
.ENDM
```

Because `opr` and `addr` are not parameters of `@SCALL`, the outer expansion leaves the placeholders `\opr` and `\addr` unchanged.
They become the placeholders of `@DECO`.

## Redefining a Macro

Defining a macro a second time with the same name and number of parameters is an error, even if the first definition is in the built-in library.
Because each expansion of an outer macro defines its inner macro again, using `@SCALL DECO` twice is also an error.

## Macros in the Listing

The **Assembler Listing** pane shows each macro expansion in place of the line that uses the macro.
A comment containing the original line precedes the expansion, and a comment beginning with `End` follows it.
Macro definitions appear in the listing as comments.

See also: [Expressions](slug://p10/asmb/expr).
