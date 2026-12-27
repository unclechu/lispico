# Lispico

A general-purpose, explicitly typed Lisp-like scripting language designed for
standalone execution and embedding in microcontrollers, game engines, and other
applications.

**WORK IN PROGRESS: Not all first-release features are implemented yet.**

This is not a conventional LISP interpreter. It borrows LISP’s S-expression
syntax primarily for its parsing simplicity and compatibility with existing
LISP syntax highlighting in code editors.

Lispico aims to provide expressive programming and metaprogramming
capabilities while retaining a straightforward execution model, explicit
memory management, and host-controlled resource limits.

Lispico was originally conceived for dynamically parsing and evaluating
DSL-like programs on embedded platforms such as the Raspberry Pi Pico, as
part of firmware written in C. That’s also where the name comes from:
LISP-like + Pico.

While retaining its embedded-oriented design, Lispico has evolved into a
general-purpose scripting language suitable for both standalone execution
and integration into host applications.

## Example programs

See [examples](examples), they are also used as regression tests.

### Labyrinth

[Labyrinth](https://github.com/unclechu/lispico-confetti/blob/master/examples/games/labyrinth.confetti)
is a fully playable terminal game written in
[Lispico Confetti](https://github.com/unclechu/lispico-confetti),
an alternative syntax for Lispico.

Find your way through a procedurally generated labyrinth and reach the exit.

![Labyrinth — Intro screen](https://raw.githubusercontent.com/unclechu/lispico-confetti/2d38d6fc3f798d935bfdc076e79beebeaa24b82a/labyrinth-game/labyrinth-intro-screen-small.gif)

The game demonstrates how various features of Lispico can be combined
to build a complete interactive application:

- User-defined functions and macros.
- Extensive parse-time metaprogramming, including expression inspection
  and manipulation, macro expansion, loops, conditional code generation
  and evaluation of parse-time expressions.
- Modular program organization across multiple source files using
  `(include)` and `(instruction "include-once")`.
- Host instructions for configuring interpreter storage capacity.
- Typed arrays, mutable strings and manually managed reusable buffers.
- Pseudorandom number generation and procedural labyrinth generation
  using randomized depth-first search (DFS).
- Interactive terminal I/O, ANSI escape sequences, Unicode text graphics
  and terminal column width calculation.

![Labyrinth — Gameplay](https://raw.githubusercontent.com/unclechu/lispico-confetti/2d38d6fc3f798d935bfdc076e79beebeaa24b82a/labyrinth-game/labyrinth-gameplay-small.gif)

Every new game generates a different labyrinth. You can switch between
two wall rendering styles at any time.

#### Running the game

From the [Lispico Confetti](https://github.com/unclechu/lispico-confetti)
repository root, after building the interpreter:

```sh
./lispico-confetti examples/games/labyrinth.confetti
```

#### Inspecting the generated Lispico expressions

Lispico Confetti transparently translates its source code into Lispico
expressions, which are evaluated by the same interpreter and use the
same standard library as programs written in Lispico’s native
S-expression syntax.

You can inspect the resulting program in Lispico syntax using:

```sh
./lispico-confetti \
  --debug-expressions \
  --debug-expressions-renderer=lispico \
  examples/games/labyrinth.confetti
```

This prints the generated Lispico expressions without executing the game.
At this point all included files have been processed, macros have been
expanded, parse-time conditions and loops have been resolved, and values
descended from the parse-time environment have been incorporated into
the resulting expressions.

This is also a way to see how much of the game’s implementation is
generated through metaprogramming.

**Note:** The fully expanded program exceeds Lispico’s per-file source
size limit. To execute the generated output directly using the original
Lispico interpreter, it would first need to be split across multiple
source files using `(include)`.

See the [game implementation](https://github.com/unclechu/lispico-confetti/tree/master/examples/games/labyrinth)
and [shared modules](https://github.com/unclechu/lispico-confetti/tree/master/examples/games/modules)
for the complete source code.

### Mandelbrot Set

[Mandelbrot Set](https://github.com/unclechu/lispico-confetti/blob/master/examples/graphics/mandelbrot-set.confetti)
is a procedural fractal animation generator implemented in
[Lispico Confetti](https://github.com/unclechu/lispico-confetti).

The animation progressively reveals the boundary of the Mandelbrot set
by increasing the maximum number of iterations of the recurrence.

![Mandelbrot Set animation](https://raw.githubusercontent.com/unclechu/lispico-confetti/913462ff6c0c9ca609f1870a86a751ee182bc048/examples/graphics/mandelbrot-set.gif)

All numerical calculations, pixel coloring and frame generation are
performed by the Lispico interpreter. Lispico Confetti provides the
alternative source syntax, which is translated into Lispico expressions.

The example demonstrates:

- Floating-point arithmetic and mathematical functions
- Complex number arithmetic implemented using scalar operations
- Nested loops and value-returning control flow
- Parse-time metaprogramming
- Reusable mutable string buffers for binary RGB pixel data
- Binary image file generation without external graphics libraries

Each frame is written as a PPM (Portable Pixmap) image, which can then
be assembled into an animation using FFmpeg.

See the [animation implementation](https://github.com/unclechu/lispico-confetti/blob/master/examples/graphics/mandelbrot-set.confetti)
and the [shared animation boilerplate](https://github.com/unclechu/lispico-confetti/blob/master/examples/graphics/modules/animation-boilerplate.confetti)
for the complete source code.

## Design philosophy

Lispico favours providing mechanisms rather than imposing policies.
It aims to give users and embedding hosts explicit control over program
behaviour, resource management, and language extensibility, without
unnecessarily restricting expressive capabilities.

* **Embeddability.**
  The interpreter is designed to be integrated into host applications,
  including microcontroller firmware, game engines, and desktop
  applications.

* **Extensibility.**
  Hosts can extend the language with native C functions and additional
  symbols, exposing hardware capabilities, application state, or other
  host-specific functionality.

* **Customizable standard library.**
  Hosts can extend, selectively register, or entirely replace the
  standard library, including providing a minimal set of domain-specific
  operations for specialized DSLs.

* **Host-controlled resources.**
  Hosts determine storage capacities, growth policies, and resource limits
  according to their platform’s capabilities and application requirements.

* **Explicit typing.**
  Data types and conversions have deliberate, well-defined semantics.
  The language avoids implicit type conversions where they could introduce
  ambiguity or unintended behaviour.

* **Simple syntax.**
  S-expressions keep the native source grammar straightforward without
  unnecessarily restricting the expressive capabilities of the language.

* **User autonomy.**
  The language favours freedom over unnecessary safeguards. Users are
  allowed to redefine existing symbols, including core standard library
  functions, even when doing so may break expected functionality.
  The language does not attempt to protect users from every consequence
  of their own deliberate decisions.

* **Explicit memory management.**
  Allocation, sharing, copying, mutability, and immutable references
  have observable and deliberately controlled semantics.

* **No imposed garbage collection strategy.**
  The interpreter does not assume when garbage collection should occur.
  Instead, it leaves the responsibility and control of garbage collection
  invocation to the user, allowing strategies tailored to the particular
  program and execution environment.

* **Security-conscious memory handling.**
  Embedded interpreters shred memory before release by default, reducing
  residual program source and runtime data. Desktop interpreters default to
  ordinary initialization without shredding. Hosts can configure both the
  allocator and erasure policy.

* **Native AST-based metaprogramming.**
  Parse-time macros operate on the language’s expression structures rather
  than performing textual substitution, enabling structural program
  generation and transformation as an integral part of the language.

* **Parse-time computation.**
  Parse-time expressions, definitions, conditions, and loops
  allow computations and program-generation decisions to be performed
  before runtime evaluation.

* **Resource-aware metaprogramming.**
  Computational costs and program-generation complexity can be shifted
  from runtime to parse time, allowing more efficient generated programs
  for resource-constrained and low-performance embedded platforms.

* **Compilability and pre-parsed program representation.**
  The language is designed to support compilation, although not in the
  conventional sense of generating machine code or bytecode. Instead,
  compilation produces a compact, ready-to-evaluate representation of
  a program, allowing the parsing and macro expansion stages to be
  performed ahead of time on a more capable machine.

  This is particularly useful for embedded platforms with limited
  processing power, memory, or persistent storage. Such platforms can
  execute pre-parsed programs without storing the original source code
  or including the parser and macro expansion implementation in the
  firmware.

* **Predictable execution.**
  The language avoids imposing hidden resource-management policies or
  unnecessary implicit behaviour, allowing users to reason about
  execution and allocation costs.

* **Separation of concerns.**
  Parsing, evaluation, source mapping, standard library functionality,
  and host integration are distinct subsystems. Hosts can choose which
  components are necessary for their particular use cases.

* **Frontend independence.**
  The execution engine is independent of the source language syntax,
  allowing alternative language frontends, such as
  [Lispico Confetti](#lispico-confetti),
  to use the same underlying interpreter.

* **Expressiveness without sacrificing host control.**
  The language aims to provide general-purpose programming and
  metaprogramming capabilities without compromising embeddability
  or unnecessarily abstracting away resource management.

## <a id="lispico-confetti"></a>Lispico Confetti

See also: https://github.com/unclechu/lispico-confetti

Lispico Confetti provides an alternative syntax for Lispico, using
[Confetti](https://github.com/hgs3/confetti) for parsing. Confetti’s native
directive and subdirective AST is translated into Lispico expressions and
evaluated by the original interpreter and standard library.

Both syntaxes use the same Lispico engine (original Lispico sources).
Lispico Confetti provides a different parser with additional syntactic sugar
implemented through translation.

## Table of contents

- [Source syntax](#source-syntax)
- [Execution semantics](#execution-semantics)
- [Features](#features)
  * [Primitive data types](#primitive-data-types)
  * [Basic arithmetics](#basic-arithmetics)
  * [Bitwise operations](#bitwise-operations)
  * [Variables](#variables)
  * [Pseudo-local scopes](#pseudo-local-scopes)
  * [User-defined pseudo-functions](#user-defined-pseudo-functions)
  * [Strings](#strings)
  * [Arrays](#arrays)
  * [Control flow and sequences](#control-flow-and-sequences)
  * [Loops](#loops)
  * [Leaving sequences (`leave`)](#leaving-sequences)
  * [Deferred expressions (`defer`)](#deferred-expressions)
  * [Shebang support](#shebang-support)
  * [Parse-time includes](#parse-time-includes)
  * [Parse-time extensions](#parse-time-extensions)
  * [File I/O](#file-io)
  * [Environment variables](#environment-variables)
  * [Sleep functions](#sleep-functions)
  * [**TODO** for next releases](#todo)
- [Undefined behavior](#undefined-behavior)
- [Host-provided interpreter storage](#host-provided-interpreter-storage)
  * [Parser storage growth](#dynamically-growing-parser-storage-design)
  * [Resource limits](#resource-limits)
- [Command-line interface](#command-line-interface)
- **[Usage examples](#usage-examples)**
- [Memory management and cleanup](#memory-management-and-cleanup)
  * [Reusing an interpreter](#reusing-an-interpreter)
- [Interpreter instances and thread safety](#interpreter-instances-and-thread-safety)
- [Testing](#testing)
  * [Sanitizers and leak checking](#sanitizers-and-leak-checking)
- [Local Vim configuration example](#local-vim-configuration-example)
- [License](#license)

## Source syntax

A source program consists of zero or more expressions, without an enclosing
list being required. The basic source expression kinds are names, numeric
literals, string literals, and parenthesized lists. The parser builds a tree
of expressions, not a tree of runtime values.

* Whitespace separates expressions. Parentheses, double quotes, `;`, and
  the opening block-comment delimiter `#|` also terminate atoms, so spaces
  are not required at those boundaries. For example, `(+ 1 2)(* 3 4)`
  contains two top-level expressions. LF and CRLF line endings are supported.

* `;` starts a comment continuing to the next LF or the end of the source.
  Block comments are delimited by `#|` and `|#` and may be nested. Comments
  do not contribute expressions. Comment delimiters inside strings are
  ordinary string contents.

* A shebang (`#!`) is recognized only at the beginning of a source file.

* Names are case-sensitive atoms, not restricted to C-style identifiers.
  Punctuation such as `+`, `<=`, and `str-size` is allowed. A token beginning
  with a decimal digit, or a decimal point followed by a digit, optionally
  preceded by `+` or `-`, is parsed as a number. An invalid number-like token
  such as `123abc` or `0xff` is a parsing error, not a name. The standalone
  operators `+` and `-` are names. Name-taking functions accept evaluated
  nonempty strings without embedded NUL bytes; names which cannot be written
  as bare atoms can be accessed by string-based operations such as `(get)`.

* Numeric literals use an optional sign. Integer literals
  without a minus sign are `u32`; those with a minus sign (including `-0`)
  are `i32`. A decimal point or an `e` / `E` exponent makes a literal `f32`.
  At least one mantissa digit is required; an exponent must contain digits
  and may have its own sign. For example, `+42`, `.5`, `1.`, `1.e3`, and
  `-1.25E-2` are valid. Underscores may separate digits, as described under
  [primitive data types](#primitive-data-types). Integers may use lowercase
  prefixes `0x` (hexadecimal), `0b` (binary), or `0o` (octal). Hexadecimal
  digits `A`–`F` must be uppercase. Leading zeros do not select octal.

* Strings are delimited by double quotes. The supported escape sequences are:

  | Escape | Decoded byte         |
  | ---    | ---                  |
  | `\"`   | Double quote         |
  | `\\`   | Backslash            |
  | `\n`   | Line feed (LF)       |
  | `\r`   | Carriage return (CR) |
  | `\t`   | Horizontal tab       |
  | `\0`   | NUL                  |
  | `\xNN` | One hexadecimal byte |

  Unknown escapes, an unescaped LF inside a parsed string literal, and
  unterminated strings are parsing errors. Use `\n` for a line feed in a
  string. Lengths and limits are measured in bytes, not Unicode characters.
  A decoded `\0` counts as one byte and does not terminate the Lispico
  string’s logical contents. A hexadecimal escape consumes exactly two
  digits (case-insensitive), e.g. `"\x4142"` contains `A42`. Incomplete or
  non-hexadecimal escapes fail during parsing.

* Lists contain zero or more expressions. Balanced parentheses alone do not
  make a list valid for evaluation: `()` parses successfully but fails if
  evaluated because it has no function name. An ordinary call must start
  with a bare name, e.g. `(+ 1 2)`, not a string or another list. Use `(call)`
  or `(apply)` for dynamic function names.

* Traditional LISP reader quotation, quoted lists, dotted pairs, and bracketed
  array literals are not supported. Use `(arr)` or `(arr-new)` to construct
  arrays. The implemented [parse-time extensions](#parse-time-extensions)
  have their own rules for interpreting syntax before evaluation.

In-memory parser entry points take a source pointer and explicit byte length;
no terminating NUL byte is required or included in that length. Actual NUL
bytes in the source are rejected, including inside comments or strings.
Empty input and input containing only layout/comments are valid programs.
See [resource limits](#resource-limits) for maximum text and nesting sizes.

## Execution semantics

Parsing and evaluation are separate operations. The parser resolves supported
parse-time constructs such as includes, parse-time conditions, and macro
expansions before evaluation. Ordinary names and function calls are resolved
at runtime; a syntactically valid program may therefore fail during evaluation.
Parsing does not run ordinary stdlib functions or evaluate user-defined
function bodies.

* Top-level expressions execute in order, and normally the result of the last
  expression is the program’s result, even if it is `SYM_EMPTY`. An empty
  program and an empty `(do)` return `SYM_EMPTY` on successful evaluation.
  The top-level sequence does not introduce a pseudo-local scope.

* Numeric and string literals produce values; bare names resolve through the
  active local scopes and then the global table. A reference can produce a
  scalar, array, or label, but does not invoke a function. `empty` is the
  reserved result literal, distinct from a variable with type `void`.

* Ordinary calls evaluate their arguments once, from left to right, in the
  caller’s scope before invoking the function. Direct calls first resolve the
  callee, preferring a registered user-defined function over a native function
  of the same name. A function’s ordinary arguments are evaluated eagerly,
  including those of `(call)` and `(apply)`.

* [Evaluator special forms](#special-forms) control their own evaluation.
  For example, `(if)` evaluates only its selected branch, `(and)` and `(or)`
  short-circuit, `(defer)` registers an expression for later evaluation, and
  `(fn)` registers a body without executing it. These forms are recognized by
  the evaluator before ordinary function lookup, rather than invoked as native
  functions. See the [control flow](#control-flow-and-sequences),
  [function](#user-defined-pseudo-functions), and [defer](#deferred-expressions)
  sections for their individual rules.

* Evaluation can complete normally (`EVAL_OK`), terminate explicitly through
  `(exit)` (`EVAL_EXIT`, with an exit status and result), or fail (`EVAL_FAIL`,
  with a diagnostic and the failing expression index when available).
  The desktop host returns status `0` for normal completion, the requested
  exit status for `(exit)`, and `1` for parsing or evaluation failure (host I/O
  failures can also produce status `1`). Final-result printing is optional.

* An evaluation failure does not roll back earlier assignments, output, or
  other side effects. Active scopes unwind and registered deferred expressions
  run according to their normal cleanup rules. This differs from parser
  failure, which discards the partially built expression program.

For C hosts, see [evaluation cleanup](#evaluation-cleanup) for repeated
execution, value lifetimes, and the cleanup sequence. The individual feature
sections below specify operand types, argument counts, result values, and
failure conditions.

## Features

- **TODO** before removing WIP warning

  * Standalone executable features:
    + Basic scripting operations (`cd`, `pwd`, `dirname`, obtaining script path, etc.)
    + Threading/concurrency (cross-thread communication API)
    + Child process invocation and interaction (capturing output, disown, etc.)
    + POSIX signals hooks/control

  * Using Lispico as a dynamic library option

  * Compilation parsed expressions to binary
    + Support compiling to binary and evaluating binaries (skipping parsing step)
    + Preserve host-facing instructions in compiled program metadata, while
      conditionals, macro definitions, expansion calls, and included sources
      have already been resolved to final expressions
    + Binary format: Validate loaded binaries
      (version, sizes, expression indexes, allocation references)

  * Raspberry Pico platform support

    * Try to build for Raspberry Pico (using `nixpkgs.gcc-arm-embedded`)
      and make necessary changes to make it work on that platform

    * Provide examples how to use it on Raspberry Pico (making parser optional)

Lispico deliberately favours a straightforward execution model, explicit types,
and host-controlled resource management without unnecessarily restricting the
expressive capabilities of the language.

- Global symbols stored in a single host-provided, fixed-capacity hash-table.

  `(do)` provides pseudo-local name scopes using generated symbol prefixes.
  The symbols themselves still live in the same global table, rather than
  introducing separate lexical variable storage.

- <a id="primitive-data-types"></a>Primitive data types

  * `u32`
  * `i32`
  * `f32` (32-bit `float` in C)

  Integer literals without a minus sign default to `u32`, those with a minus
  sign to `i32`, and literals with a decimal point or exponent to `f32`.
  When you want a specific type for a number you can use `(type)` expression:

  * `(type i32 123)`
  * `(type f32 123)`

  Same `(type)` can be used for type-conversion
  (be aware of type bounds and number overflows):

  * `(type i32 (type u32 123))`
  * `(type i32 (type f32 123.321))` — Returns `123` (truncated)
  * `(type i32 (type f32 -123.321))` — Returns `-123` (truncated)

  Invalid out-of-bounds numeric literals are rejected:

  * `4294967295` → OK
  * `4294967296` (`u32` that is bigger than `UINT32_MAX`) → Failure
  * `-2147483648` → OK
  * `-2147483649` (`i32` that is smaller than `INT32_MIN`) → Failure

  Numeric literals support underscores (`_`) as visual digit separators to
  improve readability of large numbers. Underscores are ignored when parsing
  the numeric value and do not affect its type.

  * `1_000_000` → `1000000` (`u32`)
  * `-1_000_000` → `-1000000` (`i32`)
  * `1_234.5_0` → `1234.5` (`f32`)
  * `1_000e+3` → `1000000.0` (`f32`)
  * `1.25e1_0` → `12500000000.0` (`f32`)

  Underscores are only permitted between two digits valid for the base,
  including in the integer, fractional, and exponent portions of a decimal
  number. A separator cannot appear next to a sign or base prefix.

  * Valid: `1_000`, `12_34_56`, `1_2.3_4`, `1_000e+3`, `1e1_0`
  * Invalid: `1_`, `1__000`, `1_.5`, `1._5`, `1e_3`, `1e+_3`

  Nondecimal integer literals use the same sign and range rules:

  * `0xFFFF_FFFF` → `4294967295` (`u32`)
  * `0b0000_1111` → `15` (`u32`)
  * `0o377_777` → `131071` (`u32`)
  * `+0xFF` → `255` (`u32`)
  * `-0x80000000` → `-2147483648` (`i32`)
  * `0777` → `777` (`u32`, decimal)

  Only lowercase prefixes and uppercase hexadecimal letters are accepted.
  `0XFF`, `0xff`, `0B10`, `0O7`, `0x_1`, and `0b2` are invalid. Prefixed
  numbers are integer-only: no hexadecimal floating-point syntax or
  prefixed text conversion directly to `f32`. Use `(type f32 0xFF)` to
  convert an integer value to a float. Source literals, CLI numeric values
  (including array elements and `-D` values), and string-to-integer
  conversions share these rules. CLI array lengths and indices remain
  decimal. The original numeric spelling is preserved by literal macro
  inspection.

  The same syntax is accepted when converting strings to numbers:

  * `(type u32 "1_000_000")` → `TYPE_U32(1000000)`
  * `(type i32 "-1_000_000")` → `TYPE_I32(-1000000)`
  * `(type f32 "1_234.5")` → `TYPE_F32(1234.5)`

  Underscores do not affect numeric range validation. For example,
  `4_294_967_296` is still out of range for `u32`.

  The maximum numeric text length (`NUMBER_TEXT_CAPACITY`) includes
  underscores.

- Booleans

  There is no separate boolean type in the language. Numeric zero (`u32`,
  `i32`, or `f32`) is false and nonzero numeric values are true. There are
  `true` (`u32` `1`) and `false` (`u32` `0`) variables defined in the stdlib.
  `(if)` accepts a numeric value as a condition.

- <a id="strings"></a>Strings

  * Literals
    + A string wrapped with double quotes (`"foo"`)
      where quotation marks inside can be escaped with a backslash `\"`.
      See [source syntax](#source-syntax) for all supported escapes.

  * Semantics and behavior

    + Behavior notes

      + String indexes and lengths are measured in bytes, not Unicode
        characters.
      + String modifications are performed in place without changing
        `String::length`.
      + Writing beyond the existing string boundaries causes an evaluation
        failure.
      + String data may contain `\0` bytes;
        `String::length` determines its actual length.

    + `(str-size STRING)` —
      Returns the length of a string in bytes (`u32`; no allocation).

      + `(str-size "")` → `0`
      + `(str-size "hello")` → `5`
      + `(str-size "hello world")` → `11`
      + `(str-size (str "abc" "def"))` → `6`

      The argument can be any evaluated string expression, including string
      literals, variables, concatenations, and string conversions.

      The length is read directly from `String::length`, not calculated by
      searching for a `\0` terminator. Embedded `\0` bytes are included in
      the length.

      String lengths are measured in bytes, not Unicode characters.
      The result is always `u32`. A length exceeding the `u32` range
      causes an evaluation failure.

      Non-string arguments and incorrect argument counts cause evaluation
      failures. No memory allocation or string modification is performed.

    + `(str-len STRING)` —
      Returns the number of bytes preceding the first `\0` byte (`u32`;
      no allocation).

      + `(str-len "")` → `0`
      + `(str-len "hello")` → `5`
      + `(str-len "abc\0def")` → `3`
      + `(str-len "\0abc")` → `0`
      + `(str-len (str "abc" "\0" "def"))` → `3`

      The argument can be any evaluated string expression, including
      literals, variables, concatenations, and string conversions.

      Unlike `(str-size)`, which returns the complete `String::length`,
      `(str-len)` stops counting at the first `\0` byte.

      If no `\0` byte exists within `String::length`, the full string
      length is returned.

      The function uses a bounded search and never reads beyond
      `String::length`, even when the string is not null-terminated.

      String lengths are measured in bytes, not Unicode characters.
      The result is always `u32`. A resulting length exceeding the
      `u32` range causes an evaluation failure.

      Non-string arguments and incorrect argument counts cause evaluation
      failures. No memory allocation or string modification is performed.

    + `(str-char STRING [INDEX])` —
      Reads a byte from any evaluated string and returns it as `u32`
      (no allocation).

      + `(str-char "!")` → `33` (ASCII `!`)
      + `(str-char "A")` → `65` (ASCII `A`)
      + `(str-char "\0")` → `0` (NUL byte)
      + `(str-char "hello" 0)` → `104` (ASCII `h`)
      + `(str-char "hello" 4)` → `111` (ASCII `o`)
      + `(str-char "hello")` → Evaluation failure (index required)
      + `(str-char "")` → Evaluation failure (index required)
      + `(str-char "hello" 5)` → Evaluation failure (out of bounds)

      The first argument can be any evaluated string expression, including
      literals, variables, concatenations, and string conversions.

      `INDEX` is optional only when the string contains exactly one byte.
      When omitted, it defaults to `0`. Otherwise, an explicit index is
      required.

      When provided, `INDEX` must evaluate to `u32`. String indexes are
      zero-based and must be strictly less than `String::length`.

      Bytes are returned as unsigned values in the range `0` to `255`,
      regardless of whether C’s `char` type is signed.

      The function reads individual bytes, not Unicode characters. A UTF-8
      character encoded using multiple bytes requires an explicit index,
      even if it represents only one Unicode character.

      Embedded `\0` bytes are readable and return `0`. String boundaries
      are determined by `String::length`, not a null terminator.

      Non-string arguments, missing required indexes, invalid index types,
      and out-of-bounds indexes cause evaluation failures. The function
      does not modify strings or allocate memory.

    + `(str-from-chars BYTE…)` —
      Constructs a new mutable string from zero or more numeric bytes
      (one runtime allocation).

      + `(str-from-chars)` → `""`
      + `(str-from-chars 65)` → `"A"`
      + `(str-from-chars 65 66 67)` → `"ABC"`
      + `(str-from-chars 72 105 10)` → `"Hi\n"`
      + `(str-from-chars 65 0 66)` → `"A\0B"`
      + `(str-from-chars 195 164)` → `"ä"`
      + `(str-from-chars 256)` → Evaluation failure (out of range)

      Each argument must evaluate to `u32` in the inclusive range
      `0`–`255`. Other numeric types, non-numeric values and out-of-range
      bytes cause evaluation failures. No implicit conversion or truncation
      is performed.

      The result contains exactly one byte per argument, with an additional
      NUL terminator outside `String::length`. Embedded NULs are preserved.
      No UTF-8 validation or encoding is performed. Like `(str)`, the
      result is newly allocated even when no arguments are supplied.
      The usual `EVAL_ARG_CAPACITY` runtime argument limit applies.
      The string can be modified using `(str-set)` and is tracked by the
      normal runtime allocation and garbage collection mechanisms.

    + `(str-get "NAME" INDEX)` —
      Reads a byte from a named string variable and returns it as `u32`
      (no allocation).

      + `(var "message" "Hello")`
      + `(str-get "message" 0)` → `72` (ASCII `H`)
      + `(str-get "message" 1)` → `101` (ASCII `e`)
      + `(str-get "message" 4)` → `111` (ASCII `o`)
      + `(str-get "message" 5)` → Evaluation failure (out of bounds)
      + `(str-get "unknown" 0)` → Evaluation failure (undefined variable)

      The first argument must evaluate to a valid symbol name as a string.
      The named symbol must exist and contain a string variable.

      The second argument must evaluate to `u32`. Indexes are zero-based
      and must be strictly less than the string variable’s byte length.

      Bytes are returned as unsigned values from `0` to `255`.
      Embedded `\0` bytes are readable and return `0`.

      String indexes are measured in bytes, not Unicode characters.
      The function does not modify the string or allocate memory.

      Unlike `(str-char STRING INDEX)`, which reads from any evaluated
      string, `(str-get)` reads from a named string variable through
      the global symbol table.

    + `(str-set)`

      + `(str-set "NAME" INDEX [STRING|BYTE…])` —
        Overwrites bytes starting at `INDEX` (no allocation).
        Strings and individual bytes can be mixed in any order, and are
        written consecutively without separators.

        + `(var "message" "Hello")`
        + `(str-set "message" 0 74)` → Changes `"Hello"` to `"Jello"`
        + `(str-set "message" 1 "ab" 99)` → Changes `"Hello"` to `"Habco"`
        + `(str-set "message" 1 0)` → Writes a `\0` byte at index `1`
        + `(str-set "message" 0 255)` → Writes byte value `255`
        + `(str-set "message" 5 65)` → Evaluation failure (out of bounds)
        + `(str-set "message" 5)` → No-op

        `INDEX` must be `u32`. Each `BYTE` must be `u32` between `0` and
        `255`, inclusive. The combined byte length of all fragments must
        fit within the remaining space starting at `INDEX`.

        Bytes outside the replaced range remain unchanged. The string length
        is preserved, and no zero-filling is performed.

        Empty fragments and calls with no fragments are allowed, including
        at an index equal to the destination string’s length.

      + `(str-set "NAME" STRING…)` —
        Overwrites the contents of a named string variable from the beginning
        with one or more concatenated strings (no allocation).
        Any remaining bytes are zero-filled. Numeric byte arguments are not
        accepted in this form.

        + `(var "message" "Hello")`
        + `(str-set "message" "H" "i")` → `"Hi\0\0\0"`
        + `(str-set "message" "")` → `"\0\0\0\0\0"`
        + `(str-set "message" "Good" "bye")` → Evaluation failure
          (out of bounds)
        + `(str-set "message")` → Evaluation failure (missing argument)

        The combined length must not be greater than the existing string
        variable’s length. The original `String::length` is preserved, even
        when the replacement is shorter or contains embedded `\0` bytes.

      Both forms modify the existing string variable in place and return
      the resulting string value (`TYPE_STRING`), including indexed no-ops.

      The first argument must evaluate to a valid name of an existing,
      mutable string variable. The source strings can be any evaluated
      string expressions. String indexes and lengths refer to bytes, not
      Unicode characters. Embedded `\0` bytes are treated as ordinary bytes.

      Invalid argument types, invalid variable names, undefined variables,
      and out-of-bounds writes cause evaluation failures. All bounds and type
      checks are performed before modifying the destination, so invalid writes
      do not partially modify the string. No-op calls still validate the
      destination and any supplied index.

      When source and destination data overlap, the original source bytes are
      preserved across all fragments, as if they were concatenated before the
      write. Simple overlapping copies use `memmove()`; cross-fragment
      dependencies are resolved in place without a temporary string buffer.

      Unlike `(var "NAME" STRING)`, which creates an independent string copy,
      `(str-set)` never allocates new memory or replaces the existing string
      buffer.

      `(set "NAME" STRING)` uses the same in-place replacement behavior as
      `(str-set "NAME" STRING)`.

    + `(override "NAME" STRING)` —
      Completely replaces an existing symbol with a new string variable,
      including its type and byte length. Like `(var)`, it allocates an
      independent NUL-terminated string buffer rather than modifying the
      previous contents in place.

    + `(str-new "NAME" LENGTH)` —
      Defines a new zero-initialized string variable with a specified initial
      byte length (allocates).

      + `(str-new "buffer" 10)` → Creates a string containing 10 `\0` bytes
      + `(str-new "empty-string" 0)` → Creates an empty string
      + `(str-new "buffer" 10)` again → Evaluation failure (already defined)
      + `(str-new "other" -1)` → Evaluation failure (length must be `u32`)

      `NAME` must evaluate to a valid, previously undefined symbol name.
      The new symbol is registered as a string variable (`TYPE_STRING`).

      `LENGTH` must evaluate to `u32` and specifies the exact number of bytes
      in the resulting string. A length of `0` is allowed.

      All bytes are initialized to `\0`. An additional `\0` byte is
      allocated after the string as a convenience terminator, but this
      byte is not included in `String::length`.

      The function allocates independent writable memory for the string.
      Its memory is tracked by the evaluator and released during
      `clean_evaluation()`.

      Subsequent `(str-set)` or `(set)` operations preserve the string length.
      Use `(str-resize)` to change the length while preserving the existing
      contents, or `(override)` to replace the string value completely.

      `(str-new)` returns the newly created string value, similarly to
      `(var)`.

      Invalid names, existing symbols, invalid argument counts or types,
      and allocation failures cause evaluation failures.

      Examples:

      ```lisp
      ; Create an empty 5-byte buffer
      (str-new "buffer" 5)

      (assert (== (str-size buffer) 5))
      (assert (== (str-get "buffer" 0) 0))

      ; Write into the buffer
      (str-set "buffer" "Hello")
      (assert (== buffer "Hello"))

      ; Shorter replacements preserve the buffer length
      (str-set "buffer" "Hi")
      (assert (== (str-size buffer) 5))
      (assert (== (str-len buffer) 2))

      ; Create a shorter independent string
      (var "short" (copy (str-take buffer (str-len buffer))))
      (assert (== (str-size short) 2))
      (assert (== short "Hi"))
      ```

      `(str-new)` differs from `(var "NAME" STRING)` because it allocates
      a specified amount of zero-initialized space rather than copying
      an existing string’s contents.

    + `(str-resize "NAME" LENGTH)` —
      Changes the byte length of an existing string variable while preserving
      its contents (allocates when the length changes).

      `NAME` must evaluate to the name of an existing string variable.
      `LENGTH` must evaluate to `u32`; zero is allowed.

      If the new length is smaller, only the first `LENGTH` bytes are kept.
      If it is larger, all old bytes are kept and the added bytes are filled
      with `\0`. Embedded NUL bytes are preserved as ordinary string bytes.
      The new buffer always has a trailing `\0` terminator outside its length.

      Resizing to the current length does nothing and requires no allocation.
      Otherwise, a new runtime-managed buffer is allocated and initialized
      before the variable is updated. An allocation failure leaves the original
      value and length unchanged. The previous buffer remains tracked until
      evaluation cleanup.

      `(str-resize)` returns the modified string variable, like `(str-set)`.

      Examples:

      ```lisp
      (var "message" "Hello")
      (str-resize "message" 8)
      (assert (== message "Hello\0\0\0"))
      (str-resize "message" 2)
      (assert (== message "He"))
      (str-resize "message" 0)
      (assert (== message ""))
      ```

    + String slicing

      + `(str-slice STRING FROM LENGTH)` —
        Returns an immutable reference (read-only view) of exactly `LENGTH`
        bytes starting at zero-based byte index `FROM` (no allocation).

        + `(str-slice "Hello world" 6 5)` → `"world"`
        + `(str-slice "Hello" 1 3)` → `"ell"`
        + `(str-slice "Hello" 5 0)` → `""`
        + `(str-slice "Hello" 4 2)` → Evaluation failure (out of bounds)

      + `(str-take STRING N)` —
        Returns an immutable reference to the first `N` bytes of `STRING`
        (no allocation).

        + `(str-take "Hello" 3)` → `"Hel"`
        + `(str-take "Hello" 0)` → `""`
        + `(str-take "Hello" 6)` → Evaluation failure (out of bounds)

      + `(str-drop STRING N)` —
        Returns an immutable reference to the bytes after the first `N`
        bytes of `STRING` (no allocation).

        + `(str-drop "Hello" 2)` → `"llo"`
        + `(str-drop "Hello" 5)` → `""`
        + `(str-drop "Hello" 6)` → Evaluation failure (out of bounds)

      All three functions accept any evaluated string expression, including
      literals, variables, concatenations, conversions, and strings returned by
      `(arr-get)`.

      All indices and lengths must evaluate to `u32`. Bounds checking is strict:
      requests outside `String::length` cause evaluation failures rather than
      clamping or silently truncating the result.

      These operations return **immutable references**: read-only views of the
      original backing bytes, not independent copies. `(is-immutable-ref)`
      returns `true` for every slice, including empty ones. In-place writes
      through another mutable reference remain visible in the view. Rebinding
      or resizing the source variable does not retarget the view; its original
      runtime backing allocation is retained while it is reachable by `(gc)`.
      Nested slices preserve the same `base` pointer. For a mutable,
      independently allocated result, use `(copy)` or `(str)`.

      A substring ending before the source’s logical end is generally **not
      NUL-terminated**, even if the source is. `String::length` is authoritative
      for comparisons, printing, numeric conversions, and other byte-oriented
      operations. Filesystem and environment-variable APIs also accept
      unterminated views, creating a temporary terminated host string only
      when needed. Embedded NUL bytes in names remain invalid.
      A view reaching the source’s logical end inherits its known terminator.
      Embedded `\0` bytes remain ordinary string data.

      A zero-length slice is valid, including at the end of a string.

      All lengths and offsets are measured in bytes, not Unicode characters.
      Embedded `\0` bytes are treated as ordinary bytes and copied normally.

      Each function allocates independent runtime-managed storage for the
      resulting string, including an additional convenience `\0` terminator
      outside its `String::length`. The original string is not modified.

      Incorrect argument counts or types, invalid ranges, and allocation
      failures cause evaluation failures. The runtime allocations are released
      during `clean_evaluation()`.

    + `(str [STRING-N…])` —
      Creates a new string with all string arguments concatenated together
      (allocates)

      + Examples:
        + `(str)` → Empty string (`""`)
        + `(str "foo" "bar")` → `"foobar"`
        + `(str "foo bar" "baz")` → `"foo barbaz"`
        + `(str "foo" (str "bar" "baz"))` → `"foobarbaz"`

    + `(var "NAME" STRING)` —
      Creates an independent copy of the string and saves it as a variable
      (allocates)

    + `(set "NAME" STRING)` —
      Replaces the string contents with a new string while preserving original
      string length (zero-fills the remainder with `\0`; no allocation). The
      behavior is equivalent to `(str-set "NAME" STRING)`.

      If the provided string length exceeds the original string variable length
      an out-of-bounds evaluation failure occurs.

      While `(var "NAME" STRING)` creates an independent copy of a string
      (to avoid, for example, modifying parsed expression string literals),
      `(set "NAME" STRING)` modifies the string variable in-place without
      new allocations. This behavior is intentionally asymmetric.

  * String conversions (to/from strings)

    + Number to string

      `(type s STRING)` returns existing string value (no allocation),
      for all other cases a new string is allocated.

      + `(type s 123)` → `"123"`
      + `(type s -123)` → `"-123"`
      + `(type s 3.5)` → `"3.5"`
      + `(type s "hello")` → `"hello"`

    + String to number (the target type determines how a string is parsed)
      + `(type u32 "123")` → `TYPE_U32(123)`
      + `(type i32 "-123")` → `TYPE_I32(-123)`
      + `(type f32 "3.5")` → `TYPE_F32(3.5)`
      + `(type f32 "123")` → `TYPE_F32(123.0)`
      + `(type u32 "-123")` → Evaluation failure (`u32` cannot represent negative values)
      + `(type i32 "4294967295")` → Evaluation failure (out of range)
      + `(type u32 "12xyz")` → Evaluation failure (invalid numeric string)

- <a id="arrays"></a>Arrays

  Lispico supports fixed-size, one-dimensional, explicitly typed arrays.
  `(arr)` creates an anonymous array value; `(arr-new)` defines a named,
  zero-initialized array variable, and `(var)` can initialize a named array
  from an existing array value. All three produce evaluated array values
  (`SYM_ARRAY`). Arrays cannot change their length or element type.

  * `(arr VALUE [VALUE…])` — Create an array value from one or more evaluated
    elements. The element type is inferred from the first argument and must be
    exactly the same for every element (`u32`, `i32`, `f32`, or `s`).
    No implicit type conversions are performed.

    + `(arr 1 2 3)` — An array of three `u32` values.
    + `(arr (type i32 1) -2)` — An array of two `i32` values.
    + `(arr "one" "two")` — An array of two strings.
    + `(arr 1 -2)` — Evaluation failure (element type mismatch).
    + `(arr)` — Evaluation failure (ambiguous element type).

    The result is an anonymous `SYM_ARRAY` value, not a named symbol. It can be
    passed directly to `(arr-get)`, `(arr-size)`, or `(arr-type)`, for example
    `(arr-get (arr 10 20 30) 1)` returns `20`.

    The elements cannot themselves be arrays. Mutable string elements are
    copied into independent runtime storage, preserving their exact lengths
    and embedded `\0` bytes. Immutable string references are stored without
    copying their byte buffers. The array descriptor storage is tracked until
    `clean_evaluation()`. As with other native calls, the number of arguments
    is limited by `EVAL_ARG_CAPACITY`.

  * `(var "NAME" ARRAY)` — Define a new named array, inferring its element
    type and length from an evaluated array value. This allocates independent
    writable array storage and copies all elements without changing their type.

    + `(var "numbers" (arr 10 20 30))` —
      Creates a named array of three `u32` values.

    + `(var "words" (arr "Hello" "World"))` —
      Creates a named array of two strings.

    + `(var "numbers-copy" numbers)` —
      Independently copies the existing `numbers` array.

    Mutable string array elements are copied into independent runtime storage,
    preserving their lengths and embedded `\0` bytes. Immutable string
    elements retain their read-only references without copying byte buffers.
    Zero-initialized empty string elements (`NULL` data, zero length) remain
    empty without allocating individual string buffers. Zero-length array values
    can also be copied; the new variable retains the source element type and
    length of zero.

    The new array is a separate variable, so modifying its elements with
    `(arr-set)` does not affect the source array. The new name must not already
    exist. Like other array allocations, the copy remains allocated until
    `clean_evaluation()`.

  * `(set "NAME" ARRAY)` — Overwrite the elements of an existing named array
    using an evaluated array value, without changing the destination’s element
    type, length, or storage pointer. The source array must have exactly the
    same element type and must not be longer than the destination.

    + `(arr-new "numbers" u32 4)` — Creates four zero-initialized elements.
    + `(set "numbers" (arr 10 20))` — Writes `10`, `20`, `0`, `0`.
    + `(set "numbers" (arr 1 2 3 4 5))` — Evaluation failure (too many elements).
    + `(set "numbers" (arr -1))` — Evaluation failure (element type mismatch).

    Numeric array elements are copied using `memmove()`, so overlapping source
    and destination storage is handled correctly. The unused elements after
    the copied prefix are zero-filled, as if they had just been allocated by
    `(arr-new)`.

    For string arrays, mutable source strings receive independent runtime
    storage, preserving lengths and embedded `\0` bytes, while immutable
    source strings retain their read-only references. The operation stages
    all string elements and commits them together: invalid elements and
    allocation failures leave the destination unchanged. This also handles
    overlapping source/destination descriptor ranges. Up to eight elements
    use temporary C-stack storage; larger updates use one temporary host
    allocation, wiped and freed before returning. That temporary allocation
    does not consume an evaluator runtime allocation slot. Unused trailing
    elements are reset to empty strings with `NULL` data and zero length.
    Previously allocated string buffers remain tracked until `(gc)` or
    `clean_evaluation()`; allocations made during a failed update may also
    remain tracked until then.

    The function returns the destination array value (`SYM_ARRAY`). It does
    not allocate replacement array storage and preserves the destination’s
    capacity. Passing an empty array clears every destination element, while
    assigning an array to itself leaves it unchanged.

  * `(arr-new "NAME" TYPE LENGTH)` — Create a new, zero-initialized array
    with `LENGTH` elements. `TYPE` must be one of `u32`, `i32`, `f32`, or `s`.
    `LENGTH` must be `u32`, may be zero, and never changes.

  + `(arr-get ARRAY-OR-NAME INDEX)` —
    Reads an element from an array at the specified zero-based index.

    The first argument can be either an evaluated array value (`SYM_ARRAY`)
    or a string containing the name of an existing array variable.

    + `(arr-get "numbers" 0)` — Reads from the named array.
    + `(arr-get numbers 0)` — Reads from the evaluated array value.
    + `(arr-get (arr-new "numbers" u32 3) 0)` — Reads from a newly created array.
    + `(arr-set "numbers" 0 123)` → `123` (updates the named array).
    + `(arr-get numbers 0)` → `123` (reads the updated array).

    `INDEX` must evaluate to `u32` and must be smaller than the array length.

    The result is a value of the array’s element type. The operation does not
    allocate memory, modify the array, or copy its underlying storage.

    For string arrays, zero-initialized elements are returned as empty strings,
    including elements whose internal `String::data` pointer is `NULL`.

  * `(arr-set "NAME" INDEX VALUE)` — Replaces an element of a named array in
    place and returns the value stored in that element (`SYM_VARIABLE`), not
    the array (`SYM_ARRAY`).

    `INDEX` must be `u32` and strictly less than the array length. `VALUE`
    must have exactly the array’s element type (`u32`, `i32`, `f32`, or `s`);
    no implicit conversions are performed. The array’s length and element
    type remain unchanged.

    + `(arr-set "numbers" 0 123)` → `123` (`u32`)
    + `(arr-set "signed" 0 -123)` → `-123` (`i32`)
    + `(arr-set "floats" 0 1.5)` → `1.5` (`f32`)
    + `(arr-set "words" 0 "Hello")` → `"Hello"` (`s`)

    For string arrays, `(arr-set)` copies mutable string sources into
    independent runtime storage, including embedded `\0` bytes. Immutable
    string references are stored without copying their bytes. Its return
    value describes the stored string, not a second copy. Replacing a string
    element does not immediately release the previous buffer; unreachable
    runtime allocations remain tracked until `(gc)` or evaluation cleanup.

    Unlike `(arr-get)`, `(arr-size)`, and `(arr-type)`, which can accept an
    evaluated array value or a name, `(arr-set)` requires a named array.

    To read the modified array afterward, use its name:

    ```lisp
    (arr-new "numbers" u32 2)
    (assert (== (arr-set "numbers" 0 123) 123))
    (assert (== (arr-get numbers 0) 123))
    (assert (== (arr-size numbers) 2))
    ```

  * `(arr-size ARRAY-OR-NAME)` — Returns the number of elements in an array
    as `u32`.

    The argument can be either an evaluated array value (`SYM_ARRAY`) or a
    string containing the name of an existing array.

    + `(arr-size "numbers")` — Get the size of the named array.
    + `(arr-size numbers)` — Get the size of an evaluated array value.
    + `(arr-size (arr-new "buffer" u32 16))` → `16`

    Zero-length arrays return `0`.

  * `(arr-type ARRAY-OR-NAME)` — Returns the array element type identifier
    as `u32` (equals to one of: `u32`, `i32`, `f32`, or `s`).

    The argument can be either an evaluated array value (`SYM_ARRAY`) or a
    string containing the name of an existing array.

    + `(arr-type "numbers")` — Get the element type of the named array.
    + `(arr-type numbers)` — Get the element type of an evaluated array value.
    + `(arr-type (arr-new "buffer" s 16))` → `s`

    Both functions read array metadata without allocating memory, copying
    array contents, or modifying the array. Invalid arguments and incorrect
    argument counts cause evaluation failures.

  * `(arr-concat ARRAY [ARRAY…])` — Concatenate one or more evaluated arrays
    into a new, independent array value.

    + `(arr-concat (arr 1 2 3) (arr 4 5 6) (arr 7 8 9))` → `(arr 1 2 3 4 5 6 7 8 9)`
    + `(arr-concat (arr 1 2 3))` → `(arr 1 2 3)`
    + `(var "foo" (arr 1 2 3))`
    + `(arr-concat foo foo)` → `(arr 1 2 3 1 2 3)`

    Every argument must be an evaluated array (`SYM_ARRAY`). All arrays must
    have the same element type (`u32`, `i32`, `f32`, or `s`), including empty
    arrays. No implicit conversions are performed. At least one array is
    required; the number of arguments is limited by `EVAL_ARG_CAPACITY`.

    Empty input arrays are allowed, and concatenating only empty arrays returns
    a zero-length array retaining their common element type. The resulting
    length must fit in `u32`, and the allocation size must fit in `size_t`.

    The result has independent runtime-managed array storage. Numeric elements
    are copied directly. String elements are copied into independent buffers,
    preserving embedded `\0` bytes. Zero-initialized empty string entries
    remain empty without additional string allocations. The original arrays
    are not modified, including when the same array is supplied more than once.

    `(arr-concat)` does not automatically collect garbage. Its allocations
    remain tracked until `clean_evaluation()` or an explicit `(gc)` reclaims
    unreachable data.

  * Array slicing

    + `(arr-slice ARRAY FROM LENGTH)` — Copy `LENGTH` elements starting at the
      zero-based index `FROM` into a new array value.

      + `(arr-get (arr-slice (arr 10 20 30 40) 1 2) 0)` → `20`
      + `(arr-size (arr-slice (arr 1 2 3) 3 0))` → `0`

    * `(arr-take ARRAY N)` — Copy the first `N` elements into a new array value.

      + `(arr-get (arr-take (arr 10 20 30) 2) 1)` → `20`
      + `(arr-size (arr-take (arr 1 2 3) 0))` → `0`

    * `(arr-drop ARRAY N)` — Skip the first `N` elements and copy the remaining
      elements into a new array value.

      + `(arr-get (arr-drop (arr 10 20 30) 1) 0)` → `20`
      + `(arr-size (arr-drop (arr 1 2 3) 3))` → `0`

    All three functions require an evaluated array value (`SYM_ARRAY`) as
    their first argument. A named array can be passed by referencing its
    symbol directly, for example `(arr-take numbers 2)`. String names are not
    resolved by these functions.

    `FROM`, `LENGTH`, and `N` must be `u32`. Out-of-bounds ranges cause
    evaluation failures rather than being truncated. An empty result is valid
    when the specified range lies within the array boundaries, including
    `(arr-slice ARRAY SIZE 0)`, `(arr-take ARRAY 0)`, and
    `(arr-drop ARRAY SIZE)`.

    Results preserve the source element type, including for zero-length
    arrays. Each result has independent runtime-managed storage. Numeric
    elements are copied directly; string elements are copied independently,
    including embedded `\0` bytes. Zero-initialized empty string entries
    remain empty without allocating individual string buffers. These copies
    remain allocated until `clean_evaluation()`.

  Named array operations reject invalid names and missing or non-array
  symbols. All array operations reject incorrect argument counts or types
  and out-of-bounds indexes. No implicit conversions are performed.

  The array storage is allocated by the interpreter’s tracked runtime
  allocator. The data is released during `clean_evaluation()`; the host-owned
  allocation tracking table is not freed.

  String array elements are initially empty strings. Assigning a mutable
  string copies its bytes, including embedded `\0` bytes, into independent
  runtime storage; assigning an immutable reference borrows its byte buffer.
  Overwriting an element does not immediately free its previous string buffer,
  because existing evaluated values may still reference it. Repeated writes
  therefore consume runtime allocation entries until cleanup.

  ```lisp
  (arr-new "foo" u32 16)
  (arr-set "foo" 0 123)
  (assert (== (arr-get "foo" 0) 123))
  (assert (== (arr-size "foo") 16))
  (assert (== (arr-type "foo") u32))
  ```

- There are no conventional loops, only `(label "foo")` or
  `(local-label "foo")` definitions and `(goto foo)` jumps

  Note that labels are registered dynamically, during evaluation, not during
  parsing. So you can only jump backwards, not forward. This **won’t work:**

  ```lisp
  (goto foo)
  (label "foo")
  ```

  `foo` label is not defined/registered yet when `(goto)` is called.

  `(label "NAME")` defines a global label. `(local-label "NAME")` requires
  an active `(do)` scope and defines a label under `_LOCAL_N_NAME`, where `N`
  is that scope’s expression index. `(goto)` resolves labels through active
  scopes from innermost to outermost, then falls back to global labels.
  Both kinds of labels are registered during evaluation.

  For example, a loop can use a local label without interfering with a
  global label of the same name:

  ```lisp
  (var "counter" 0)
  (do
    (local-label "loop")
    (set "counter" (+ counter 1))
    (if (< counter 3) (goto loop)))
  (assert (== counter 3))
  ```

  Local labels remain ordinary `SYM_LABEL` symbols in the global symbol table.
  They follow `(label)` rules when redefined or frozen. On scope exit, they
  are reset to `TYPE_VOID` and unfrozen, like other locals, without deleting
  their entries. Re-entering the same scope can define them again, and
  recursive activations preserve and restore earlier label states. A label
  does not identify a particular function activation; ordinary `(goto)`
  reachability rules still apply.

  Labels inside `(if)` branches are also reachable after their branch has
  executed at least once. A `(goto)` to such a label enters that branch
  directly, without re-evaluating the `(if)` condition, and skips expressions
  preceding the label in any enclosing `(do)` blocks. For example, even after
  `enabled` changes to `false`, the following jump can reach `again`:

  ```lisp
  (var "enabled" true)
  (var "counter" 0)
  (if enabled
    (do
      (label "again")
      (set "counter" (+ counter 1))
      (if (== counter 2) (exit 0 counter))))
  (set "enabled" false)
  (goto again)
  ```

  Labels are not general-purpose entry points into arbitrary function
  arguments or `(if)` conditions:

  ```lisp
  (println (do (label "foo") "hello"))
  (goto foo) ; Evaluation failure: destination is not reachable
  ```

  ```lisp
  (if (do (label "foo") true) (println "hello"))
  (goto foo) ; Evaluation failure: destination is not reachable
  ```

  **Jump-route caching:** The evaluator caches structural paths through
  `(do)`, `(series)` and `(if)` branches. Repeated `(goto)` calls can reuse
  these paths. The cache holds 32 routes in 16 two-way
  set-associative buckets by default, replacing the least recently used entry
  in a bucket when both slots are occupied. Successful and unreachable routes
  can both be cached. A cache miss uses the original traversal algorithm.

  Only parsed-expression indices and query results are cached, **not symbol
  names, label bindings, scope state, or evaluated values**. Each `(goto)`
  still resolves the destination label at runtime, preserving dynamic labels,
  local scope resolution, nested branch entry, and deferred-expression behavior.
  The cache is private to each interpreter, requires no runtime allocation,
  and is cleared by `clean_evaluation()` and `clean_expressions()`.

  `EVAL_JUMP_CACHE_ENTRY_COUNT` in `src/constants.h` controls the number of
  entries. It defaults to `32`; a positive value must be a power of two and
  at least `2`. Set it to `0` to disable the cache, for example when running
  comparative benchmarks:

  ```sh
  CFLAGS='-DEVAL_JUMP_CACHE_ENTRY_COUNT=0' ./build.sh
  ```

  A cached jump still pays for normal expression evaluation, variable lookup,
  and dispatch. The primary saving is repeated search for a destination in
  programs with many expressions before or around a label.

- **Symbol name caching**

  Parsed names and eligible string literals share text allocations. After
  parsing, the desktop interpreter optionally prepares an array of 32-bit
  FNV-1a hashes indexed by allocation index. No hash table search is needed
  to retrieve these hashes. Empty strings, oversized names and strings
  containing embedded NUL bytes are not cached as names. A zero hash is
  treated as uncached and falls back to ordinary hashing.

  Two independent, bounded evaluator caches use two-way set-associative
  buckets, each with at most two key comparisons per lookup:

  * The scoped hash cache stores the full hash of a qualified `_LOCAL_…`
    or `_FN_…` name, keyed by scope expression index and text allocation
    index. The function-label namespace uses `EXPR_NONE` as its scope.
  * The symbol index cache stores exact symbol-table slot indices or misses,
    keyed by the same indices and a function-label discriminator. Each
    visible scope is still checked separately. Insertion invalidates cached
    misses by changing `symbol_count`; symbol-table cleanup clears all slot
    entries. Changes to values and kinds do not invalidate occupied slots.

  A slot-cache hit avoids qualification, hashing and symbol-table probing.
  A hash-cache hit avoids hashing, but still verifies the full name if
  necessary when probing. Each `Symbol` stores its full hash to reject
  nonmatching names before string comparison. `String` descriptors may carry
  trusted name hashes and parsed allocation identities; writable copies and
  changed byte ranges discard this metadata. A read-only view of mutable
  backing storage does not acquire a trusted hash.

  The desktop enables both caches by default. They can be disabled or
  re-enabled independently (the last option for each wins):

  ```sh
  lispico --no-symbol-hash-cache program.lisp
  lispico --no-symbol-index-cache program.lisp
  lispico --symbol-hash-cache --symbol-index-cache program.lisp
  ```

  Hashes and slot caches do not affect language semantics. Embedded hosts
  opt in after parsing with `prepare_symbol_hash_cache()` (owned storage)
  or `prepare_symbol_hash_cache_with_storage()` (borrowed `uint32_t` buffer
  with capacity at least `expression_allocation_count`). Enable slot
  caching by setting `interpreter.symbol_index_cache_enabled`. Preparation
  is optional; the desktop falls back to uncached hashing if allocation
  fails. Expression cleanup releases or wipes the hash buffer according to
  its ownership and memory policy, and invalidates both bounded caches.
  Program hashes are reusable across evaluations of unchanged expressions.
  Do not modify the parsed tables or hash buffers while the caches are in use.

  `EVAL_SCOPED_HASH_CACHE_ENTRY_COUNT` and
  `EVAL_SYMBOL_INDEX_CACHE_ENTRY_COUNT` both default to 64. Each may be zero
  (compiled out) or a power of two greater than or equal to two. The runtime
  options disable use, not the compiled-in storage. The full hash in
  `Symbol` and optional metadata fields in `String` are always present.
  For example:

  ```sh
  CFLAGS='-DEVAL_SCOPED_HASH_CACHE_ENTRY_COUNT=0 -DEVAL_SYMBOL_INDEX_CACHE_ENTRY_COUNT=0' ./build.sh
  ```

  No cache depends on symbol table capacity when storing a name hash. The
  program hash table is separate from the parsed AST, so a future compiled
  format could optionally store it; runtime symbol indices must not be
  serialized. No compiled-program format is introduced by this change.

- Supported instructions

  * <a id="basic-arithmetics"></a>Basic arithmetics

    + `(+ VALUE…)` — Add two or more numeric values
      + `(+ 1 2 3)` → `6`
      + `(+ 1 2 3 4 5)` → `15`
      + `(+ u32-max 1)` → `0` (`u32` wraparound)

    + `(- VALUE…)` — Subtract two or more numeric values from left to right
      + `(- 20 3 2)` → `15`
      + `(- 100 10 5 2)` → `83`
      + `(- 2 3)` → `4_294_967_295` (`u32` wraparound)

    + `(* VALUE…)` — Multiply two or more numeric values
      + `(* 2 3 4)` → `24`
      + `(* 1 2 3 4 5)` → `120`

    + `(/ VALUE…)` — Divide two or more numeric values from left to right
      + `(/ 100 5 2)` → `10` (`u32`)
      + `(/ 7.5 2.0 0.5)` → `7.5` (`f32`)
      + `(/ 7 2)` → `3` (`u32`, fractional part discarded)

    + `(div VALUE…)` — Divide two or more numeric values from left to right,
      truncating the result toward zero after each division
      + `(div 100 3 2)` → `16` (`u32`)
      + `(div 9.0 2.0 0.5)` → `8.0` (`f32`)
      + `(div -9.0 2.0 0.5)` → `-8.0` (`f32`)

    All five functions require at least two arguments of the same numeric
    type (`u32`, `i32`, or `f32`). The result preserves the argument type.
    There is no implicit type conversion.

    Arguments are processed from left to right, equivalent to repeatedly
    applying the binary operation to the accumulated result and the next
    argument.

    Examples:
    + `(- 20 3 2)` is equivalent to `(- (- 20 3) 2)`.
    + `(/ 100 5 2)` is equivalent to `(/ (/ 100 5) 2)`.
    + `(div 9.0 2.0 0.5)` is equivalent to `(div (div 9.0 2.0) 0.5)`.

    For `u32`, addition, subtraction, and multiplication wrap modulo `2^32`.
    For `i32`, results exceeding the signed 32-bit range cause an evaluation
    failure.

    For `u32` and `i32`, both `(/)` and `(div)` perform integer division,
    discarding the fractional part. For `f32`, `(/)` preserves the fractional
    result, while `(div)` truncates toward zero after each step.

    Division by zero in any argument causes an evaluation failure.

    `(mod A B)` remains a binary operation and accepts exactly two arguments.

    + `(+ 2 3)` — Addition
    + `(- 3 2)` — Subtraction
      (both operands default to `u32`, so the result is also `u32`; if
      subtraction would mathematically produce a negative result, unsigned
      arithmetic wraps modulo `2^32`; use explicit `i32` operands when
      negative results are required)
    + `(* 2 3)` — Multiplication
    + `(/ 10.0 5.0)` — Floating-point division
      (attempt to divide by zero results in failure;
      be aware that `(/ 10 5)` will result into default `u32` type,
      so it would behave like `(div)` and you will lose the fractional part of
      the quotient)
    + `(div 10 4)` — Integer division
    + `(mod 5 3)` — Modulo
    + `(floor 123.321)` — Get a floor of a fractional number
    + `(ceiling 123.653)` — Get a ceiling of a fractional number
    + `(round 123.653)` — Get a rounded fractional number
    + `(trunc 123.653)` — Get a truncated fractional number
      (the result differs from `(floor)` for negative numbers)

    Note that there is no type promotion (there is no implicit type conversion).
    All these functions expect all arguments be of the same type (otherwise the
    interpreter refuses to evaluate and exits with a failure). And the resulting
    value is also of the same type. That means you have to watch the types you
    pass as inputs and watch the default types. Prefer explicit typing using
    `(type)` for numeric literals for predictable explicit behavior.

    Here are some examples of different types behavior:

    - `(/ 7.5 2.0)` — Result is `3.75` (`f32`)
    - `(div 7.5 2.0)` — Result is `3.0` (`f32`)
    - `(/ 7 2)` — Result is `3` (`u32`)
    - `(div 7 2)` — Result is `3` (`u32`)
    - `(div -7.5 2.0)` — Result is `-3.0` (`f32`)
    - `(div -7 2)` — Failure (`i32` vs. `u32` type mismatch).
      Use explicit type conversion (`(div -7 (type i32 2))`)
    - `(mod 5.5 2.0)` — Result is `1.5`
      (C `fmodf` behavior for `f32`;
      for `u32` and `i32` C `%` is used instead; signed operands are
      widened so `(mod i32-min -1)` returns `i32` zero)
    - `(- 2 3)` — Result is `UINT32_MAX`/`4294967295`
      (defaulting to `u32`, number underflow, you might want to explicitly
      convert the values to `i32` first when expecting negative value as a
      result of the expression `(- (type i32 2) (type i32 3))` to get
      `i32` resulting type)

    + `(abs VALUE)` — Absolute value
      + `(abs -42)` → `42` (`i32`)
      + `(abs 123)` → `123` (`u32`)
      + `(abs -3.5)` → `3.5` (`f32`)
      + `(abs -2147483648)` → Evaluation failure (`i32` overflow)

    + `(min)` and `(max)`

      + `(min VALUE…)` — Return the smallest of one or more numeric values
        + `(min 42)` → `42`
        + `(min 5 3 7 1 2)` → `1`
        + `(min -5 -10 -3 -20)` → `-20`
        + `(min 3.5 1.5 2.5)` → `1.5`
        + `(min)` → Evaluation failure (requires at least one argument)

      + `(max VALUE…)` — Return the largest of one or more numeric values
        + `(max 42)` → `42`
        + `(max 5 3 7 1 2)` → `7`
        + `(max -5 -10 -3 -20)` → `-3`
        + `(max 3.5 1.5 2.5)` → `3.5`
        + `(max)` → Evaluation failure (requires at least one argument)

      Both functions accept one or more `u32`, `i32`, or `f32` values. All
      arguments must have the same type, and the result preserves that type.
      No implicit numeric conversions are performed. Non-finite `f32`
      arguments cause an evaluation failure.

    + `(clamp VALUE MIN MAX)` — Restrict a value to an inclusive range
      + `(clamp 5 0 10)` → `5` (already within range)
      + `(clamp 15 0 10)` → `10` (above maximum)
      + `(clamp 0 5 10)` → `5` (below minimum)
      + `(clamp 5 10 0)` → Evaluation failure (invalid range)

    All four functions support `u32`, `i32`, and `f32` and preserve their
    argument type. Functions accepting multiple arguments require all
    arguments to have the same type, without implicit conversion.

    Non-finite `f32` inputs (NaN or infinity) cause an evaluation failure.
    `(clamp)` also fails if `MIN` exceeds `MAX`.

    + `(pow BASE EXPONENT)` — Raise a number to a power
      + `(pow 2 10)` → `1024` (`u32`)
      + `(pow -2 (type i32 3))` → `-8` (`i32`)
      + `(pow 4.0 0.5)` → `2.0` (`f32`)
      + `(pow 2.0 -1.0)` → `0.5` (`f32`)
      + `(pow 0 0)` → `1` (`u32`)

      Both arguments must have the same type (`u32`, `i32`, or `f32`).
      The result preserves that type.

      Integer exponentiation is calculated exactly, without floating-point
      conversion. Integer exponents must be non-negative. Results exceeding
      the representable range of `u32` or `i32` cause an evaluation failure
      instead of overflowing or wrapping.

      Floating-point exponentiation supports fractional and negative exponents.
      Non-finite inputs or results cause an evaluation failure, including
      invalid domains such as `(pow -2.0 0.5)`.

    + `(sqrt VALUE)` — Square root
      + `(sqrt 25.0)` → `5.0`
      + `(sqrt 2.0)` → Approximately `1.4142135`
      + `(sqrt -1.0)` → Evaluation failure

    + `(log VALUE)` — Natural logarithm (base `e`)
      + `(log 1.0)` → `0.0`
      + `(log 10.0)` → Approximately `2.302585`

    + `(log10 VALUE)` — Base-10 logarithm
      + `(log10 100.0)` → Approximately `2.0`
      + `(log10 1000.0)` → Approximately `3.0`

    + `(exp VALUE)` — Exponential function (`e` raised to `VALUE`)
      + `(exp 0.0)` → `1.0`
      + `(exp 1.0)` → Approximately `2.7182817`

    `(sqrt)`, `(log)`, `(log10)`, and `(exp)` require exactly one `f32`
    argument and return `f32`. Integer arguments are not converted
    implicitly; use `(type f32 VALUE)` when needed.

    Invalid mathematical domains, non-finite inputs, and non-finite results
    cause evaluation failures. Finite floating-point underflow to zero is
    permitted.

  * Trigonometry

    + `(sin ANGLE)` — Sine of an angle in radians
      + `(sin 0.0)` → `0.0`
      + `(sin (/ pi 2.0))` → Approximately `1.0`

    + `(cos ANGLE)` — Cosine of an angle in radians
      + `(cos 0.0)` → `1.0`
      + `(cos pi)` → Approximately `-1.0`

    + `(tan ANGLE)` — Tangent of an angle in radians
      + `(tan 0.0)` → `0.0`
      + `(tan (/ pi 4.0))` → Approximately `1.0`

    + `(asin VALUE)` — Inverse sine, returning an angle in radians
      + `(asin 0.0)` → `0.0`
      + `(asin 1.0)` → Approximately `pi / 2`
      + `(asin 1.1)` → Evaluation failure (outside `[-1.0, 1.0]`)

    + `(acos VALUE)` — Inverse cosine, returning an angle in radians
      + `(acos 1.0)` → `0.0`
      + `(acos 0.0)` → Approximately `pi / 2`
      + `(acos -1.1)` → Evaluation failure (outside `[-1.0, 1.0]`)

    + `(atan VALUE)` — Inverse tangent, returning an angle in radians
      + `(atan 0.0)` → `0.0`
      + `(atan 1.0)` → Approximately `pi / 4`

    + `(atan2 Y X)` — Angle of a vector `(X, Y)` in radians
      + `(atan2 0.0 1.0)` → `0.0`
      + `(atan2 1.0 0.0)` → Approximately `pi / 2`
      + `(atan2 -1.0 0.0)` → Approximately `-pi / 2`

      The arguments are ordered `Y`, then `X`, matching C’s `atan2f()`.
      Unlike `(atan)`, `(atan2)` uses both coordinates to determine the
      correct quadrant of the resulting angle.

    + `(hypot X Y)` — Euclidean distance from the origin to `(X, Y)`
      + `(hypot 3.0 4.0)` → `5.0`
      + `(hypot 5.0 12.0)` → `13.0`
      + `(hypot f32-max f32-max)` → Evaluation failure (overflow)

    All trigonometric functions require `f32` arguments and return `f32`.
    `(atan2)` and `(hypot)` require exactly two arguments; the other
    functions require exactly one. Integer values must be explicitly
    converted using `(type f32 VALUE)`.

    All angles are expressed in radians, not degrees. Inverse trigonometric
    functions also return radians.

    Non-finite inputs and results cause evaluation failures. `(asin)` and
    `(acos)` additionally reject inputs outside the inclusive range
    `[-1.0, 1.0]`.

    Floating-point results are approximate. In particular, using `pi` near
    a trigonometric singularity does not guarantee an exact zero, infinity,
    or evaluation failure. Actual results depend on `f32` precision and the
    platform’s mathematical library.

  * Additional mathematical and floating-point constants

    + `pi` — The mathematical constant π, approximately `3.1415927` (`f32`).
    + `e` — Euler’s number, approximately `2.7182817` (`f32`).
    + `f32-min-positive` — Smallest positive normalized `f32` (`FLT_MIN`).
    + `f32-true-min` — Smallest positive representable `f32`
      (`FLT_TRUE_MIN`), normally subnormal on IEEE 754 platforms.
    + `f32-epsilon` — Difference between `1.0f` and the next larger
      representable `f32` (`FLT_EPSILON`).

    All these constants are predefined variables of type `f32`.

    Examples:
    + `(sin (/ pi 2.0))` → Approximately `1.0`
    + `(exp 1.0)` → Approximately `e`
    + `(log e)` → Approximately `1.0`
    + `(> f32-min-positive 0.0)` → `true`
    + `(< f32-true-min f32-min-positive)` → `true` on IEEE 754 binary32
    + `(> (+ 1.0 f32-epsilon) 1.0)` → `true`

    The three floating-point boundary constants have different purposes:
    `f32-min-positive` identifies the smallest positive normal value,
    `f32-true-min` identifies the smallest positive representable value,
    and `f32-epsilon` describes the spacing between representable values
    around `1.0`.

    Subnormal arithmetic may behave differently on embedded targets that
    use flush-to-zero floating-point modes.

  * Numeric type boundaries

    + `u32-min` — Minimum `u32` value (`0`).
    + `u32-max` — Maximum `u32` value (`4_294_967_295`).
    + `i32-min` — Minimum `i32` value (`-2_147_483_648`).
    + `i32-max` — Maximum `i32` value (`2_147_483_647`).
    + `f32-min` — Most negative finite `f32` value (`-FLT_MAX`).
    + `f32-max` — Largest positive finite `f32` value (`FLT_MAX`).

    All boundary constants have their corresponding numeric types.

    For floating-point values, `f32-min` represents the lowest finite value,
    not the smallest positive value. In C, `FLT_MIN` represents the smallest
    positive normalized floating-point value.

    Examples:

    + `(== u32-max 4_294_967_295)` → `true`
    + `(== i32-min -2_147_483_648)` → `true`
    + `(< f32-min 0.0)` → `true`

  * <a id="bitwise-operations"></a>Bitwise operations

    Bitwise operations work on complete 32-bit integer representations.
    They evaluate all operands eagerly and never implicitly convert types.
    Signed values use two’s-complement bits; direct operations on floats
    are rejected. The result retains the first integer operand’s type
    unless stated otherwise.

    | Function                | Meaning                                      |
    | ---                     | ---                                          |
    | `(bit-and A B…)`        | AND, at least two same-type integers         |
    | `(bit-or A B…)`         | OR, at least two same-type integers          |
    | `(bit-xor A B…)`        | XOR, at least two same-type integers         |
    | `(bit-not VALUE)`       | Complement every bit                         |
    | `(bit-shl VALUE COUNT)` | Left shift, discarding high bits             |
    | `(bit-shr VALUE COUNT)` | Logical right shift, filling with zeros      |
    | `(bit-sar VALUE COUNT)` | Arithmetic right shift of an `i32`           |
    | `(bit-rol VALUE COUNT)` | Rotate left                                  |
    | `(bit-ror VALUE COUNT)` | Rotate right                                 |
    | `(bit-cast TYPE VALUE)` | Reinterpret the complete numeric bit pattern |
    | `(host-endianness)`     | Return the host’s byte order as a `u32`      |

    `(host-endianness)` returns `byte-order-le` (1) on little-endian hosts
    and `byte-order-be` (2) on big-endian hosts. Shifts and rotations give
    the same numeric results on both. Byte order determines how a word’s
    bytes are laid out in memory.

    An ordinary call queries the execution host. In a parse-time condition
    or `(descend (host-endianness))`, the result describes the parsing host.
    Both constants and the query are available without bitwise extras.

    Shift and rotation counts must be `u32` in the range 0…31; invalid
    counts fail rather than wrapping. A count of zero preserves the value.
    Signed left shifts may set the sign bit. Arithmetic right shifts fill
    the vacated high bits with the original sign bit, while logical right
    shifts always fill them with zeros. Rotations wrap shifted-out bits to
    the other end of the word.

    `(bit-cast TYPE VALUE)` accepts any pair of numeric types (`u32`,
    `i32`, `f32`), including the same type. The target must resolve to a
    supported `u32` type identifier. Unlike `(type)`, it does not convert
    the numeric value. It preserves all 32 representation bits, including
    signed zero, subnormals, infinities, and NaN sign and payload. The
    supported platform representation is IEEE 754 binary32 and
    two’s-complement `i32` with matching float and integer byte order.

    ```lisp
    (bit-and 0xFF 0b1111)     ; 15
    (bit-shl 1 31)            ; 2147483648
    (bit-sar -8 1)            ; -4
    (bit-shr -8 1)            ; 2147483644 (i32)
    (bit-ror 1 1)             ; 2147483648
    (bit-cast f32 0x3F800000) ; 1.0
    (bit-cast u32 -0.0)       ; 2147483648
    ```

    All core operations are included in `stdlib-bitwise` and available
    in the parse-time evaluator with the same semantics.
    `(descend (bit-cast TYPE VALUE))` emits the resulting literal.
    Other bitwise calls remain runtime calls outside parse-time contexts.

    **Optional extras** (`stdlib-bitwise-extras`):

    | Function                   | Meaning                                |
    | ---                        | ---                                    |
    | `(bit-count VALUE)`        | Number of set bits, as `u32`           |
    | `(bit-clz VALUE)`          | Number of leading zero bits, as `u32`  |
    | `(bit-ctz VALUE)`          | Number of trailing zero bits, as `u32` |
    | `(bit-test VALUE INDEX)`   | Test one bit, returning `u32` 0 or 1   |
    | `(bit-set VALUE INDEX)`    | Return the value with one bit set      |
    | `(bit-clear VALUE INDEX)`  | Return the value with one bit cleared  |
    | `(bit-toggle VALUE INDEX)` | Return the value with one bit toggled  |
    | `(bit-reverse VALUE)`      | Reverse all 32 bits                    |
    | `(bit-bswap VALUE)`        | Reverse the order of the four bytes    |

    `(bit-bswap)` accepts one `u32` or `i32` and preserves its type. It swaps
    bytes unconditionally, preserving the bit order within each byte.

    ```lisp
    (bit-bswap 0x12345678)         ; 0x78563412
    (bit-bswap 1)                  ; 0x01000000
    (bit-reverse 1)                ; 0x80000000
    (bit-bswap (bit-cast u32 1.0)) ; 0x0000803F
    ```

    Indices are `u32` in 0…31, with zero denoting the least significant
    bit. `bit-clz` and `bit-ctz` return 32 for zero. All extras accept both
    integer types and are pure calculations, not in-place mutations.

    The desktop interpreters register the extras separately from the core
    stdlib. A custom host may opt into runtime extras by including
    `src/stdlib-bitwise-extras.h` and invoking
    `POPULATE_STDLIB_BITWISE_EXTRAS()` during its registration callback.
    The parse-time evaluator includes them by default; to omit the module
    entirely, compile all translation units with
    `-DLISPICO_NO_BITWISE_EXTRAS` and omit `src/stdlib-bitwise-extras.c`
    from the host build. Core operations and both renderers remain available.

  * <a id="variables"></a>Variables

    + `(var "foo" 123)` — Define a variable
      (`u32` type; can be defined only once)
    + `(var "foo" (type i32 123))` — Define a variable with `i32` type
      (variable type is infered from the default value type)
    + `(var "numbers" (arr 1 2 3))` — Define an array variable with type and
      length inferred from the array value (independent copy)
    + `(get "foo")` — Read a variable by its name, evaluated at runtime
    + `(var-ref "foo")` — Return an immutable string reference to the resolved
      stored name, suitable for name-based operations in other functions
    + `(variables)` — Return all defined symbols’ stored names
    + `(local-variables)` —
      Return visible symbols’ stored names without masked entries
    + `(get (str "fo" "o"))` — Resolve a variable name dynamically
    + `(reset "foo")` — Reset an existing scalar or array variable to `TYPE_VOID`
    + `(set "foo" (+ foo 3))` — Set a value to an already defined variable
    + `(set "numbers" (arr 4 5))` — Overwrite the beginning of a named array
      and clear its remaining elements without changing its capacity
    + `(override "foo" "Hi")` — Replace an existing symbol by its exact stored
      name, allowing its type, array element type, and length to change
    + `(rebind "foo" "Hi")` — Replace the nearest visible scalar or array
      variable, using local-to-global scope resolution
    + `(freeze "foo")` — Make an existing symbol immutable until the evaluation
      ends
    + `(is-frozen "foo")` — Return `1` (`u32`) if an existing symbol is frozen,
      otherwise `0` (`u32`); fail if its name is not defined
    + `(immutable-ref VALUE)` — Borrow a string or array as a read-only view;
      the underlying storage remains writable through other mutable owners
    + `(is-immutable-ref VALUE)` — Return `1` when the string or array itself
      is an immutable reference, otherwise `0` (including numbers and void)
    + `(has-immutable-refs VALUE)` — Return `1` when a value is an immutable
      reference or a string array contains any immutable string references
    + `(copy VALUE)` — Make an independent mutable copy of a string or array,
      including deep copies of all string-array elements

    `(var-ref "NAME")` resolves an evaluated string using ordinary scoped
    variable lookup and returns an **immutable string reference** directly to
    the variable’s stored symbol-table name, without allocating. A global
    variable such as `foo` yields `"foo"`; a local `foo` in a `(do)` at
    expression index `N` yields `"_LOCAL_N_foo"`. Local shadowing is respected.
    The target must be an existing scalar or array symbol (including a variable
    reset to `TYPE_VOID`); labels, native functions, and user-defined function
    labels are not valid targets. Frozen variables can be referenced, but remain
    immutable.

    A `(var-ref)` result is an ordinary string descriptor with its
    `immutable_ref` flag set, **not a distinct reference type or a pointer to
    the variable’s string/array contents**. Its bytes are borrowed from the
    symbol table and cannot be changed through the reference. Name-based
    operations such as `(str-set)`, `(arr-set)`, `(set)`, and `(get)` can use
    that string to access the original variable, even when a called function
    does not inherit the caller’s local scope. Passing the reference into a
    function copies neither the name bytes nor the referenced value.
    For example:

    ```lisp
    (fn "replace-first" (args "target") (do
      (str-set target 0 (str-char "x"))))

    (fn "replace-first-element" (args "target") (do
      (arr-set target 0 42)))

    (do
      (local "text" "hello")
      (local "numbers" (arr 1 2 3))
      (replace-first (var-ref "text"))
      (replace-first-element (var-ref "numbers"))
      (assert (== text "xello"))
      (assert (== numbers (arr 42 2 3))))
    ```

    **Reference lifetime and recursion limitations:** `(var-ref)` does not
    keep its target scope alive or capture a specific activation of that
    scope. When a `(do)` exits, its local symbol is reset to `TYPE_VOID`; a
    saved reference string can still name that reset table entry, and a later
    re-entry can reuse it for a different value. It is the caller’s
    responsibility not to use such a stale reference as if it still named the
    original local. This is analogous to managing a borrowed handle manually.

    Also, recursive re-entry into the *same* `(do)` expression reuses the
    same `_LOCAL_N_` names. While the inner activation runs, a reference
    obtained from the outer activation can resolve to the inner activation’s
    local instead. Once recursion unwinds, the outer local is restored.
    Locals in distinct, non-reentered scopes do not have this particular
    collision. For example:

    ```lisp
    (var "saved" "")
    (fn "walk" (args "n") (do
      (local "item" n)
      (if (== n 1) (do
        (override "saved" (var-ref "item"))
        (walk 0)))
      (if (== n 0)
        (assert (== (get saved) 0))))) ; Resolves to the inner `item`.
    (walk 1)
    (assert (== (type-of (get saved)) void)) ; Scope has exited.
    ```

    Returning or passing a reference never makes the referenced variable
    immutable or prolongs its scope. The name’s storage belongs to the symbol
    table, not to the runtime allocation table; `(gc)` cannot reclaim it and
    `(var-ref)` performs no allocation or GC. **The borrowed name is valid
    only until the symbol table is cleaned at the end of evaluation.** Copy
    it with `(copy)` if independent, writable storage is needed. A copied
    name still has the same scope/activation limitations as the original.

    `(reset "NAME")` sets an existing scalar or array variable’s value to
    actual `TYPE_VOID`, regardless of its previous type. For arrays, the symbol
    becomes a scalar variable containing `TYPE_VOID`. The symbol remains
    defined, and `(reset)` returns its new void value. Resetting an already
    reset variable is allowed. Undefined names, invalid names, non-variable
    symbols, and frozen variables cause evaluation failures. `(reset)` does
    not unfreeze variables.

    Unlike `(set "NAME" void)` or `(set "NAME" 0)`, `(reset)` does not assign a
    numeric `u32` zero: `void` is the numeric type identifier for `TYPE_VOID`.
    `(reset)` only removes the variable’s reference to any previously held
    dynamic data. It does **not** free memory or call `(gc)` automatically.
    A later manual `(gc)` can reclaim the data only if no other symbols or
    active evaluator values still reference it. See
    [Manual garbage collection](#manual-garbage-collection).

    `(get NAME)` evaluates `NAME` to a string and looks up the corresponding
    symbol, returning the same result as referencing that symbol directly.
    It works with scalar variables, arrays, and labels. It does not invoke
    native functions; use `(call)` for dynamic function calls.
    An invalid name, an undefined symbol, or a native function name causes an
    evaluation failure.

    `(variables)` and `(local-variables)` take no arguments and return
    **mutable** string arrays (`s`) containing immutable references to the
    actual symbol-table names. All occupied symbol-table entries are included,
    regardless of kind: scalar variables, arrays, labels, and native functions,
    including frozen symbols and variables reset to `TYPE_VOID`. Names are not
    modified or shortened for display.

    `(variables)` enumerates the entire global symbol hash table, including
    generated `_LOCAL_N_…` names belonging to active or previously exited
    `(do)` scopes. Both shadowed and shadowing symbols appear, even if one is
    currently inaccessible through ordinary scoped lookup. Local entries
    remain listed after cleanup because their symbol-table slots persist.

    `(local-variables)` enumerates only symbols visible through the current
    `(do)` scope chain, using their exact stored names. A visible local symbol
    such as `_LOCAL_N_x` masks both global `x` and `x` in any outer `(do)`;
    only the innermost visible symbol for that name is listed. Unmasked globals
    are included. A local label also masks a global variable with the same
    unprefixed name. Previously registered locals outside the visible scope
    chain are excluded. At the top level, only global symbols are visible.
    Function calls use definition-site resolution and do not expose locals
    belonging to a hidden caller.

    Each result allocates **one array of `String` descriptors**, not a new
    character buffer per name. The array is mutable, but its string elements
    are read-only views of the stored symbol names. Thus
    `(is-immutable-ref (variables))` returns `false`, while
    `(has-immutable-refs (variables))` returns `true` when any names exist.
    Elements may be replaced with mutable strings, for example using `(copy)`.
    `(arr-get)` preserves an element’s immutable-reference flag.

    The returned arrays are snapshots of *which names were listed*; changing
    or resetting variable values does not change those names. Their string
    data remains borrowed from the symbol table, though, and is **not valid
    after symbol-table cleanup** at the end of evaluation. Explicit `(gc)`
    may reclaim unreferenced descriptor arrays, but not symbol-table names.
    The functions do not perform GC. Names can be used with `(get)`,
    `(kind-of)`, `(is-frozen)`, and other standard-library functions to
    implement custom filtering and debugging.

    Example:

    ```lisp
    (var "x" 100)
    (do
      (local "x" 20)
      (local "temporary" 42)
      (var "global-from-do" 7)

      ; Includes "x", "_LOCAL_N_x", and "_LOCAL_N_temporary".
      (local "all-names" (variables))
      (assert (== (is-immutable-ref all-names) false))
      (assert (has-immutable-refs all-names))
      (assert (is-immutable-ref (arr-get all-names 0)))

      ; Includes "_LOCAL_N_x", "_LOCAL_N_temporary", and "global-from-do",
      ; but excludes the masked global "x".
      (local-variables)
    )
    ```

    Here `N` denotes the corresponding `(do)` expression index. The actual
    returned names contain that numeric index, not the literal letter `N`.

    `(freeze "NAME")` accepts the name of any existing symbol, including
    scalar variables, arrays, labels, and native functions. Calling it more
    than once for the same symbol is allowed. Frozen values remain readable,
    but `(set)`, `(override)`, `(rebind)`, `(str-set)`, `(str-resize)`, and
    `(arr-set)` fail if they attempt to modify one. `(var)` cannot redefine a
    symbol, frozen or otherwise. `(label)` may re-evaluate a frozen label only
    when the label already points to that exact expression; moving it fails.

    User-defined functions may also be frozen by their public names:
    `(fn "foo" 1) (freeze "foo")` freezes the underlying `_FN_foo` label.
    The function remains callable, but `(fn "foo" 2)` then fails because it
    would redefine that frozen label. `(is-frozen "foo")` reports the same
    frozen state. When a function shares a name with a global symbol (such
    as a native function), the user-defined function takes precedence, just
    as with function calls. A visible local symbol takes precedence over
    both; the underlying function label can always be named explicitly as
    `_FN_foo`.

    The user may freeze standard-library symbols as well. No symbols are
    frozen by default, and a fresh evaluation starts with unfrozen symbols.
    `(is-frozen)` works with variables, arrays, labels, user-defined
    functions, and native functions without changing their frozen state.

    `(kind-of "NAME")` uses the same function-aware name resolution as
    `(freeze)` and `(is-frozen)`: a user-defined function’s public name
    returns `label-kind`, since functions are stored as `_FN_` labels. A
    visible local symbol takes precedence; otherwise, the user-defined
    function takes precedence over an equally named global symbol. The
    underlying `_FN_` name can also be inspected directly.

    Only `(kind-of)`, `(freeze)`, and `(is-frozen)` use this function-aware
    resolution. `(get)`, `(set)`, `(rebind)`, `(reset)`, string/array accessors,
    and ordinary variable references still resolve actual variable or label
    names in their normal scopes. `(variables)` and `(local-variables)` continue
    to enumerate stored symbol-table names without translating function names.

    `(override "NAME" VALUE)` accepts the same scalar and array values as
    `(var)`, but requires the symbol name to exist already. It looks up the
    **exact stored name** rather than searching local scopes. It can replace
    any existing symbol, including arrays, labels, and native functions. This
    may deliberately make an existing function no longer callable.

    `(rebind "NAME" VALUE)` uses the **ordinary scoped lookup**: the nearest
    visible `(local)` variable takes precedence, falling back to a global
    variable if no local is visible. The target must already exist and be a
    scalar or array variable, as with `(var-ref)`; labels, native functions,
    and user-defined function labels are not valid targets. A function cannot
    rebind an inaccessible local variable belonging to its caller by its
    unprefixed name. Both operations reject frozen symbols.

    `(rebind "foo" VALUE)` is equivalent to
    `(override (var-ref "foo") VALUE)`, without constructing a name reference.
    It replaces the **value stored in the symbol**, not the contents of an
    existing string or array. This makes it suitable for assigning a different
    immutable string or array reference to an unfrozen local:

    ```lisp
    (do
      (local "glyph" (immutable-ref " "))
      (rebind "glyph" (immutable-ref "╔"))
      (assert (== glyph "╔"))
      (assert (is-immutable-ref glyph)))
    ```

    Strings and arrays are independently copied before replacement **unless
    the source is an immutable reference**, which is preserved as a shared
    read-only view. Self-assignment is safe, and an allocation failure leaves
    the original symbol unchanged. Existing runtime allocations remain tracked
    until evaluation cleanup. Both `(override)` and `(rebind)` return the
    replacement value.

    Unlike `(override)` and `(rebind)`, `(set)` preserves the destination’s
    existing type and storage size, including its fixed string length or array
    length.

  * <a id="pseudo-local-scopes"></a>Pseudo-local scopes

    + Only `(do)` establishes a pseudo-local scope. The top-level program does
      not provide one; attempting to define a local outside a `(do)` fails.

    + Local variables live in the existing global symbol table. For a `(do)`
      at expression index `N`, `(local "foo" VALUE)` defines or replaces the
      symbol `_LOCAL_N_foo`. Generated names are not reserved and may also be
      accessed explicitly, like ordinary global symbols.

    + `(local "NAME" VALUE)` defines or replaces a variable in the innermost
      active `(do)` scope. It accepts the same scalar and array values as
      `(var)`, independently copying strings and arrays. Unlike `(var)`, it
      replaces an existing unfrozen local, including its type and array size.
      Replacing a frozen local causes an evaluation failure.

    + `(local-label "NAME")` defines or updates a label in the innermost
      active `(do)` scope, using the same `_LOCAL_N_` prefix as local variables.
      Its name can be evaluated dynamically. Existing labels can be revisited
      and redefined following `(label)` rules, including frozen-label checks.
      A name already used by an active non-label local causes an evaluation
      failure. Like other locals, the label is reset and unfrozen when its
      scope exits. `(goto)` and `(get)` already resolve such labels through
      the active local-scope chain, falling back to the global namespace.

    + `(local-str-new "NAME" LENGTH)` creates or replaces a local
      zero-initialized string of the specified byte length.
      `(local-arr-new "NAME" TYPE LENGTH)` similarly creates or replaces a local
      typed array. Existing frozen locals cannot be replaced. These operations
      allocate runtime-managed storage, just like their global counterparts
      `(str-new)` and `(arr-new)`.

    + Direct variable references and name-based operations such as `(get)`,
      `(set)`, `(rebind)`, `(reset)`, `(str-get)`, `(str-set)`, `(str-resize)`,
      `(arr-get)`, `(arr-set)`, `(arr-size)`, `(arr-type)`, `(freeze)`,
      `(is-frozen)`, and `(kind-of)` search active `(do)` scopes from innermost
      to outermost, then fall back to the unprefixed global name. For
      `(freeze)`, `(is-frozen)`, and `(kind-of)`, a user-defined function’s
      `_FN_` label takes precedence over an equally named global symbol, unless
      a visible local symbol masks it. `(var)` and `(override)` continue to
      define and replace global symbols. Function definitions and `(label)`
      remain global, while `(local-label)` creates a scoped label.

    + When a `(do)` exits, its local symbols remain in the global table but
      their values are reset to actual `TYPE_VOID` and their frozen flags are
      cleared. Cleanup runs after user-defined `(defer)` expressions, including
      on `(leave)`, `(goto)`, `(exit)`, and evaluation failure. Locals created
      by deferred expressions belong to the same enclosing `(do)` scope.

    + Resetting locals does not run `(gc)` or directly free any allocations.
      An explicit `(gc)` can reclaim the old dynamic data when no references
      remain. Values returned by `(do)` and other active evaluated values remain
      valid even after the corresponding local symbol is reset.

    + Local names must fit the generated prefix within `SYMBOL_NAME_SIZE`,
      which is now `64` bytes including the terminating `\0`. Accessing a
      local after its scope has exited is not intended; manually referencing
      its generated name exposes the reset value as ordinary symbol data.

    + Example:

      ```lisp
      (var "x" 100)
      (do
        (local "x" 10)
        (do
          (local "x" 20)
          (assert (== x 20)))
        (assert (== x 10)))
      (assert (== x 100))
      ```

    + Recursive entry into an already active `(do)` expression temporarily
      saves its previous local symbol values and frozen flags. The inner
      activation receives its own values, and the outer values are restored
      when the inner activation exits, including through `(leave)`, `(goto)`,
      `(exit)`, or evaluation failure. Any suspended string or array references
      remain visible to manual `(gc)`; this does not trigger automatic GC.

  * <a id="user-defined-pseudo-functions"></a>User-defined pseudo-functions

    + `(fn "sum-fn" (args "one" "two") (+ one two))` defines a function with
      named arguments. `(sum-fn 10 20)` calls it. The argument declaration may
      be omitted when no named arguments are needed, for example
      `(fn "answer" 42)`.

    + `(fn "name" (var-args) BODY)` accepts any number of arguments;
      `(fn "name" (var-args "foo" "bar") BODY)` requires the named arguments
      first and permits additional ones. Function arguments retain their
      individual types; no heterogeneous array type is required.

    + `(immutable-args)` and `(immutable-var-args)` are allocation-free
      alternatives to `(args)` and `(var-args)` for string and array bindings.
      They have the same fixed/variadic argument-count rules, but named string
      and array arguments become read-only views of the original storage
      instead of independent mutable copies. The caller’s references remain
      unchanged and writable. Numeric values, labels, and `TYPE_VOID` retain
      their original types and values. The immutable-reference flag applies
      to the string or array descriptor, not recursively to an array’s items.
      For these declarations, `(get-arg)` also returns a read-only view of
      string and array arguments, including unnamed variadic arguments.
      Ordinary `(args)` and `(var-args)` keep their existing behavior.

      ```lisp
      (fn "peek" (immutable-args "text") (do
        (assert (is-immutable-ref text))
        (assert (is-immutable-ref (get-arg 0)))
        text))
      (var "original" "hello")
      (var "view" (peek original))
      (str-set "original" 0 72)
      (assert (== view "Hello"))

      (fn "log" (immutable-var-args "first") (do
        (eprint "[DEBUG]")
        (local "i" 0)
        (repeat argc (do
          (eprint " ")
          (eprint (get-arg i))
          (set "i" (+ i 1))))
        (eprintln "")))
      (log "one" "two" "three")
      ```

      Immutable argument views do not allocate by themselves. A function
      that writes through `(eprint)`/`(eprintln)` without joining strings
      can therefore take plain string literals without allocating runtime
      storage for the argument bindings. Explicit string/array constructions
      in the caller may still allocate as usual.

    + `(fn)` definitions are allowed only at the top level. Evaluate the
      function name when defining it, allowing dynamically constructed names.
      Register a public, ordinary label named `_FN_<name>` in the existing
      symbol table, pointing to the original function definition expression.
      No separate function symbol kind is introduced.

    + For a function call, look up `_FN_<name>` first; fall back to the native
      function of that name if no such label is defined. Keep normal `(goto)`
      behavior for labels, including labels that follow this naming convention.

    + Make function invocation an evaluator operation, not a synthetic jump to
      a return label. Evaluate call arguments in the caller’s scope, then
      evaluate the existing function body in its definition-site scope, without
      inheriting the caller’s local scopes or generating extra expressions.
      Keep the original expression indices for source-location diagnostics.

    + Give every invocation an implicit outer `(do)` scope, with its own local
      argument bindings and cleanup. Return the function body’s evaluation
      result like an ordinary expression, including from nested calls. Preserve
      and restore the caller’s evaluation and scope context on return or
      failure. Ordinary named argument values are copied into locals, so
      changes to their strings or arrays do not modify the caller’s arguments.
      Immutable argument declarations instead borrow read-only views.

    + Every call defines an implicit function-local `argc` (`u32`) containing
      the number of supplied arguments. A user-defined argument named `argc`
      shadows this implicit local. The function-local `argc` also shadows any
      global variable with the same name without modifying it; the global
      variable becomes accessible again after leaving the function’s scope.

    + `(get-arg INDEX)` reads a zero-based argument from the current function
      call, preserving its original type. `INDEX` must be `u32` and within
      the supplied argument count. Calling it outside a function fails.
      All four argument declaration forms are declarations only, not callable
      functions. Names in argument declarations must be string literals.

    + A function definition returns the previous evaluation result, similarly
      to `(label)`. Calls can be nested in ordinary expressions; fixed-arity
      functions require the declared argument count, while the two variadic
      declarations accept any count at least as large as their named arguments.
      At most `EVAL_ARG_CAPACITY` arguments can be passed in a direct call.

    + Preserve the existing `(leave COUNT)` semantics inside functions: `COUNT`
      is the number of enclosing `(do)` scopes to exit. Use `(fn-depth)` or
      `(fn-return-depth)` to select the appropriate number of scopes without
      modifying the existing `(leave)` special form. `(return [VALUE])`
      terminates the current function directly, from any nesting depth.

      Note that `(leave)` can leave nested function calls too:

      ```lisp
      (fn "a" (b))
      (fn "b" (c))
      (fn "c" (leave 3 42))

      (assert (== (a) 42))
      ```

    + Call frames preserve arguments, the caller’s last evaluation result,
      and definition-site scope context. Direct and mutual recursion are
      supported: reentrant `(do)` activations save and restore previous local
      symbols, including frozen flags and references to strings and arrays.
      Named string and array arguments remain independent copies, as with
      other function calls. Only the temporary activation snapshots are
      automatically wiped and freed; dynamic language values remain subject
      to explicit `(gc)` and normal evaluation cleanup.

    + `(call-depth)` returns the current user-defined function-call nesting
      depth as `u32`. It returns `0` outside a user-defined function, `1`
      inside the first call, and increases by `1` for every nested call,
      including direct and mutual recursion. Ordinary `(do)` blocks do not
      affect `(call-depth)`; unlike `(depth)`, it counts function invocations,
      not sequence nesting. The result is restored when returning to a caller.

    + `(fn-depth)` returns the **absolute** `(depth)` (`u32`) of the current
      function invocation’s implicit `(do)` scope. It equals the caller’s
      sequence depth at the moment of invocation plus `1`, and remains fixed
      inside explicit `(do)` blocks within the function. Nested calls and
      recursion each have their own absolute function depth. It returns `0`
      outside a function, even inside ordinary top-level `(do)` blocks.

    + `(fn-return-depth)` returns the number of `(do)` scopes to exit to leave
      the **current function**, including its implicit scope. It is `1` when
      evaluating a body with no explicit `(do)`, increases by `1` per nested
      explicit `(do)`, and decreases as those scopes exit. It does not count
      scopes of the caller. It returns `0` outside a function. Both functions
      accept no arguments and return `u32`.

      The two values differ when the current function was called from within
      a `(do)` or another function. `(fn-depth)` is a fixed absolute position
      in the program’s sequence-depth stack, **not** a count of scopes needed
      to return from the current function. Consequently, `(leave (fn-depth))`
      may propagate beyond the current invocation. To return reliably from
      any nested `(do)` within the current function, use
      `(leave (fn-return-depth) VALUE)`; ordinary `(leave)` semantics still
      apply, including `(defer)` execution and local-scope cleanup.

      `(return)` is a separate evaluator special form that exits the current
      user-defined function, without leaving any caller scopes. It takes zero
      or one expression argument and works from its implicit function scope,
      within explicit `(do)` blocks, and in nested expressions. `(return)`
      with no argument returns **`SYM_EMPTY`**, even if the function previously
      evaluated a nonempty result; this differs from bare `(leave)`, which
      forwards the previous result. `(return VALUE)` evaluates `VALUE` once
      and returns that datum, including strings, arrays, labels, and `empty`.
      A failure or a nested control transfer while evaluating `VALUE` takes
      precedence over the outer return.

      Returning unwinds the function’s active `(do)` scopes, runs their
      `(defer)` expressions from innermost to outermost, and cleans up local
      bindings using the normal `(leave)` machinery. A return attempted
      directly by a deferred expression cannot interrupt its enclosing
      sequence. Calling `(return)` outside a function, or supplying more than
      one argument, causes an evaluation failure. `(return)` does not require
      or add an explicit body `(do)` scope.

      For example:

      ```lisp
      (fn "answer" (return 42))
      (assert (== (answer) 42))

      (fn "nothing" (do
        123
        (return)
        (assert false)))
      (assert (== (type-of (nothing)) void))

      (fn "nested" (do
        (do (return "done"))
        (assert false)))
      (assert (== (nested) "done"))
      ```

      For example:

      ```lisp
      (fn "direct" (do
        (assert (== (fn-depth) 1))
        (assert (== (fn-return-depth) 2))
        (leave (fn-return-depth) 42)))
      (assert (== (direct) 42))

      (fn "inspect" (do
        ; The caller below has two active `(do)` scopes, so this
        ; function’s implicit scope has absolute depth 3.
        (assert (== (fn-depth) 3))
        (assert (== (fn-return-depth) 2))
        (do
          (assert (== (fn-depth) 3))
          (assert (== (fn-return-depth) 3))
          (leave (fn-return-depth) 99))))
      (do
        (do
          (assert (== (inspect) 99))))
      ```

      Unlike `(call-depth)`, these functions measure `(do)` scopes rather than
      function-call nesting. Unlike `(depth)`, `(fn-depth)` stays constant
      during a function call and `(fn-return-depth)` excludes caller scopes.
      See `examples/fn-depth.lisp` for nested calls, recursion, and deferred
      cleanup.

    + Recursive function calls are limited to
      `EVAL_FUNCTION_CALL_DEPTH_LIMIT` nested invocations (currently `128`).
      Exceeding the limit causes an evaluation failure instead of unbounded
      recursive calls. **TODO** Consider tail-call optimization separately.

    + A `(goto)` inside a function follows the existing label-resolution rules,
      including local labels visible in the function’s definition-site scopes.
      A jump to a reachable label outside the function body unwinds the function
      and any nested recursive calls, running their defers and local cleanup.
      Jumping into a function body from outside using a label defined within
      that body remains unsupported by the existing jump-path rules.

    + Practical examples:

      Define reusable helpers and call them inside other expressions:

      ```lisp
      (fn "rectangle-area" (args "width" "height") (* width height))

      (assert (== (rectangle-area 4 5) 20))
      (assert (== (+ (rectangle-area 3 7) 10) 31))
      ```

      Return early using `(leave COUNT VALUE)`. Here, `2` leaves the explicit
      body `(do)` and the function’s implicit `(do)` scope:

      ```lisp
      (fn "first-nonzero" (args "a" "b") (do
        (if (!= a 0) (leave 2 a))
        b
      ))

      (assert (== (first-nonzero 0 9) 9))
      (assert (== (first-nonzero 7 9) 7))
      ```

      Recursive functions preserve each invocation’s argument values:

      ```lisp
      (fn "factorial" (args "n")
        (if (<= n 1)
          1
          (* n (factorial (- n 1)))
        )
      )

      (assert (== (factorial 6) 720))
      ```

      Process a variable number of arguments using `argc` and `(get-arg)`.
      `(apply)` can supply additional arguments from a typed array:

      ```lisp
      (fn "sum-all" (var-args) (do
        (local "total" 0)
        (local "index" 0)
        (label "sum-all-next")
        (if (< index argc) (do
          (set "total" (+ total (get-arg index)))
          (set "index" (+ index 1))
          (goto sum-all-next)
        ))
        total
      ))

      (assert (== (sum-all 10 20 30) 60))
      (assert (== (apply "sum-all" 10 (arr 20 30)) 60))
      ```

      Named string and array arguments are copied into function-local storage.
      Modifying a named string argument does not modify the caller’s variable:

      ```lisp
      (var "original" "hello")
      (fn "capitalize-first" (args "text") (do
        (str-set "text" 0 "H")
        text
      ))

      (assert (== (capitalize-first original) "Hello"))
      (assert (== original "hello"))
      ```

      Function names can be constructed when defining a function and resolved
      dynamically when calling it:

      ```lisp
      (fn
        (str "make-" "greeting")
        (args "person")
        (str "Hello, " person "!")
      )

      (assert (== (call (str "make-" "greeting") "Ada") "Hello, Ada!"))
      ```

  * If-conditions and comparisons:

    + `(if (> 5 2) (println "bigger") (println "less"))`
      The condition expression is C-like
      (`0` is false and any other number is considered true)
    + `(if (> 5 2) (println "bigger"))`
      Omitting false-branch is allowed (nothing is returned in this case)
    + `true` is an alias for `1`
    + `false` is an alias for `0`

    + Comparison functions/operators

      Note that the result of these functions is always of `u32` type.
      The rule for the arguments is the same. All arguments must be of the same
      type. Otherwise the interpreter will refuse to evaluate and fail.

      + `(< a b)` — Less
      + `(<= a b)` — Less or equal
      + `(> a b)` — More
      + `(>= a b)` — More or equal
      + `(== a b)` — Equal
      + `(!= a b)` — Not equal

    + String comparisons

      All the comparison operators work for strings too. But note that these
      comparisons are case-sensitive, and lexicographic ordering compares bytes,
      not human-language alphabetical order.

    + Array equality

      `(== ARRAY1 ARRAY2)` and `(!= ARRAY1 ARRAY2)` also accept evaluated
      arrays. Both arrays must have the same element type (`u32`, `i32`, `f32`,
      or `s`); different element types cause an evaluation failure, even for
      empty arrays. Mixing an array and a scalar is also an evaluation failure.

      Arrays of the same element type compare equal when their lengths match
      and all elements at corresponding indexes are equal. Different lengths
      produce `false` for `(==)` and `true` for `(!=)`.

      String elements use the same case-sensitive, length-aware byte comparison
      as scalar strings, including embedded `\0` bytes. Numeric elements use
      their respective scalar equality rules. The result is always `u32`.
      The other comparison operators (`<`, `<=`, `>`, `>=`) do not accept
      arrays.

      + `(== (arr 1 2 3) (arr 1 2 3))` → `true`
      + `(!= (arr "a" "b") (arr "a" "c"))` → `true`
      + `(== (arr 1 2) (arr 1 2 3))` → `false`

    + Conjunctions and disjunctions

      + `(and (< 1 2) (> 4 3))` → equals to `true` (`u32`)
      + `(or (< 1 2) (== 4 3))` → equals to `true` (`u32`)

      + Invariants:
        + `(and true true)` → equals to `true` (`u32`)
        + `(and true true true)` → equals to `true` (`u32`)
        + `(and true false)` → equals to `false` (`u32`)
        + `(and true false true)` → equals to `false` (`u32`)
        + `(or false true)` → equals to `true` (`u32`)
        + `(or false true false)` → equals to `true` (`u32`)
        + `(or false false)` → equals to `false` (`u32`)
        + `(or false false false)` → equals to `false` (`u32`)
        + `(and true)` → equals to `true` (`u32`)
        + `(and false)` → equals to `false` (`u32`)
        + `(or true)` → equals to `true` (`u32`)
        + `(or false)` → equals to `false` (`u32`)
        + `(and)` → equals to `true` (`u32`)
        + `(or)` → equals to `false` (`u32`)

      + Truthiness rules (conditions accept different numeric types):
        + `(and 123 -1 0.5)` → equals to `true` (`u32`)
        + `(or 0 0.0 42)` → equals to `true` (`u32`)
        + `(and 123 0)` → equals to `false` (`u32`)

      + Invalid cases:
        + `(and true "hello")` → Evaluation failure (strings are not accepted)
        + `(or false "hello")` → Evaluation failure (strings are not accepted)

      + Negation: `(not VALUE)` returns `u32` `1` for zero and `u32` `0`
        for any nonzero numeric input. It accepts exactly one `u32`, `i32`,
        or `f32` value, including values other than the boolean constants:
        + `(not 0)` → `1`
        + `(not -12)` → `0`
        + `(not 0.0)` → `1`
        + `(not 1.5)` → `0`
        + `(not (not 12))` → `1`

      + Exclusive OR: `(xor VALUE…)` returns `u32` `1` if an **odd** number
        of its numeric inputs are nonzero, or `u32` `0` otherwise. It accepts
        zero or more numeric arguments, mixing `u32`, `i32`, and `f32` freely:
        + `(xor)` → `0`
        + `(xor 12)` → `1`
        + `(xor 12 21)` → `0` (both inputs are truthy)
        + `(xor 12 0)` → `1`
        + `(xor true true true)` → `1`
        + `(xor true true false false)` → `0`

        Unlike `(!=)`, `(xor)` compares **truth values**, not numeric values:
        `(xor 12 21)` is false even though `(!= 12 21)` is true.
        Every argument is evaluated exactly once, in normal native-call order;
        `(xor)` does **not** short-circuit, because later truthy inputs can
        change the result. It can be called dynamically through `(call)` and
        `(apply)`, like `(not)`.

      + Both new operations reject strings, arrays, and empty values with an
        evaluation failure. They return only normalized `u32` `0` or `1` and
        do not allocate result storage.

      + `(and)` and `(or)` are evaluator special forms with short-circuit
        evaluation. `(and)` stops at the first false condition, while `(or)`
        stops at the first true condition. Remaining expressions are not
        evaluated.

        + Short-circuit examples:

          Even though strings are not accepted in these examples they do not
          cause evaluation failure because they are not evaluated due to `(and)`
          and `(or)` short-circuiting early.

          + `(and false "hello")` equals to `false` (`u32`)
          + `(or true "hello")` equals to `true` (`u32`)

  * Extendable standard library

    + It’s easy to pre-populate the “standard library” (the definitions/symbols
      hash-table) with custom FFI bindings.

      Examples of already defined functions:

      + Printing to stdout
        + `(println "hello there")`
        + `(print "hi")`
        + `(println "hello" " " "there")`
        + `(println)` — Print an empty line
      + Printing to stderr
        + `(eprintln "hello there")`
        + `(eprint "hi")`
        + `(eprintln "hello" " " "there")`
        + `(eprintln)` — Print an empty line to stderr

      `(print STRING…)` and `(eprint STRING…)` require **at least one**
      string argument. `(println [STRING…])` and `(eprintln [STRING…])`
      also accept **zero arguments**, printing exactly one empty line.
      All supplied arguments are evaluated eagerly and must be strings.
      Their bytes are written consecutively, **without separators**, without
      allocating a combined string. The `*ln` variants append exactly one
      newline after all fragments. A later invalid argument is detected before
      anything is written. Individual fragments, including empty strings and
      read-only slices, are accepted.

      These functions print embedded `\0` NUL bytes as-is, using each
      string’s explicit byte length rather than terminating at NUL. The
      entire call holds one stream lock, so fragments from concurrent
      Lispico print calls cannot interleave with each other.

      + Raw byte output: `(print-chars BYTE…)`, `(println-chars [BYTE…])`,
        `(eprint-chars BYTE…)`, `(eprintln-chars [BYTE…])`.

        Each argument must be `u32` in the inclusive range 0–255. The bytes
        are written unchanged, including NULs, without constructing a
        temporary string with `(str-from-chars)`.

      + Binary numeric output (`stdlib-print-bytes`)

        | Native byte order | Little-endian       | Big-endian          |
        | ---               | ---                 | ---                 |
        | `print-bytes`     | `print-bytes-le`    | `print-bytes-be`    |
        | `println-bytes`   | `println-bytes-le`  | `println-bytes-be`  |
        | `eprint-bytes`    | `eprint-bytes-le`   | `eprint-bytes-be`   |
        | `eprintln-bytes`  | `eprintln-bytes-le` | `eprintln-bytes-be` |

        Each call accepts a mix of `u32`, `i32`, `f32` and arrays of those
        types, including read-only views. Each number contributes exactly
        four bytes, preserving its bit pattern. Arrays contribute only
        their visible elements in order, without a length or separators.
        Empty numeric arrays contribute zero bytes.

        ```lisp
        (print-chars 65)                      ; 41
        (print-bytes-le 65)                   ; 41 00 00 00
        (print-bytes-be 0.5)                  ; 3F 00 00 00
        (print-bytes-le 123 (arr 456 654) -1) ; 16 bytes
        ```

        The `e` prefix selects stderr. The `ln` variants append one
        `0x0A` byte and accept zero arguments. All other variants require
        at least one argument. Invalid arguments fail before the call
        writes anything. One stream lock covers the entire call.
        Successful calls return the empty value. A write error can leave
        partial output. Use `(flush-stdout)` or `(flush-stderr)` to check
        for delayed errors in buffered output.

        The desktop interpreters register all twelve functions. Custom
        hosts can include `src/stdlib-print-bytes.h` and call
        `POPULATE_STDLIB_PRINT_BYTES()` or select individual groups with
        `POPULATE_STDLIB_PRINT_BYTES_NATIVE()`,
        `POPULATE_STDLIB_PRINT_BYTES_LE()` and
        `POPULATE_STDLIB_PRINT_BYTES_BE()`. Link the standard stream
        helpers in `stdlib-print.c` and serializer in `stdlib-output-bytes.c`.
        To omit binary printing from a desktop build, compile with
        `-DLISPICO_NO_PRINT_BYTES` and omit `src/stdlib-print-bytes.c`.

      + Polymorphic textual output: `(print-poly VALUE…)`,
        `(println-poly [VALUE…])`, `(eprint-poly VALUE…)`,
        `(eprintln-poly [VALUE…])`.

        Each argument is rendered as if the native runtime `(stringify)`
        function had been applied to it. Strings are written up to the
        first NUL byte; numbers use the same formatting as `(type s)`;
        arrays are rendered with brackets and comma-space separators.
        String elements of arrays are quoted and escaped in their entirety.
        Empty evaluation results and labels are not stringifiable.

        Examples:

        ```lisp
        (println-chars 72 105) ; Hi
        (println-poly "Position: " (arr 10 20)) ; Position: [10, 20]
        (println-poly "Answer: " 42) ; Answer: 42
        (println-poly "abc\0def" 123) ; abc123
        ```

        Both families follow the same argument-count, newline, stream-lock,
        buffering and validation rules as the original printing functions.
        All arguments are validated before any output; each call returns an
        empty evaluation result (`SYM_EMPTY`). They do not allocate content
        strings, either in the runtime allocation tracker or on the host
        heap. Numeric formatting uses a bounded temporary stack buffer;
        stdio may still allocate its own stream buffers.

        Unlike `print-poly`, the original `print` and `print-chars` preserve
        embedded NULs. Use them for binary output rather than textual output.

      + Flush buffered output explicitly:
        + `(flush-stdout)` — Flush stdout using C’s `fflush()`.
        + `(flush-stderr)` — Flush stderr using C’s `fflush()`.
      + Configure standard-stream buffering before the first stream operation:
        + `(set-stdout-buffering 0)` — Disable stdout buffering.
        + `(set-stderr-buffering 0)` — Disable stderr buffering.
        + `(set-stdout-buffering N)` — Full buffering with an allocated
          buffer of exactly `N` bytes (`N` must be a positive `u32`).
        + `(set-stderr-buffering N)` — Same for stderr.
        + `(set-stdout-buffering "line")` — Line buffering with the C
          library’s chosen default buffer size; likewise for stderr.

      Each stream may be configured only once, before it is used by any
      Lispico printing or flushing function. Even printing an empty string
      or flushing an empty stream counts as use. A second configuration, or
      configuring a previously used stream, fails. The streams and their
      buffering settings belong to the host **process**, not an individual
      interpreter: parallel interpreters share stdout and stderr. The
      implementation synchronizes printing, flushing, and configuration
      using the respective POSIX `FILE` stream lock. The exact `N` bytes of
      buffer storage remain owned by Lispico’s host I/O layer through
      process exit, not by the runtime GC. The C library may still flush
      before filling the requested buffer.

      These functions report I/O/configuration failures through ordinary
      Lispico evaluation failure; on success they return `empty`. They
      cannot detect earlier stream use performed directly by unrelated C
      libraries or host code outside Lispico’s printing helpers.

  * Early exit (by default last expression is returned from the program)

    + `(exit 0 123)` where `0` is exit status code and `123` is returned value
      (defaulting to `u32` type)
    + `(exit 0)` — Exit successfully with `SYM_EMPTY` as the result.
    + `(exit 1 empty)` — Exit with status `1` and an explicitly empty result.

    The exit status must be a `u32` or `i32` value in the C `int` range.
    The second argument is optional, and can be any resulting datum, including
    `empty`.

  * Empty result literal

    + `empty` evaluates to `SYM_EMPTY`, the absence of a value.
      For example, `empty` as the last program expression returns `SYM_EMPTY`.
    + `(type-of empty)` returns `void` (the type identifier), but `empty` is
      **not** a scalar `Value` of type `TYPE_VOID`.
    + `empty` is a reserved literal, not an entry in the symbol table. It
      always evaluates to `SYM_EMPTY`; `(kind-of "empty")` is `empty-kind`.
      Variables and arrays cannot be named `empty`.

  * <a id="control-flow-and-sequences"></a>Expression sequences

    + `(do (+ 1 2) (+ 3 4))` — Evaluates expressions sequentially and returns
      the last expression’s result (`7` in this case).

    + Top-level program is also a sequence of expressions
      (last expression is the result of the program)

      ```lisp
      (+ 1 2)
      (+ 3 4) ; Program returns 7
      ```

    + Each expression has a resulting value. And in a sequence there is a helper
      `(last-val)` that lets you to read that last evaluation result. So without
      nesting expressions you can manipulate the value sequentially:

      ```lisp
      (+ 1 2) ; 3
      (+ (last-val) 4) ; 7
      (* (last-val) 2) ; 14
      ```

      Compared to:

      ```lisp
      (* (+ (+ 1 2) 4) 2) ; 14
      ```

    + `(discard EXPR)` — Evaluate exactly one expression normally, for its
      side effects, but always return `SYM_EMPTY` instead of its value.
      It is an ordinary native function, not a special form: the evaluator
      evaluates `EXPR` exactly once before calling `(discard)`. The argument
      can produce any kind of value, including a string, array, or `empty`.
      The result is not copied, and `(discard)` allocates no storage itself.
      Failures and control-flow operations within `EXPR` still propagate;
      `(discard)` cannot suppress them. Incorrect argument counts are
      evaluation failures.

      ```lisp
      (var "count" 0)
      (assert (== (type-of (discard (set "count" 1))) void))
      (assert (== count 1))
      (assert (== (type-of (discard (+ 20 22))) void))
      (discard (println "Printed without returning a value"))
      ```

    + `(series EXPR …)` — Evaluate expressions from left to right in the
      current scope. Return the final result, or an empty result for
      `(series)`. The first step inherits the preceding `(last-val)`.
      Each completed step supplies the next one with its result.

      ```lisp
      (+ 10 5)
      (series
        (* (last-val) 2)
        (+ (last-val) 12))
      (assert (== (last-val) 42))
      ```

      A series leaves `(get-context)`, `(depth)` and the target of
      `(leave N)` unchanged. Locals and deferred expressions belong to
      the enclosing scope, which can be a function body or loop iteration.
      At top level, `(local)` and `(defer)` still fail inside a series.

      A `(goto)` can enter a series at a reachable label. It skips earlier
      expressions, including any local declarations and deferred work they
      would have registered. See `examples/series.lisp`.

    + `(with-context VALUE EXPR …)` — This **special form** evaluates
      `VALUE` exactly once, installs it as the context, then evaluates one
      or more body expressions from left to right. It returns the final
      expression’s result. The first expression sees `VALUE` through
      `(last-val)`. Each subsequent expression sees the preceding result.
      The usual rule for an empty result applies, so `(last-val)` fails
      when the preceding result is empty.

      ```lisp
      (var "level" (depth))
      (with-context 123
        (+ (last-val) 10)
        (* (last-val) 2)
        (assert (== (last-val) (* (+ 123 10) 2)))
        (assert (== (depth) level))
        (assert (== (get-context) 123)))
      ```

    + `(get-context)` — Return the innermost active context value. This is a
      zero-argument native function; calling it without an active
      `(with-context)` is an evaluation failure. An `empty` context is valid
      and `(get-context)` then returns `SYM_EMPTY`.

      ```lisp
      (assert (==
        (with-context 123
          (+ (get-context) (with-context 321 (+ (get-context) 10))))
        454))

      (fn "read-context" (get-context))
      (assert (== (with-context 25 (read-context)) 25))

      (macro "double-context" (args "n")
        (with-context n (+ (get-context) (get-context))))
      (assert (== (expand-macro "double-context" 21) 42))
      ```

      Contexts are dynamically scoped, including across nested user-defined
      function calls. An inner `(with-context)` shadows the outer context
      while evaluating its body; once it finishes, the previous context is
      restored. The outer context remains visible while evaluating the inner
      `VALUE` expression. Context restoration also happens on failures,
      `(return)`, `(leave)`, `(goto)`, and `(exit)`.

      `(with-context)` introduces **no implicit `(do)` scope**, so `(depth)`
      and local name visibility are unaffected. A direct `(defer)` belongs
      to the enclosing sequence. Use an explicit `(do)` to run deferred
      expressions before the context is restored.

      Strings and arrays are **borrowed**: only the value descriptor is
      retained; their underlying byte buffers and array storage are not
      copied or newly allocated. Their existing mutability and view metadata
      are preserved. While a context is active, its backing data (including
      string-array elements) is protected from manual `(gc)`. The context
      frame itself lives on the evaluator’s C stack, not in runtime storage.
      Context values may reflect in-place modifications to shared backing
      storage. See `examples/with-context.lisp` and `tests/c/context.c`.

    + Sequence nesting depth

      + `(depth)` — Returns the current nesting level of `(do)` sequences as
        `u32`.

      + Top-level evaluation starts at depth `0`. Each nested `(do)` increments
        the depth by `1`.

      + Examples:
        + `(depth)` → `0`
        + `(do (depth))` → `1`
        + `(do (do (depth)))` → `2`
        + `(if true (depth))` → `0`

      + `(if)`, `(and)`, `(or)`, and ordinary native function calls do not
        increment the nesting depth themselves. Each loop iteration adds
        one implicit sequence scope.

      + The depth is restored when leaving a sequence, including when evaluation
        stops due to `(goto)`, `(exit)`, or an evaluation failure. Jumping back
        into nested sequences restores the corresponding nesting depth.

  * <a id="loops"></a>Loops

    Lispico provides two evaluator loop special forms. They directly repeat
    existing parsed expression indices, without registering labels or
    resolving `(goto)` destinations on each iteration.

    + `(while CONDITION EXPRESSION)` — Evaluate `CONDITION` before each
      iteration and evaluate `EXPRESSION` while the condition is true.
      Conditions accept the same numeric truth values as `(if)`: `u32`,
      `i32`, and `f32`. A false first condition skips the body entirely.

    + `(repeat N EXPRESSION)` — Evaluate `N` exactly once before the loop.
      `N` must evaluate to `u32`. Execute the body exactly `N` times;
      `(repeat 0 EXPRESSION)` never evaluates `EXPRESSION`.

    + `(repeat EXPRESSION)` — Indefinite loop, normally terminated by
      `(break)`, `(leave)`, `(return)`, `(goto)`, or `(exit)`.
      **Argument count distinguishes the two repeat forms**. In particular,
      `(repeat 0)` is an indefinite loop evaluating the numeric literal,
      whereas `(repeat 0 EXPRESSION)` is a zero-iteration loop.

    Each loop iteration creates a fresh **implicit `(do)` sequence scope**.
    It is included in `(depth)` and may contain local bindings and `(defer)`
    registrations, even without an explicit `(do)` in the body. An explicit
    `(do)` body adds a further scope. The previous iteration’s locals are
    reset before the next iteration starts. Deferred expressions registered
    in the implicit iteration scope execute **on that iteration’s exit**,
    including when a condition is false, a break is requested, or control
    transfers outside the loop. `(while)` evaluates its condition inside that
    scope, including the final false condition check.

    Defers are supported in loops, but should be used with care in hot loops:
    each iteration executes its own deferred expressions. Ordinary nested
    `(do)` scopes and `(defer)` follow their existing semantics.

    + `(break)` / `(break 1)` — Exit the nearest enclosing loop.
    + `(break N)` — Exit `N` enclosing loops. `N` must be a positive `u32`.
    + `(break N VALUE)` — Exit `N` enclosing loops and return `VALUE` from
      the outermost loop exited. Use `(break 1 VALUE)` for the nearest loop.
    + `(loop-break-depth)` / `(loop-break-depth 1)` — Return the number of
      active sequence scopes to exit the nearest loop.
    + `(loop-break-depth N)` — Return the number of scopes needed to exit
      `N` enclosing loops. Both operations fail if `N` is zero, has the
      wrong type, or exceeds the available enclosing loops.

    Thus `(break N)` exits the same scopes as
    `(leave (loop-break-depth N))`, and runs their deferred expressions.
    `(break)` and `(loop-break-depth)` are ordinary native functions, unlike
    the two loop special forms. They cannot reach through a user-defined
    function-call boundary to a loop belonging to the caller. A function’s
    own loops remain breakable; `(return)` and `(leave (fn-return-depth))`
    still unwind all the loops inside the current function.

    On normal completion, a loop returns the result of its final body
    evaluation, or `SYM_EMPTY` when no body ran. Without an explicit value,
    `(break)` and `(break N)` forward the previous sequence result.

    Like `(leave (loop-break-depth N) VALUE)`, `(break N VALUE)` carries
    its result through deferred cleanup. The caller can use the loop as
    an expression or read its result with `(last-val)` in the next step
    of a sequence. An explicit `empty` clears the result, so a subsequent
    `(last-val)` fails. As with other native calls, arguments are evaluated
    left to right before `(break)` checks the loop count.

    ```lisp
    (repeat (break 1 (+ 20 22)))
    (assert (== (last-val) 42))

    (repeat 3
      (while true (break 2 "found")))
    (assert (== (last-val) "found"))
    ```

    Invalid conditions, counts, or loop-control requests fail with source
    locations. A `(goto)` can jump **out of** loops and can target labels
    reachable inside a `(do)` or `(series)` body. A jump from outside the
    loop cannot enter its body.

    ```lisp
    (var "count" 0)
    (while (< count 5) (set "count" (+ count 1)))
    (assert (== count 5))

    (repeat 0 (fail "Unreachable"))

    (repeat 3
      (do
        (local "value" 1)
        (assert (== value 1))))

    (repeat
      (do
        (if (== count 8) (break))
        (set "count" (+ count 1))))

    (assert (== count 8))

    (fn "early-answer"
      (repeat 10
        (repeat 10
          (return 42))))
    (assert (== (early-answer) 42))
    ```

    See `examples/loops.lisp` and `examples/loops-functions.lisp` for
    depth calculations, multi-loop breaks, per-iteration defers, nested
    functions, recursion, and early returns.

  * Assertions and explicit evaluation failures

    + `(assert CONDITION [MESSAGE…])` — Succeeds when `CONDITION` is a nonzero
      numeric value. Optional arguments must evaluate to strings, and are
      concatenated **without separators** into an evaluation failure message
      when the condition is false.

    + `(assert (== 10 (+ 5 5)) "Arithmetic failed")` → Success

    + `(assert (== (+ 2 2) 5) "Two plus two should equal five")` →
      Evaluation failure with error message:
      `(assert) assertion failed: Two plus two should equal five`

    + `(assert (== (+ 2 2) 5))` →
      Evaluation failure with error message: `(assert) assertion failed`

    + `(assert false "Expected " (type s 3) " results")` →
      Evaluation failure with error message:
      `(assert) assertion failed: Expected 3 results`

    + `(assert false "" "")` →
      Evaluation failure with error message: `(assert) assertion failed`

    + `(fail [MESSAGE…])` — Always reports an evaluation failure. Each
      optional argument must evaluate to a string. Arguments are concatenated
      directly **without separators**. With no arguments or only empty strings,
      it reports `(fail) evaluation failed`.

    + `(fail "Something went wrong")` → Evaluation failure with message:
      `(fail) evaluation failed: Something went wrong`

    + `(fail "Expected " (type s 3) " items")` → Evaluation failure with
      message: `(fail) evaluation failed: Expected 3 items`

    + `(fail-poly [VALUE…])` — Like `(fail)`, but each message fragment
      is rendered as if native runtime `(stringify)` had been applied to it,
      without allocating the resulting strings. Accepts strings, numbers
      and arrays, concatenated without separators. Empty evaluation results
      and labels are not stringifiable. With no arguments or only empty
      textual fragments, it reports `(fail-poly) evaluation failed`.

    + `(fail-poly "Expected " 3 " items, got " (arr "a" "b"))` →
      Evaluation failure with message:
      `(fail-poly) evaluation failed: Expected 3 items, got ["a", "b"]`

    All three functions build their diagnostics directly in the
    evaluator’s fixed-size `ERR_MSG_SIZE` buffer, without allocating a joined
    string. Messages exceeding the buffer are truncated; each function’s
    diagnostic prefix consumes part of the buffer. In `(assert)` and `(fail)`,
    an embedded NUL terminates the entire visible diagnostic text. In
    `(fail-poly)`, it terminates only the affected standalone string fragment;
    subsequent fragments are still rendered. Quoted array elements preserve
    their full contents using escape sequences. All arguments are evaluated
    and validated before a failure is reported. `(fail-poly)` requires no
    GC-controlled or temporary host-side content allocations.

    All three are ordinary native functions. Their arguments are
    evaluated eagerly, including every `(assert)` message fragment even if
    the assertion succeeds. A dynamically constructed message can be made
    conditional by placing `(fail)` inside an `(if)` branch:

    ```lisp
    (var "limit" 4)
    (var "input" "Hello")
    (if (> (str-size input) limit)
      (fail "Input exceeds " (type s limit) " bytes"))
    ```

    On failure, Lispico reports the usual expression location and source
    excerpt, unlike `(exit)`, which terminates evaluation without reporting
    an evaluation failure. All three functions work through native `(call)`
    and `(apply)` dispatch.

  * Type inspection

    + Primitives and strings (`(type-of VALUE)`)
      + `(type-of 123)` → equals to `u32`
      + `(type-of -123)` → equals to `i32`
      + `(type-of 123.)` → equals to `f32`
      + `(type-of true)` → equals to `u32`
      + `(type-of false)` → equals to `u32`
      + `(type-of "foo")` → equals to `s`
      + `(var "foo" 123) (type-of foo)` → equals to `u32`
      + `(arr-new "foo" u32 16) (type-of foo)` → Evaluation failure
        (dereferenced `foo` array is not a primitive or a string)
      + `(type-of (if false 123))` → equals to `void`

    + Variables (`(kind-of "NAME")`)
      + `(kind-of "unknown")` → equals to `empty-kind`
        (useful for checking if variable is defined:
        `(if (== (kind-of "unknown") empty-kind) (println "Variable “unknown” is not defined"))`)
      + `(kind-of "u32")` → equals to `var-kind`
      + `(kind-of "+")` → equals to `native-fn-kind`
        (note that evaluator special form entities are not recognized as
        variables, so `(kind-of "do")` or `(kind-of "if")` would be equal to
        `empty-kind`)
      + `(label "foo") (kind-of "foo")` → equals to `label-kind`
      + `(fn "foo" 1) (kind-of "foo")` → equals to `label-kind`
        (a function’s public name refers to its `_FN_foo` label for
        introspection; `(kind-of "_FN_foo")` gives the same result)
      + `(arr-new "foo" u32 16) (kind-of "foo")` → equals to `arr-kind`
        (you can check that a variable is an array of `u32`:
        `(assert (and (== (kind-of "foo") arr-kind) (== (arr-type "foo") u32)) "Must be an array of u32")`)

  * Runtime textual value representation

    + `(stringify VALUE)` — Return the textual representation of one scalar
      value or array, without the type and symbol-kind annotations of `show`.

      + Numbers (`u32`, `i32`, `f32`) use the same formatting as `(type s)`.
      + Strings are returned unchanged if their visible bytes contain no
        NUL. Otherwise, the result is a read-only view of the bytes before
        the first NUL, retaining the original backing allocation. No copy
        or runtime allocation is needed in either case. Apply `(copy)` to
        the result when an independent mutable string is needed.
      + Arrays are represented as `[VALUE, VALUE, …]`, using the same
        numeric formatting for their elements. String elements are quoted
        and escaped, including all bytes after an embedded NUL. An empty
        array is represented as `[]`.
      + Empty evaluation results, labels and unsupported values cause
        evaluation failure.

      ```lisp
      (stringify 0xFF) ; "255"
      (stringify "hello\0world") ; "hello"
      (stringify (arr 1 2 3)) ; "[1, 2, 3]"
      (stringify (arr "aa" "bb")) ; "[\"aa\", \"bb\"]"
      (stringify (arr "a\0b")) ; "[\"a\\0b\"]"
      ```

      Numbers and arrays produce one GC-controlled string allocation. The
      result is rendered directly into that allocation, without an
      intermediate representation on the host heap. String views use the
      same backing-storage and ownership rules as `str-take`. The original
      string’s size and contents remain unchanged.

      `stringify` is intended for text. For an exact byte-preserving scalar
      string conversion, use `(type s)`. The runtime `stringify` function is
      independent of the parse-time function of the same name.

  * Debug value representation

    + `(show VALUE)` — Return a string containing the same debug representation
      used by the executable’s final-result printer, without writing to stdout.

      + `(show empty)` → `"SYM_EMPTY"`
      + `(show 123)` → `"SYM_VARIABLE(TYPE_U32(123))"`
      + `(show "hello")` → `"SYM_VARIABLE(TYPE_STRING(\"hello\"))"`
      + `(show (arr 1 2))` → `"SYM_ARRAY(ARRAY(TYPE_U32, [1, 2]))"`

      String contents are escaped using the existing `show_` renderers,
      including embedded NUL bytes. Labels are shown as `SYM_LABEL(INDEX)`,
      where `INDEX` is an internal expression index that may change when
      the source changes.

      The resulting string belongs to Lispico’s managed runtime allocations;
      it can be stored in a variable and later collected by `(gc)` when unused.

- Dynamic function invocation

  `(call FUNCTION-NAME ARG…)` evaluates `FUNCTION-NAME` to a string,
  looks up a user-defined `_FN_` label first, then a native function,
  and invokes it with the remaining evaluated arguments.
  The function’s result becomes the result of `(call)`:

  ```lisp
  (call "str-size" "hello") ; Returns 5
  (call (str "print" "ln") "Hello!") ; Prints Hello!
  (var "fn" "println")
  (call fn "Hello again!")
  ```

  The name must refer to a registered user-defined pseudo-function or an
  existing native function (`SYM_NATIVE_FUNCTION`). All arguments are evaluated
  eagerly, so `(call)` **cannot invoke the evaluator’s
  [special forms](#special-forms)** such as `(if)` or `(do)`.
  An undefined or non-callable name causes an evaluation failure.

  `(apply FUNCTION-NAME [FIXED-ARG…] ARRAY)` invokes a function like `(call)`,
  but expands the elements of its final array into individual arguments.
  The final array is required; fixed arguments are optional.

  ```lisp
  (apply "+" 10 20 (arr 1 2 3)) ; Equivalent to (call "+" 10 20 1 2 3)
  (apply "str" "hello" (arr " " "world")) ; Returns "hello world"

  (arr-new "empty-tail" u32 0)
  (apply "+" 10 20 empty-tail) ; Equivalent to (call "+" 10 20)
  ```

  The function name, fixed arguments, and final array are evaluated from
  left to right before invocation. The array must be an evaluated `SYM_ARRAY`;
  its elements are passed in order, preserving their element types and string
  lengths, including embedded `\0` bytes. Fixed arguments may have different
  types from the array elements. Only the final array is expanded; preceding
  arrays remain ordinary arguments.

  Expanded calls share `EVAL_ARG_CAPACITY` (currently `32`) with ordinary
  calls, counting the function name as one argument. Exceeding that limit
  causes an evaluation failure. No dynamically growing argument storage is
  used. Empty arrays are allowed and contribute no arguments.

  `(apply)` reuses `(call)` dispatch, including user-defined pseudo-functions,
  native functions, return values, and error behavior. It cannot invoke
  evaluator special forms. String elements are not independently copied by
  the expansion itself; ordinary callee argument-binding semantics still
  apply, and the expanded values remain GC-rooted during invocation.

- <a id="special-forms"></a>Special forms

  Most stdlib functions live in a shared variable namespace, but there are a few
  special evaluator forms (exceptions to this rule):

  - `(do)`
  - `(series)`
  - `(with-context)`
  - `(if)`
  - `(and)`
  - `(or)`
  - `(while)`
  - `(repeat)`
  - `(leave)`
  - `(return)`
  - `(defer)`
  - `(fn)`

- Comments

  Conventional LISP comments:

  * `; Arbitrary text until the end of a line`
  * `#| Arbitrary inline or multiline comment text |#` (may be nested)

- To pass input values to a program from C, populate the symbols table using
  the settings callback passed to `evaluate()`. The desktop host also accepts
  command-line variables and arrays.
  See [reusing an interpreter](#reusing-an-interpreter)
  and the [command-line interface](#command-line-interface).

- <a id="shebang-support"></a>Shebang support

  The parser recognizes a shebang (`#!`) only at the very beginning of the
  source file. The entire first line is ignored.

  Example: `#!/usr/bin/env lispico`

  This allows Lispico programs to be executed directly as scripts when the
  source file is executable and `lispico` is available through `PATH`.

  Shebang lines count toward source line numbering for parser errors.

- <a id="parse-time-includes"></a>Parse-time includes

  Lispico programs can insert expressions from other source files with
  `(include PATH-EXPR)`. The path is a parse-time expression
  resolving to a nonempty string without embedded NUL bytes. The include
  is expanded during parsing, not evaluation. For example, if
  `lib/arguments.lisp` contains the expressions `2`, `3`, and `4`:

  ```lisp
  (+ 1 (include "lib/arguments.lisp") 5) ; Equivalent to (+ 1 2 3 4 5)
  ```

  An include contributes **zero or more sibling expressions** at its exact
  location, anywhere the parser accepts expressions: top-level programs,
  `(do)` bodies, nested lists, and argument lists. No wrapper expression or
  implicit scope is introduced. An empty file contributes zero expressions;
  an included file must contain complete, independently parseable expressions
  (not half of an open list). Ordinary scope and evaluation rules apply to the
  resulting expression sequence, including restrictions on where `(fn)` may
  execute.

  Relative paths are resolved against the **containing source file’s
  directory**, including inside nested includes, regardless of the current
  working directory. When the main source is stdin (`-` or `/dev/stdin`),
  includes in that source are relative to the current working directory.
  Absolute paths are also accepted. String escapes follow the normal Lispico
  string syntax; empty paths and embedded null bytes are rejected. For example,
  `(include (str "lib/" "arguments.lisp"))` computes the path during parsing.
  The path may also refer to a definition or a macro argument.

  Repeated includes produce repeated expressions, just like copying the same
  source text more than once. Circular includes are parsing errors. The POSIX
  desktop parser detects cycles in the **active include chain** using the
  opened file’s filesystem identity (`st_dev` and `st_ino`), including cycles
  through symbolic or hard links; an earlier, completed include does not
  prohibit including the same file again. There are no namespaces, module
  caches, or runtime include operations.

  The desktop interpreter invokes `parse_source_with_includes_diagnostic()`
  (declared in `src/parse.h`) for structured parsing errors. The simpler
  `parse_source_with_includes()` entry point remains available without the
  additional diagnostics output. The original in-memory `parse_source()` remains
  available without filesystem expansion. Both share the existing expression
  storage. Source maps are **optional**: with source mapping enabled, each
  included source receives its own ID and its buffer is retained in
  `SourceRegistry` until `clean_source_registry()`. With `--no-source-map`,
  included buffers are freed immediately after parsing and no source registry
  is required. The parsed expressions do not store source text or paths.

  Includes that cannot be opened, contain invalid syntax, exceed the source
  capacity, or form a cycle cause a parsing failure. With source mapping
  enabled, both parsing and evaluation failures identify the actual source
  path, line, and column, and render an excerpt from that file. Parsing errors
  at end-of-file display the final line (including an empty trailing line).
  An error in an included file is followed by an `Included from` trace, from
  its immediate includer outward to the main script. Each include occurrence
  has its own ancestry, even when the same file is included multiple times.
  If a parsing include chain exceeds the diagnostic buffer, Lispico retains
  complete trace lines and reports that additional include sites were omitted.

  Include traces for **parsing errors** do not require source maps: they are
  collected as recursive parsing unwinds, before the included source buffers
  are released. With `--no-source-map`, parsing diagnostics still report the
  source pathname, location, and include chain without an excerpt. Evaluation
  errors without source mapping continue to report expression indices rather
  than source locations. Include provenance and source text are diagnostic
  metadata only and are not embedded in the expression representation.

  For example, if `main.lisp` includes `lib/helpers.lisp`, which includes
  `lib/broken.lisp`, an evaluation error in the latter is displayed as:

  ```text
  [FAIL] Evaluation failed: lib/broken.lisp:1:6: Undefined variable
  1 | (+ 1 missing)
    |      ↑
  Included from lib/helpers.lisp:2:1
  Included from main.lisp:1:1
  ```

  Repeated includes expand again by default. A file can opt into suppressing
  later inclusions using `(instruction "include-once")`; see
  [parse-time extensions](#parse-time-extensions).

- <a id="file-io"></a>File I/O

  These functions are implemented in the optional desktop module
  `src/stdlib-file-io.{c,h}`. To enable them in a host application, include
  `src/stdlib-file-io.h` and call `POPULATE_STDLIB_FILE_IO()` when registering
  native functions. The desktop `interpreter.c` registers all these
  automatically.

  * `(file-exists FILENAME)` — Return a `u32` boolean indicating whether a
    filesystem path exists.

    + Returns `true` for existing files and directories, and for symbolic links
      whose targets exist. Returns `false` for missing paths, dangling symbolic
      links, and paths that cannot be accessed or resolved.
    + Uses `stat()`: this is an existence check, not a check that the path is
      a regular file or can be opened for reading or writing.

  * `(file-type FILENAME)` — Return a `u32` identifying a filesystem object,
    retaining whether the path is a symbolic link.

    + Uses `lstat()` to inspect the path itself. For symbolic links, uses
      `stat()` to classify the target. No file contents are read.
    + On the first successful call, lazily defines these `u32` variables:
      - `file-type-other` = `0`: Device, FIFO, socket, or another special object.
      - `file-type-does-not-exist` = `1`: Path does not exist.
      - `file-type-file` = `2`: Regular file.
      - `file-type-dir` = `3`: Directory.
      - `file-type-symlink-dead` = `4`: Symlink with a missing target.
      - `file-type-symlink-file` = `5`: Symlink to a regular file.
      - `file-type-symlink-dir` = `6`: Symlink to a directory.
      - `file-type-symlink-other` = `7`: Symlink to a special object.
    + Existing variables with those names are not overwritten. Like the
      read-file status constants, they are constant-ish, not immutable.
    + Missing paths (`ENOENT` or `ENOTDIR`) return `file-type-does-not-exist`.
      For symbolic links, a missing target returns `file-type-symlink-dead`.
      Permission errors, symbolic link loops, and unexpected filesystem errors
      cause evaluation failure rather than returning an inaccurate file type.

  * `(read-file FILENAME [MAX_BYTES])` — Read a file or stream and return its
    contents as a Lispico string, optionally limited to `MAX_BYTES` bytes
    (`u32`).

    + Opens the filename in binary mode, preserving arbitrary bytes (including
      embedded NULs). The final `String.length` is the exact byte count.
    + Uses the size of a regular file as an initial allocation hint. For pipes,
      `/dev/stdin`, and other streams without a usable size, it starts with a
      small buffer and grows it geometrically until EOF.
    + Without `MAX_BYTES`, the entire input is consumed, as before, and no
      status variables are created or updated.
    + With `MAX_BYTES`, the result contains at most that many bytes (excluding
      the trailing NUL terminator). Reading stops at the limit, even for pipes
      and `/dev/stdin`. A limit of `0` is valid and returns an empty string.
    + A bounded read checks one byte beyond its limit to distinguish an exact
      EOF from truncation. For `/dev/stdin`, this byte is pushed back so a later
      read can consume it. The lookahead may block if the stream is still open
      and has not supplied another byte or EOF.
    + After every **successful bounded read**, these `u32` variables exist:
      - `read-file-status-ok` = `0`: EOF reached; input fully consumed.
      - `read-file-status-truncated` = `1`: input had more bytes than the limit.
      - `read-file-status`: status of the last successful bounded read.
      They are initialized lazily on the first bounded read. A failed read
      does not update the status. Note that `read-file-status-*` variables are
      written only when they are not defined (user can override their values,
      write them before first bounded `(read-file)` call, basically free to
      break it, they won’t be restored to the correct values in this case).
    + The resulting buffer is transferred directly to the evaluator’s runtime
      allocation tracker, without copying the complete file a second time.
    + An empty file produces an empty string. Reading a stream such as
      `/dev/stdin` without a limit continues until EOF; it may block while
      waiting for input.
    + Open, read, allocation, and close errors cause evaluation failure.

  * `(write-file FILENAME CONTENT…)` — Concatenate and write one or more
    string fragments to a file or stream, with no separators.

    + Requires a filename and **at least one** string content argument.
      All arguments are evaluated eagerly; every content argument is validated
      before the destination is opened, so a later type error cannot truncate
      an existing file or emit partial output.
    + Opens the filename in binary mode, **creating or truncating** the file.
      Existing contents are lost when opening succeeds.
    + Streams each fragment in chunks of at most 4096 bytes, preserving
      embedded NULs and writing exactly `String.length` bytes per fragment.
      No combined content allocation is needed; temporary filename storage
      may still be necessary for a non-NUL-terminated filename view.
    + Checks short writes and `fclose()` errors, including buffered output
      failures. A failure may leave a partially written file behind.
    + Supports `/dev/stdout`, `/dev/stderr`, and other writable device files.
    + Returns an empty evaluation result (`SYM_EMPTY`) on success, like the
      printing functions.

  * `(append-file FILENAME CONTENT…)` — Like `(write-file)`, but opens the
    destination in binary append mode, preserving existing contents and
    creating the file if it does not exist (similar to Bash’s `>>`).

    + Uses the same argument validation, chunked output, stream handling,
      error handling and empty evaluation result as `(write-file)`.
    + An empty content string leaves an existing file unchanged, or creates
      an empty file if it does not exist.
    + A write failure may leave partially appended contents behind.

  * `(write-file-chars FILENAME BYTE…)` and
    `(append-file-chars FILENAME BYTE…)` — Write raw `u32` bytes (0–255)
    without constructing an intermediate string. Embedded NULs and all
    other byte values are preserved.

  * `(write-file-poly FILENAME VALUE…)` and
    `(append-file-poly FILENAME VALUE…)` — Write each value using the native
    runtime `stringify` representation, without materializing the resulting
    strings. Numbers and arrays are formatted directly into the stream;
    standalone strings stop at their first NUL, while string elements in
    arrays are quoted and escaped in full.

    ```lisp
    (write-file-chars "data.bin" 0x01 0x00 0xFF)
    (append-file-poly "output.txt" "Values: " (arr 1 2 3) "\n")
    ```

    Like the original file writers, the `*-chars` and `*-poly` variants
    require at least one content argument in addition to the filename,
    validate every argument before opening the destination, write without
    separators, report I/O failures, and return `SYM_EMPTY`. They do not
    allocate content buffers. A temporary host-side filename copy or stdio
    buffer may still be required. Use the original writers or `*-chars`
    when arbitrary binary bytes, including embedded NULs, must be preserved.

  * Binary numeric files (`stdlib-file-io-bytes`)

    | Byte order    | Create or truncate    | Create or append       |
    | ---           | ---                   | ---                    |
    | Native        | `write-file-bytes`    | `append-file-bytes`    |
    | Little-endian | `write-file-bytes-le` | `append-file-bytes-le` |
    | Big-endian    | `write-file-bytes-be` | `append-file-bytes-be` |

    Each function takes a filename followed by one or more numbers or
    numeric arrays. Mix `u32`, `i32` and `f32` freely. Each number contributes
    four bytes in the selected byte order, preserving all 32 bits. Arrays
    contribute only their visible elements, in order. There are no headers,
    separators, length prefixes or trailing newlines.

    ```lisp
    (write-file-bytes-le "audio.f32le" 0.0 (arr 0.25 -0.25))
    (append-file-bytes-le "audio.f32le" 0.0)
    ```

    This produces four floating-point samples (16 bytes). An empty numeric
    array is a valid argument. On its own it creates or truncates a file
    in write mode and preserves existing contents in append mode.

    The writers validate every argument before opening the file. A later
    I/O error can leave partial output. Success returns `SYM_EMPTY`.
    For `/dev/stdout` and `/dev/stderr`, the writers lock the corresponding
    standard stream for the whole call and flush it without closing it.

    Both desktop interpreters register all six functions. Custom hosts
    can include `src/stdlib-file-io-bytes.h` and call
    `POPULATE_STDLIB_FILE_IO_BYTES()` or select groups with
    `POPULATE_STDLIB_FILE_IO_BYTES_NATIVE()`,
    `POPULATE_STDLIB_FILE_IO_BYTES_LE()` and
    `POPULATE_STDLIB_FILE_IO_BYTES_BE()`. The module uses the file helpers
    in `stdlib-file-io.c` and the serializer in `stdlib-output-bytes.c`.
    Binary printing and file writing can be enabled independently.
    To omit the binary file writers from a desktop build, compile with
    `-DLISPICO_NO_FILE_IO_BYTES` and omit `src/stdlib-file-io-bytes.c`.

  All these functions require a nonempty string filename without embedded NUL
  bytes. Non-NUL-terminated slices are accepted through the host-side `CString`
  conversion helper. File I/O is not sandboxed: filesystem permissions and
  accessible paths are determined by the host process.

  Examples:

  ```lisp
  (assert (file-exists "notes.txt"))
  (assert (== (file-type "notes.txt") file-type-file))
  (var "contents" (read-file "notes.txt"))
  (var "prefix" (read-file "notes.txt" 1024))
  (if (== read-file-status read-file-status-truncated)
    (println "Only the first 1024 bytes were read"))
  (write-file "backup.txt" contents)
  (append-file "backup.txt" "\nEnd of backup\n")
  (write-file "/dev/stdout" "Hello" " from " "Lispico!\n")
  ```

  To read piped input, supply a source file to the interpreter so stdin remains
  available to the script, then use `(read-file "/dev/stdin")` inside it.

- <a id="tty-functions"></a>TTY (interactive terminal input)

  POSIX desktop terminal support is implemented in the optional module
  `src/stdlib-tty.{c,h}`. To enable it in a host application, include
  `src/stdlib-tty.h` and call `POPULATE_STDLIB_TTY()` when registering native
  functions. The desktop `interpreter.c` registers these functions as
  extensions, **not** as part of the platform-independent `populate_stdlib()`.
  This module uses `termios`, `poll()`, `read()`, and `ioctl(TIOCGWINSZ)`;
  it is not implemented for Raspberry Pi Pico yet.

  * `(tty-enable)` — Configure standard input for character-at-a-time terminal
    input, without input echo or the need to press Enter. Returns `empty`.

    + Requires stdin to be a TTY. Stores its prior terminal attributes and
      disables `ICANON`, `ECHO`, and `ECHONL`. `VMIN=0` and `VTIME=0` ensure
      individual reads do not block independently of the polling timeout.
    + This is **noncanonical/no-echo** mode, not full raw mode: normal signal
      processing (including Ctrl+C) and other terminal input transformations
      remain in effect.
    + A repeated call while enabled is a successful no-op. The terminal mode
      is process-wide and shared by parallel interpreter instances; nested
      enable/disable ownership is not tracked.

  * `(tty-disable)` — Restore stdin’s saved attributes from the last successful
    `(tty-enable)`. Returns `empty`, including when already disabled.

    + Terminal state is also restored on **normal process exit** with
      `atexit()`, as a fallback for programs that omit `(tty-disable)`.
      Use `(defer (tty-disable))` to restore it as soon as the game loop ends.
    + **No POSIX signal handlers are installed.** Abrupt termination (for
      example, default SIGINT handling or a crash) does not run `atexit()`;
      the user may have to run `stty sane` to repair the shell terminal.

  * `(tty-read-byte)` — Block until a byte is received from standard input,
    returning its `u32` value in the range 0–255 (including NUL = 0). A
    terminal I/O error causes an evaluation failure.

  * `(tty-read-byte TIMEOUT_MS VARIABLE_NAME)` or
    `(tty-read-byte VARIABLE_NAME TIMEOUT_MS)` — Read one byte with a timeout
    and store it in an existing named **mutable `u32` variable**.

    + `TIMEOUT_MS` must be a `u32`. `0` polls immediately; a positive timeout
      waits up to that many milliseconds. Interrupted polls resume without
      resetting the overall deadline.
    + `VARIABLE_NAME` is a string naming an existing variable, including a
      visible scoped local. Undefined names, frozen symbols, arrays, and
      variables of types other than `u32` cause evaluation failures.
    + Returns `true` (`u32` 1) **only if** a byte was received and written.
      Returns `false` (`u32` 0) on timeout and **does not modify** the
      destination. Both argument orders are equivalent.
    + Neither form allocates GC-managed memory, and neither uses `empty` to
      represent a normal input timeout.
    + Requires `(tty-enable)` first; read errors and terminal hangups fail.
    + An arrow key typically produces multiple bytes, such as ESC, `[`, `A`.
      For simple games, WASD keys avoid escape-sequence parsing.
    + Reads and terminal mode changes are process-wide and serialized with
      stdin’s `flockfile()` lock; a waiting `(tty-read-byte)` holds this lock.
    + Don’t mix this API with independently buffered reads of the same stdin
      descriptor, such as `(read-file "/dev/stdin")`.

    Example of a nonblocking, allocation-free input poll:

    ```lisp
    (var "key" 0)
    (if (tty-read-byte "key" 0)
      (println "Received byte: " key))
    ```

  * `(tty-size ARRAY_NAME)` — Query the current terminal size and update the
    first two elements of an existing named **mutable `u32` array of length
    at least 2**. Index 0 receives the number of columns; index 1 receives
    the number of rows (think of X and Y). All remaining elements are preserved.

    + Accepts both ordinary and scoped local array names, e.g.
      `(tty-size "dimensions")`. Frozen symbols and immutable array
      references cannot be modified.
    + Does **not** allocate a new array or any GC-managed memory, and returns
      `empty` on success.
    + Prefers an attached stdout terminal; if stdout is redirected, falls
      back to stdin and then stderr. Does not require `(tty-enable)`.
    + Reports failure when no standard stream is a terminal or when the
      terminal cannot report nonzero dimensions.
    + To detect terminal resizing, poll `(tty-size)` in your game loop and
      compare its results with the previously observed dimensions. No
      SIGWINCH handler is registered.

  For an interactive demo that exercises all four functions, see
  `examples/interactive/tty-keys.lisp`. For example:

  ```lisp
  (arr-new "dimensions" u32 4)
  (tty-size "dimensions") ; Updates only elements 0 and 1

  (tty-enable)
  (do
    (defer (tty-disable))
    (local "key" (tty-read-byte))
    (println "Received byte: " key))
  ```

- <a id="environment-variables"></a>Environment variables

  These two functions are provided by the optional desktop module
  `src/stdlib-env-var.{c,h}`. A host application enables them by including
  `src/stdlib-env-var.h` and calling `POPULATE_STDLIB_ENV_VAR()` when
  populating native functions (as `interpreter.c` does).

  * `(has-env-var STRING)` — Return a `u32` boolean indicating whether an
    environment variable exists. A variable set to an empty string counts as
    set, so this returns `true` even when its value is `""`.

  * `(read-env-var STRING [STRING])` — Read an environment variable as a string.
    The second argument is an optional default string.

    + If the variable exists and is nonempty, return its value.
    + If it exists but is empty, return `""` when no default is provided, or
      return the default when one is provided.
    + If it does not exist, return the default when provided; otherwise fail
      evaluation.
    + This matches Bash `${NAME:-default}` behavior, without modifying the
      process environment (unlike `${NAME:=default}`).
    + The name must be a nonempty string without `=` or embedded NUL bytes.
      String slices are accepted even when they are not NUL-terminated.
      The default, when provided, must be a string, including when it is not
      needed. Returned strings are copied into interpreter-owned storage.

  Example:

  ```lisp
  (has-env-var "HOME")
  (var "home" (read-env-var "HOME" "/"))
  (var "editor" (read-env-var "EDITOR" "vi"))
  ```

  ### C-string conversion for host applications

  The host-side `src/c-string.{c,h}` module defines `CString`, a
  NUL-terminated pointer with `length` and an `owned` marker. Its functions
  operate on a Lispico `String`, not a new Lispico value kind:

  - `string_to_c_string(source, &result)` borrows the original pointer when
    `nul_terminated` is true, or allocates `length + 1` bytes and appends a
    terminator when the visible slice is not terminated. A zero-initialized
    empty string borrows the empty C string. Conversion failure returns false.
  - `clean_c_string(&result)` wipes and frees only host-owned buffers, then
    clears the descriptor. It is safe to call for borrowed strings.

  A borrowed pointer remains valid only while the source’s backing storage
  remains alive. A caller-owned conversion must be cleaned up, including on
  failure paths. This temporary host allocation is **not** registered with
  Lispico’s runtime GC. Embedded NUL bytes are preserved by conversion, so
  filenames and environment variable names must still be validated separately
  before being passed to the corresponding C APIs.

  ```c
  CString converted = {0};
  if (!string_to_c_string(value.as.string, &converted)) {
    // Handle invalid storage or allocation failure.
  } else {
    // Use `converted.data` while its backing memory is valid.
    clean_c_string(&converted);
  }
  ```

- <a id="sleep-functions"></a>Sleep functions

  * `(sleep-s SECONDS)` — Sleep for the specified number of seconds.
  * `(sleep-ms MILLISECONDS)` — Sleep for the specified number of milliseconds.
  * `(sleep-us MICROSECONDS)` — Sleep for the specified number of microseconds.

  * Semantics and behavior

    + All three functions accept `u32`, `i32`, and `f32` numeric values.

    + Fractional values are supported and converted into the corresponding
      duration.

      Examples:
      + `(sleep-s 0.5)` → Sleep for approximately 500 milliseconds
      + `(sleep-ms 1.5)` → Sleep for approximately 1500 microseconds
      + `(sleep-us 1.5)` → Sleep for approximately 1500 nanoseconds

    + Zero durations are allowed and do not cause an intentional delay.

    + Negative values, non-finite values, and durations exceeding the supported
      range cause an evaluation failure.

    + The maximum supported duration is `UINT32_MAX` seconds.

    + Sleep functions forward the last successfully evaluated value without
      replacing it with the sleep duration or an empty result. If no previous
      nonempty evaluation result is available, they return `SYM_EMPTY`.

      For example, `123 (sleep-ms 0.5)` returns `123` as its final value.

    + Sleep functions suspend the executing thread. Actual elapsed time may be
      longer than requested due to operating system scheduling and timer
      resolution.

    + The initial implementation uses POSIX `nanosleep()` on desktop systems
      and resumes sleeping when interrupted by signals.

      **TODO** Raspberry Pi Pico support will be implemented separately.

- <a id="monotonic-time"></a>Monotonic time

  The optional POSIX desktop module `src/stdlib-time.{c,h}` provides
  `(monotonic-ms)`. Host applications can include `src/stdlib-time.h` and
  register `POPULATE_STDLIB_TIME()`. The desktop `interpreter.c` registers it
  alongside the other platform-specific extensions, not in the core stdlib.

  * `(monotonic-ms)` — Return whole milliseconds from `CLOCK_MONOTONIC`
    as a `u32`. Accepts no arguments, and makes no GC-managed allocations.

    + The timestamp is an arbitrary monotonic clock reading, not Unix time.
      It has millisecond units, but actual timer resolution depends on the
      platform. Sub-millisecond fractions are truncated.
    + The result contains the low 32 bits of the millisecond count, so it
      wraps approximately every 49.7 days (`2^32` milliseconds).
    + Subtract two `u32` timestamps to measure elapsed time across a wrap,
      provided the actual interval is shorter than one full wrap period.
    + A failed OS clock read reports an evaluation failure.
    + POSIX `clock_gettime(CLOCK_MONOTONIC, …)` is used on desktop systems.
      **TODO** Raspberry Pi Pico timing support will be implemented separately.

    ```lisp
    (var "started" (monotonic-ms))
    (sleep-ms 20)
    (var "elapsed" (- (monotonic-ms) started))
    (assert (>= elapsed 20))
    ```

* <a id="leaving-sequences"></a>Leaving sequences early

  + `(leave [COUNT [VALUE]])` — Immediately terminates one or more active
    `(do)` sequences, optionally forwarding an explicit resulting value.

  + `(leave)` is an evaluator special form, not an ordinary native function.

  + `COUNT` is an optional evaluated expression that must produce a `u32` value.

    + When omitted, `COUNT` defaults to `1`, terminating the nearest `(do)`.
    + A positive `COUNT` terminates exactly that many enclosing `(do)`
      sequences.
    + `COUNT` greater than `(depth)` causes an evaluation failure.
    + `COUNT` equal to `0` causes an evaluation failure.

  + `VALUE` is an optional evaluated expression, allowed only when `COUNT` is
    provided. Its result can be any datum, including `empty`. `COUNT` is
    validated before evaluating `VALUE`.

  + `(leave)` requires at least one active `(do)` sequence. Calling it at the
    top level causes an evaluation failure.

  + Expressions following `(leave)` in any terminated sequence are skipped.
    Evaluation resumes after the outermost terminated `(do)` expression.

  + Without `VALUE`, `(leave)` preserves the last successfully evaluated value.
    If there is no previous nonempty value, the resulting value is `SYM_EMPTY`.
    When `VALUE` is provided, its result replaces the previous value and is
    forwarded through all terminated sequences. For example,
    `(leave 1 (last-val))` is equivalent to `(leave 1)`.

  + `(leave)` can be used inside `(if)`, `(and)`, `(or)`, and native function
    arguments. It interrupts the current expression and propagates through
    the requested number of enclosing `(do)` sequences.

  + If evaluating `VALUE` triggers another `(leave)`, the inner `(leave)`
    interrupts the outer one before it can initiate its own leave. Only the
    inner leave count and resulting value take effect; the counts are not
    combined.

  + `(depth)` is restored as each sequence is terminated.

  + Examples:

    ```lisp
    ; Leave only the nearest sequence
    (do
      (leave)
      (println "Never printed"))

    ; Return an explicit value from the nearest sequence
    (assert (== (do
      (leave 1 (+ 20 22))
      (println "Never printed")) 42))

    ; The inner (leave) interrupts the outer (leave)
    (assert (== (do
      (leave 1 (leave 1 100))
      200
    ) 100))

    ; Leave two nested sequences
    (do
      (do
        (leave 2)
        (println "Never printed"))
      (println "Also never printed"))

    (println "Evaluation continues here")

    ; Leave all active sequences
    (do
      (do
        (do
          (leave (depth))
          (println "Never printed"))))
    ```

  + An implicit loop-iteration scope counts as an ordinary sequence scope,
    so `(leave (loop-break-depth N))` can exit N enclosing loops.

  + `(leave)` differs from `(goto)` and `(exit)`:
    + `(leave)` terminates the requested number of enclosing `(do)` sequences.
    + `(goto)` transfers evaluation to a registered label.
    + `(exit)` terminates evaluation of the entire program.

* Returning from functions

  + `(return [VALUE])` — Leave the current user-defined function, unwinding
    every scope belonging to that invocation without leaving caller scopes.

  + `(return)` returns `SYM_EMPTY`, rather than forwarding a previous value.
    `(return VALUE)` evaluates and returns the value once. Both forms run
    pending deferred expressions and clean up locals through normal scope exit.

  + `(return)` requires an active user-defined function call and accepts at
    most one argument. It is an evaluator special form, not a native function.
    See the user-defined function section and `examples/return.lisp`.

* <a id="deferred-expressions"></a>Deferred expressions

  + `(defer EXPR)` — Registers an expression to be evaluated when the nearest
    enclosing `(do)` sequence terminates.

  + `(defer)` is an evaluator special form, not an ordinary native function.

  + `(defer)` takes exactly one expression. The expression is not evaluated
    during registration; it is evaluated when its enclosing `(do)` terminates.

  + Calling `(defer)` outside an active `(do)` sequence causes an evaluation
    failure.

  + Semantics and behavior

    + Deferred expressions belong to the particular active `(do)` sequence in
      which they were registered.

      Example: `(do (defer (println "Outer")) (do (defer (println "Inner"))))`
      prints `Inner`, then `Outer`.

    + Multiple deferred expressions execute in reverse registration order
      (last-in, first-out; LIFO).

      Example: `(do (defer (println "First")) (defer (println "Second")))`
      prints `Second`, then `First`.

    + Deferred expressions execute when their sequence terminates:
      + After normal completion of the sequence.

        Example: `(do (defer (println "Cleanup")) 123)` prints `Cleanup`
        after evaluating `123`.

      + When `(leave)` terminates the sequence.

        Example: `(do (defer (println "Cleanup")) (leave))` prints `Cleanup`.

      + When `(goto)` transfers evaluation outside the sequence.

        Example:

        ```lisp
        (var "counter" 0)
        (label "outside")
        (if (== counter 0)
          (do
            (defer (println "Cleanup"))
            (set "counter" 1)
            (goto outside)))
        ```

        Prints `Cleanup` before jumping to `outside`.

      + When `(exit)` terminates program evaluation.

        Example: `(do (defer (println "Cleanup")) (exit 0))` prints `Cleanup`
        before exiting.

      + When an evaluation failure causes the sequence to terminate.

        Example: `(do (defer (println "Cleanup")) (assert false))` prints
        `Cleanup` before reporting the evaluation failure.

    + A `(goto)` does not trigger deferred expressions unless it causes their
      enclosing `(do)` sequence to terminate. Jumps within the same active
      sequence preserve its registered deferred expressions until the sequence
      eventually exits.

      Example:

      ```lisp
      (var "counter" 0)
      (do
        (defer (println "Cleanup"))
        (label "again")
        (set "counter" (+ counter 1))
        (if (< counter 3) (goto again)))
      ```

      Prints `Cleanup` only once, after the third iteration.

    + When multiple nested sequences terminate, deferred expressions execute
      from the innermost sequence outward. Within each sequence, they execute
      in LIFO order.

      Example:

      ```lisp
      (do
        (defer (println "Outer 1"))
        (defer (println "Outer 2"))
        (do
          (defer (println "Inner 1"))
          (defer (println "Inner 2"))))
      ```

      Prints `Inner 2`, `Inner 1`, `Outer 2`, `Outer 1`.

    + Deferred expressions use the values of variables at execution time,
      not at registration time. Variables are not captured or copied.

      Example:

      ```lisp
      (var "counter" 1)
      (do
        (defer (println counter))
        (set "counter" 2))
      ```

      Prints `2`, not `1`.

    + `(defer)` registration preserves the last successfully evaluated value.
      If no previous nonempty value is available, it returns `SYM_EMPTY`.

      Example: `(do 123 (defer (println "Cleanup")))` returns `123`, while
      `(do (defer (println "Cleanup")))` returns `SYM_EMPTY` if there was no
      previous nonempty value.

    + The resulting values of deferred expressions are discarded. They do not
      change the sequence’s returned value, the forwarded value of `(leave)`,
      or the result and exit code of `(exit)`.

      Examples:
      + `(do 123 (defer 456))` returns `123`.
      + `(do 123 (defer 456) (leave))` returns `123`.
      + `(do (defer 456) (leave 1 123))` returns `123`.
      + `(do (defer 456) (exit 0 123))` exits with code `0` and result `123`.

    + Deferred expressions execute while their enclosing `(do)` sequence is
      still active, before its `(depth)` decreases.

      Example:

      ```lisp
      (do
        (defer (println (depth))))
      (println (depth))
      ```

      Prints `1`, then `0`.

    + All registered deferred expressions are attempted, even if one fails.
      If evaluation had already failed, the original failure is preserved.
      Otherwise, the first deferred failure causes evaluation to fail.

      Example:

      ```lisp
      (do
        (defer (println "Still executed"))
        (defer (assert false "Deferred failure")))
      ```

      `Still executed` is printed even though the other deferred expression
      fails.

      If the body had already failed, for example:

      ```lisp
      (do
        (defer (assert false "Deferred failure"))
        (assert false "Original failure"))
      ```

      The original failure is preserved.

    + Deferred expressions must not transfer control outside themselves using
      `(leave)`, `(goto)`, or `(exit)`. Such attempts cause an evaluation
      failure. Control flow contained within a nested `(do)` created by the
      deferred expression is allowed.

      Example of invalid control flow:

      ```lisp
      (do
        (defer (leave)))
      ```

      Example of valid nested control flow:

      ```lisp
      (do
        (defer
          (do
            (println "Before leave")
            (leave)
            (println "Never printed"))))
      ```

      Only `Before leave` is printed.

    + A deferred expression may use nested `(do)` sequences and register
      deferred expressions within those sequences, but it cannot register
      another defer in the enclosing sequence that is already terminating.

      Example of valid nested registration:

      ```lisp
      (do
        (defer
          (do
            (defer (println "Nested cleanup"))
            (println "Nested body"))))
      ```

      Prints `Nested body`, then `Nested cleanup`.

      Example of invalid registration:

      ```lisp
      (do
        (defer
          (defer (println "Not allowed"))))
      ```

    + Re-entering a previously completed `(do)` through `(goto)` creates a new
      set of registrations for that sequence.

      Example:

      ```lisp
      (var "counter" 0)

      (do
        (label "again")
        (defer (println "Cleanup"))
        (set "counter" (+ counter 1)))

      (if (< counter 2) (goto again))
      ```

      Prints `Cleanup` twice, once for each activation of the `(do)` sequence.

    + Deferred registrations are created only when `(defer)` is actually
      evaluated. Jumping past a `(defer)` expression does not register it.

      Example:

      ```lisp
      (var "counter" 0)

      (do
        (defer (println "Cleanup"))
        (label "again")
        (set "counter" (+ counter 1)))

      (if (< counter 2) (goto again))
      ```

      Prints `Cleanup` only once. The second activation begins at the label
      after `(defer)`, so no new registration is created.

    + A `(goto)` within an active `(do)` preserves its existing deferred
      registrations, even if the jump skips the original `(defer)` expression.

      Example:

      ```lisp
      (var "counter" 0)

      (do
        (defer (println "Cleanup"))
        (label "again")
        (set "counter" (+ counter 1))
        (if (< counter 3) (goto again)))
      ```

      Prints `Cleanup` only once. The original registration survives both
      jumps because the sequence never terminates between iterations.

    + Re-entering a completed `(do)` through `(goto)` starts a new activation
      without the previous activation’s deferred registrations. Only `(defer)`
      expressions reached during the new activation are registered.

      Example:

      ```lisp
      (var "counter" 0)

      (do
        (defer (println "Before label"))
        (label "again")
        (defer (println "After label"))
        (set "counter" (+ counter 1)))

      (if (< counter 2) (goto again))
      ```

      Prints:
      + First activation: `After label`, `Before label`.
      + Second activation: `After label`.

      The second activation starts with an empty set of registrations and
      skips the first `(defer)` because it appears before the label.

    + The evaluator maintains a fixed-capacity stack of deferred expression
      indices (`EVAL_DEFER_CAPACITY`). Exceeding this capacity causes an
      evaluation failure. Registrations themselves do not allocate memory.

      Example:

      ```lisp
      (do
        (label "again")
        (defer 123)
        (goto again))
      ```

      Each iteration registers another deferred expression without leaving
      the active sequence. Eventually, the registration capacity is reached,
      causing an evaluation failure.

  + Examples:

    ```lisp
    ; Deferred expressions execute in reverse order
    (do
      (defer (println "First"))
      (defer (println "Second"))
      (println "Body"))

    ; Output:
    ; Body
    ; Second
    ; First

    ; Deferred expressions also execute on (leave)
    (do
      (defer (println "Cleanup"))
      (leave)
      (println "Never printed"))

    ; Output:
    ; Cleanup

    ; All exited sequences run their own defers
    (do
      (defer (println "Outer cleanup"))

      (do
        (defer (println "Inner cleanup"))
        (leave (depth))))

    ; Output:
    ; Inner cleanup
    ; Outer cleanup
    ```

- <a id="todo"></a>**TODO** for next releases

  * Data-types
    + Pseudo-namespaces
    + Linked lists (maybe cons-lists?)
    + Untyped arrays (including nested arrays)

  * Streamed parsing + evaluation
  * REPL

  * Resumable evaluation and coroutines

    + Add a `(yield [VALUE])` special form that temporarily suspends program
      evaluation and returns control to the host.

    + `(yield)` suspends evaluation with `SYM_EMPTY`.
    + `(yield VALUE)` evaluates `VALUE` and suspends evaluation with its result.

    + The evaluator returns a new outcome kind, `EVAL_YIELD`, rather than
      `EVAL_OK` or `EVAL_EXIT`.

    + The host can inspect the yielded value, modify interpreter state
      (including variables), and resume evaluation from the suspension point.

    + Evaluation resumes after the `(yield)` expression without re-executing
      previously completed expressions.

    + Preserve active `(do)` sequences, `(depth)`, pending `(defer)`
      registrations, and other evaluation state across suspension and resumption.

    + Support repeated yielding and resumption, allowing bidirectional
      communication between Lispico and its host application.

    + Examples:

      ```lisp
      (var "input" 0)

      (yield "Waiting for input")

      ; The host modifies `input` before resuming evaluation.
      (println input)

      (yield input)
      ```

  * Evaluation inspection and external interruption

    + Allow the host to register an optional callback invoked during expression
      evaluation.

    + The callback can inspect the current expression, evaluation depth,
      symbols, variables, and other interpreter state.

    + The callback can request suspension, causing the evaluator to return
      a new outcome kind, `EVAL_INTERRUPTED`.

    + The host can inspect or modify interpreter state before resuming
      evaluation.

    + Evaluation resumes from the interrupted position without losing
      active sequences, deferred expressions, or pending control flow.

    + Define whether callbacks execute before or after expression evaluation,
      and ensure that resumption does not accidentally evaluate an expression
      twice.

    + Potential applications:
      + Debuggers and single-step execution.
      + Breakpoints and expression tracing.
      + Interactive host-controlled execution.
      + External event handling and cooperative scheduling.

  * Optional dynamically growing runtime allocation tracking storage

    + Consider optional growth with configurable initial and maximum
      capacities when a concrete use case arises.
    + Preserve backing allocations, references and manual `(gc)` semantics.
    + Verify GC, allocation adoption, evaluation failures and cleanup.

### Undefined behavior

Note that number overflow/underflow is preserving C behavior:

- `uint32_t` overflow/underflow — Well-defined wrapping modulo `2^32`
- `int32_t` arithmetic overflow — Undefined behavior
- `INT32_MIN / -1` — Undefined behavior (signed division overflow)
- Out-of-range `float` → `int32_t` or `uint32_t` conversion —
  Undefined behavior
- `float` overflow — Depends on the floating-point implementation;
  commonly produces infinity (`INFINITY` from `math.h`)

#### Undefined behavior exceptions

In C integer division by zero is undefined behavior, but this interpreter checks
it and fails on the attempt.

- `(/ 10 0)` / `(/ 10.0 0.0)` → Failure
- `(div 10 0)` / `(div 10.0 0.0)` → Failure
- `(mod 10 0)` / `(mod 10.0 0.0)` → Failure

### Host-provided interpreter storage

Lispico supports host-provided memory for its fixed-capacity interpreter
tables and optional interpreter-owned parser tables. The existing fixed
storage API does not allocate table buffers itself.

In fixed-storage mode, the host application provides:

* Expression storage and its capacity.
* Expression allocation tracking storage and its capacity.
* Optional expression source-location storage and its capacity
  (must cover every possible expression index when supplied).
* Symbol hash-table storage and its capacity.
* Runtime allocation tracking storage and its capacity.
* Deferred-expression index storage and its capacity.

Storage is configured using `configure_interpreter_storage()` on a
zero-initialized `Interpreter` before parsing or evaluation. For a parse-first
workflow, the host may configure
`symbols == NULL` and `symbol_capacity == 0`, then call
`configure_interpreter_symbol_storage()` after parsing, before evaluation. The
symbol table can only be attached once; this is **not** a resizing mechanism.
Evaluation with no symbol table fails safely.

The host may use static, stack, or dynamically allocated memory. Each table
has an independently configurable capacity.

The symbol table uses open addressing and requires a power-of-two capacity.

The interpreter tracks used entries independently of the configured
capacities. Exceeding a fixed table’s capacity, or an owned parser table’s
maximum capacity, causes the corresponding operation to fail.

#### Dynamically growing parser storage design

Desktop parser storage grows automatically by default. The existing
host-provided fixed-capacity storage API is unchanged.

| Property                        | Host-owned storage  | Interpreter-owned storage  |
| ---                             | ---                 | ---                        |
| Initial table pointer           | Host-supplied       | `NULL`                     |
| Initial capacity                | Host-supplied       | Configurable               |
| Maximum capacity                | Initial capacity    | Configurable               |
| Automatic growth                | No                  | Up to configured maximum   |
| Automatic shrinking             | No                  | No                         |
| Storage relocation              | No                  | When growing               |
| Wiping during cleanup           | Yes                 | Yes                        |
| Freeing table buffers           | Host responsibility | Interpreter responsibility |
| Capacity retained after cleanup | Yes                 | Yes                        |

Expression storage and optional source locations share an ownership mode and
capacity; expression allocation storage may independently be fixed or dynamic.
A borrowed buffer cannot simultaneously be marked interpreter-owned. Macro
provenance remains lazily allocated and grows with the expression capacity
as needed when associating a generated node with its expansion trace. An
untraced expression can grow the expression table without extending the
provenance table. The first mapped macro invocation creates the pointer table
at the current expression capacity, even if it emits no runtime expressions.
Later, a traced expression beyond that table’s capacity extends it to the
current expression capacity. Each invocation has a registry-owned trace
object, shared by its emitted expressions and linked to its enclosing trace.
Resetting macro provenance frees the trace objects and clears the pointer
table, retaining its capacity until registry destruction. Without source
mapping, neither retained trace objects nor the pointer table are allocated.
Growth is limited to parsing; evaluation uses stationary tables.

Desktop defaults:

| Resource                    | Initial capacity    | Maximum capacity   |
| ---                         | ---:                | ---:               |
| Expressions                 | 4096                | 1048576            |
| Expression allocations      | 512                 | 131072             |
| Source locations (optional) | Expression capacity | Expression maximum |
| Macro provenance (optional) | Lazy                | Expression maximum |

Double capacities when necessary, clamping the last step to the configured
maximum. Check integer and allocation-size overflow before allocating. Growth
allocates replacement buffers, copies live contents, shreds the previous
allocations when enabled, and frees them. Related tables are allocated
transactionally. Independent buffers may use native reallocation when
shredding is disabled.
Peak memory usage may exceed the final table size during relocation.

Desktop parser storage options:

* `--expression-initial-capacity N` — Initially allocate N expression slots.
* `--expression-max-capacity N` — Maximum number of expression slots.
* `--expression-allocation-initial-capacity N` — Initially allocate N
  expression allocation descriptors.
* `--expression-allocation-max-capacity N` — Maximum number of expression
  allocation descriptors.
* `--fixed-expression-storage` — Disable growth of both parser tables; use
  the initial capacities as hard limits, ignoring the maximum options.

Capacity options accept positive decimal `u32` values, either as a separate
argument or with `=N`. Repeated options use the last value. In growing mode,
each maximum must be at least its corresponding initial capacity. To lower a
maximum below the default initial capacity, also lower the initial capacity.

Both desktop modes use interpreter-owned parser buffers and release them at
final destruction. Fixed mode sets each effective maximum to its initial
capacity, preventing relocation without requiring another ownership mode.
`--no-source-map` disables retained source locations and macro provenance
independently of growth. Symbols, runtime allocations and deferred expression
indices retain their existing fixed-capacity configuration.

For example, start with small tables and let them grow up to custom limits:

```sh
lispico --expression-initial-capacity 128 \
  --expression-max-capacity 65536 \
  --expression-allocation-initial-capacity 32 \
  --expression-allocation-max-capacity 8192 program.lisp
```

To retain the previous fixed default limits:

```sh
lispico --fixed-expression-storage program.lisp
```

Finite maximum capacities limit runaway expression-producing macros, but do
not constitute a general parse-time execution or memory budget. Parser
capacities are host-controlled, not source instructions. The growth policy
is fixed; custom growth policies and general allocator callbacks are not
supported. Symbol and runtime allocation tables do not grow automatically.

#### Interpreter-owned parser storage API

`configure_interpreter_storage_with_growth()` accepts the same initial
`InterpreterStorage` description and a separate `InterpreterStorageGrowth`
configuration. Passing `NULL` for the growth configuration is equivalent to
`configure_interpreter_storage()`.

For example, to request both interpreter-owned parser tables with source
mapping enabled (runtime and deferred storage remain host-owned):

```c
Interpreter interpreter = {0};
EvalRuntimeAllocation runtime[512];
uint32_t deferred[256];

InterpreterStorage storage = {
  .expressions = NULL,
  .expression_capacity = 4096,
  .expression_source_locations = NULL,
  .expression_source_location_capacity = 4096,
  .expression_allocations = NULL,
  .expression_allocation_capacity = 512,

  .runtime_allocations = runtime,
  .runtime_allocation_capacity = 512,
  .deferred_expression_indices = deferred,
  .deferred_expression_capacity = 256,
};

InterpreterStorageGrowth growth = {
  .expressions_owned = true,
  // 2^20 expressions (256 times the initial capacity of 4096).
  .expression_max_capacity = 1048576,

  .expression_allocations_owned = true,
  // 2^17 allocation entries (256 times the initial capacity of 512).
  .expression_allocation_max_capacity = 131072,
};

if (!configure_interpreter_storage_with_growth(
  &interpreter,
  &storage,
  &growth
)) return false;

// Parse, attach symbol storage, and evaluate as appropriate.
// The host remains responsible for source registries and program metadata.
destroy_interpreter_storage(&interpreter);
```

The `InterpreterStorage` and `InterpreterStorageGrowth` descriptions are
copied; the allocated table pointers are available in `interpreter.storage`,
not in the original host description. The initial capacities must be nonzero
and no larger than their corresponding maxima. An owned table must have a
`NULL` input pointer. A fixed table must have a borrowed buffer and a zero
maximum in `InterpreterStorageGrowth`; its effective maximum is its initial
capacity. Both ownership flags can be selected independently.

For interpreter-owned expressions, the source-location pointer must also be
`NULL`. Set its capacity to the initial expression capacity to enable source
mapping, or to zero to disable it. With borrowed expressions, the existing
source-location rules are unchanged. Symbol, runtime allocation and deferred
expression storage remain host-owned. A symbol table can still be attached
after parsing.

All requested owned buffers are allocated before committing configuration. If
configuration fails, temporary allocations are shredded when enabled and freed,
and the interpreter and borrowed buffers remain unchanged. The caller can retry.
Ordinary cleanup retains the configured backing buffers and capacities.

`destroy_interpreter_storage()` performs evaluation, symbol and expression
cleanup, releases the interpreter-owned tables, and resets the interpreter
for fresh configuration. It never frees borrowed table buffers (but wipes
those buffers during cleanup). Call it only after parsing or evaluation has
returned and no borrowed values or table pointers are in use. It is safe to
call on a zero-initialized or already destroyed interpreter, and with `NULL`.
External source registries, metadata, source buffers and host-owned table
allocations must still be released by their respective owners.

During parsing, retain expression and allocation indices rather than pointers
into growable tables. The current pointers and capacities are available in
`interpreter.storage`; the original host configuration is not updated.
Relocating the allocation descriptors does not move their payloads. A failed
parse clears the expression program and its data allocations but may retain
successfully increased table capacities for reuse.

#### Resource limits

The defaults and fixed implementation limits are defined in
[`src/constants.h`](src/constants.h). Table capacities are host configuration
values, not universal language limits. The desktop executable uses the
following initial or fixed capacities by default. The growing parser maxima
are `EXPR_MAX_CAPACITY` (1048576) and `EXPR_ALLOCATION_MAX_CAPACITY` (131072):

| Resource                                       | Constant                           | Default capacity |
| ---                                            | ---                                | ---:             |
| Parsed expression nodes                        | `EXPR_CAPACITY`                    | 4096             |
| Expression allocations                         | `EXPR_ALLOCATION_CAPACITY`         | 512              |
| Symbol-table slots                             | `SYMBOL_CAPACITY`                  | 512              |
| Runtime allocations                            | `EVAL_RUNTIME_ALLOCATION_CAPACITY` | 512              |
| Simultaneously registered deferred expressions | `EVAL_DEFER_CAPACITY`              | 256              |
| Optional expression source locations           | `EXPR_CAPACITY`                    | 4096             |

* An expression slot is consumed by each list node, its head name, and its
  child expressions, not just by each function call. Includes and macro
  expansions share the final expression tables; identical names and decoded
  string literals share an expression allocation.

* Symbol capacity includes the stdlib, host-defined symbols, labels,
  user-defined functions, and generated local symbols. Leaving a local scope
  resets its values but does not release its occupied symbol slots. The desktop
  host can select a different power-of-two capacity with
  `(instruction "symbols-capacity" N)`;
  see [desktop host instructions](#desktop-host-instructions).

* Runtime allocation capacity counts tracked allocations, not bytes or
  variables. A string array can require one allocation for the descriptors
  and additional allocations for individual strings. Manual `(gc)` makes
  slots available again by releasing unreachable runtime allocations.

* Deferred expression capacity counts pending registrations across active
  sequences, not the number of `(defer)` forms in the source.

The following limits apply independently of those table capacities:

| Resource                                                          | Constant                         | Current limit        |
| ---                                                               | ---                              | ---:                 |
| Bare name or symbol name                                          | `SYMBOL_NAME_SIZE`               | 63 bytes             |
| Decoded string literal                                            | `EXPR_TEXT_SIZE`                 | 255 bytes            |
| Numeric literal or numeric conversion text                        | `NUMBER_TEXT_CAPACITY`           | 127 bytes            |
| Nested parsed S-expression lists                                  | `PARSER_MAX_DEPTH`               | 64                   |
| Nested macro expansions                                           | `PARSER_MAX_DEPTH`               | 64                   |
| Ordinary call arguments                                           | `EVAL_ARG_CAPACITY`              | 32                   |
| Nested user-defined function calls                                | `EVAL_FUNCTION_CALL_DEPTH_LIMIT` | 128                  |
| Desktop source input, per file (including stdin and each include) | `SOURCE_CAPACITY`                | 65536 bytes (64 KiB) |
| Error message buffer                                              | `ERR_MSG_SIZE`                   | 2048 bytes           |

The three text limits exclude the terminating NUL; numeric text includes
signs, base prefixes, decimal points, exponents, and digit separators. The name
limit also applies to the complete internal name: `_FN_` and `_LOCAL_N_`
prefixes reduce the space available for user-defined function and local names.
The ordinary call argument limit excludes the head name of the list, but
includes the name argument when using `(call)` or `(apply)`. It does not impose
a 32-expression limit on special forms such as `(do)` or `(and)`. Parse-time
conditionals and macro processing also enforce parser nesting limits.

`SOURCE_CAPACITY` is a file-reading limit, not a length restriction imposed
by `parse_source()` on a host-provided in-memory buffer. Each included file
has its own input limit, but all emitted expressions share the configured
expression capacity. The optional source registry has its own capacity and
can grow dynamically (the desktop host enables this); it is distinct from
interpreter table storage.

Fixed table sizes are not a total memory or execution-time budget. Heap
allocations for string/array contents, temporary parsing structures, program
metadata, include buffers, and recursive scope snapshots require additional
memory. Evaluator frames also use the C stack. Allocation requests can fail
before table capacity is reached. The parser nesting and user-function depth
limits are not a general C-stack exhaustion guard, and there is no general
instruction-count or execution-time limit. Hosts must account for available
stack/heap memory and potentially unbounded loops when embedding Lispico.

#### Ownership and cleanup

* The host owns borrowed table buffers and is responsible for their lifetime.
* Interpreter-owned parser table buffers must be released with
  `destroy_interpreter_storage()`. The host must not free them itself.
* Lispico never frees or reallocates host-provided table storage.
* `clean_expressions()`, `clean_symbols()`, and `clean_evaluation()` reset or
  wipe the corresponding tables without releasing their backing storage.
* Memory allocated by Lispico for expression data and runtime string/array
  values remains owned by Lispico and is shredded when enabled and freed during
  the corresponding cleanup operation.
* The host must keep all borrowed table buffers valid until final cleanup.
* Host-provided table buffers must not overlap.
* Initial configuration occurs before parsing or evaluation. A symbol table
  omitted during initial configuration may be attached once afterward.
  Final destruction resets the interpreter for fresh configuration.
* Returned string and array values may reference interpreter-managed memory.
  The host must copy their contents before the corresponding cleanup if they
  are needed afterward (see [evaluation cleanup](#evaluation-cleanup)).

The desktop executable uses interpreter-owned expression tables and static
storage for its runtime allocation and deferred expression tables. It
allocates its symbol table using `malloc()` **after parsing**. Its
symbol capacity is selected using `(instruction "symbols-capacity" N)`, or the
default `SYMBOL_CAPACITY` when the instruction is absent. The desktop host frees
the symbol table after evaluation cleanup. Embedded applications may provide
static storage, ignore this host instruction, or use a different memory layout
without modifying the parser or evaluator. See
[parse-time extensions](#parse-time-extensions).

Automatic parser table growth is enabled in the desktop executable by default.
The CLI options above configure its initial and maximum capacities or disable
growth.

## <a id="parse-time-extensions"></a>Parse-time extensions

Generic `(instruction)` collection, parser-owned `include-once`, parse-time
conditions, explicit AST macros with optional expansion traces,
value evaluation, assertions, deferred expansion, conditional selection and
parse-time loops, variadic macro parameters and invocation-local definitions
are implemented. Hygienic renaming remains a possible later extension.

The existing [parse-time `(include)`](#parse-time-includes) is the model for
these extensions: parsing can produce **zero, one, or multiple sibling
expressions** at any expression-list position without inserting an implicit
`(do)` scope. The intended parse-time constructs are deliberately limited and
visibly distinct from ordinary runtime calls:

| Structural parser directive              | Purpose                                   |
| ---                                      | ---                                       |
| `(include PATH-EXPR)`                    | Splice source expressions from a file.    |
| `(instruction NAME [ARG…])`              | Collect evaluated instruction metadata.   |
| `(define KEY [AST])`                     | Store a global parse-time AST fragment.   |
| `(local-define KEY [AST])`               | Store an invocation-local AST fragment.   |
| `(define-reduced KEY EXPR)`              | Store a reduced global parse-time value.  |
| `(local-define-reduced KEY EXPR)`        | Store a reduced invocation-local value.   |
| `(undefine KEY)`                         | Remove a parse-time definition.           |
| `(when-defined NAME EXPR…)`              | Splice a body if a definition exists.     |
| `(when-not-defined NAME EXPR…)`          | Splice a body if a definition is absent.  |
| `(macro NAME (args "PARAM"…) EXPR…)`     | Define a syntax template.                 |
| `(macro NAME (var-args "PARAM"…) EXPR…)` | Define a variadic template.               |
| `(expand-macro NAME EXPR…)`              | Substitute and splice a template.         |
| `(macro-get-arg INDEX)`                  | Substitute an actual argument by index.   |
| `(macro-splice EXPR)`                    | Splice a sequence into macro arguments.   |
| `(expr-get EXPR INDEX)`                  | Substitute an immediate AST child.        |
| `(expr-flatten-seq EXPR)`                | Flatten nested structural sequences.      |
| `(seq EXPR…)`                            | Splice expressions without a scope.       |
| `(macro-if COND THEN [ELSE])`            | Select a branch during parsing.           |
| `(macro-repeat COUNT EXPR…)`             | Expand a body a fixed number of times.    |
| `(macro-while COND EXPR…)`               | Expand a body while a condition is true.  |
| `(error [STRING-EXPR…])`                 | Stop parsing with a diagnostic.           |
| `(error-poly [EXPR…])`                   | Stringify fragments and fail parsing.     |
| `(macro-assert COND [STRING-EXPR…])`     | Require a true condition.                 |
| `(macro-emit EXPR)`                      | Preserve one tree during macro capture.   |
| `(macro-defer EXPR…)`                    | Splice expressions after macro expansion. |
| `(expand NAME)`                          | Insert a stored AST fragment unchanged.   |
| `(expand-from KEY)`                      | Insert stored AST by a computed key.      |
| `(descend PARSE-TIME-EXPR)`              | Emit one parse-time expression’s literal. |

The parse-time value functions are listed below. Structural directives
reduce their name, key, path and computational operands using the parse-time
evaluator. Definition initializers are stored as AST rather than reduced.
Macro parameter declarations, actual argument syntax and the bodies of
structural directives retain their special
syntax and expansion rules. Structural directives are not value functions.

These are **parser operations, not native functions or evaluator special
forms**. They do not execute at runtime and cannot be invoked through
`(call)`. They are recognized explicitly by the parser, not by
searching ordinary function calls for macro names. Unlike a general-purpose
parse-time interpreter, they support a deliberately limited set of
operations. The final expression table contains only the expressions that
remain after include expansion, conditional selection, macro expansion, and
`seq` splicing.

### Generic instructions and program metadata

An instruction is declared using a parse-time name expression
and zero or more parse-time argument expressions:

```lisp
(instruction "symbols-capacity" 4096)
(instruction "print-result")
(instruction "memory-shredding")
(instruction "custom-host-option" "value" 123)
(define "CAPACITY" 1024)
(instruction (str "symbols-" "capacity") (* CAPACITY 4))
(instruction "custom" (type i32 123))
```

The name must resolve to a nonempty string without embedded NUL bytes.
Arguments are resolved from left to right with the shared parse-time
parse-time evaluator, using existing definition and macro parameter lookup
rules. Only `u32`, `i32`, `f32`, and string results are supported. A `name`
result, e.g. `(type name "foo")`, is rejected. Arbitrary runtime calls
such as `(str "symbols" "-capacity")` are not evaluated. Instruction nodes
do not remain in the final expression table. A computed `include-once`
name is subject to the same placement and argument rules as a literal one.

The parser collects instructions **generically**, without needing to know
about every name and without interpreting host-specific settings. The implemented
C representation is:

```c
typedef struct ProgramMetadataArg {
  Value value;
  struct ProgramMetadataArg *next;
} ProgramMetadataArg;

typedef struct ProgramInstruction {
  char *name;
  ProgramMetadataArg *args;
  ProgramMetadataArg *args_tail;
  size_t argc;
  bool has_source_location;
  ExpressionSourceLocation source_location;
  struct ProgramInstruction *next;
} ProgramInstruction;

typedef struct {
  ProgramInstruction *instructions;
  ProgramInstruction *instructions_tail;
  size_t instructions_count;
} ProgramMetadata;

void free_program_metadata(ProgramMetadata *ptr);
```

`ProgramMetadataArg` contains a `Value value` with one of `TYPE_STRING`,
`TYPE_U32`, `TYPE_I32`, or `TYPE_F32`. String arguments are owned,
NUL-terminated byte strings, and retain their exact length, including embedded
null bytes. Instruction names must be nonempty and contain no embedded null
bytes. Numeric results preserve their types and bits, including nonnegative
`i32` values and exceptional `f32` values. Parse-time numeric booleans are
valid arguments. A name-valued result is not a metadata value.

`instructions_count` is deliberately specific so `ProgramMetadata` can gain
other fields without an ambiguous `count`. Instructions and their arguments are
**singly linked lists**, not arrays: `instructions` and `args` point to the
first elements, and `next` advances to the following element. The `*_tail`
fields allow the parser to append in constant time without `realloc()` or
moving previously collected elements. Each instruction and argument node is
allocated separately with `malloc()`; string names and string arguments own
their byte buffers separately. The `argc` and `instructions_count` fields
report list lengths, not array capacities or indices.

Metadata is independently allocated: it does not occupy expression storage,
expression allocations, or runtime GC storage. Instructions, including repeated
declarations, are collected in encounter order, including those from nested
includes.

With source mapping enabled, each instruction has `has_source_location == true`
and a source location whose `source_id` can be resolved through the same
`SourceRegistry` as expressions. That registry also provides include provenance.
Without source mapping, `has_source_location` is false. Keep the registry alive
while resolving any recorded include source locations.

The host can retrieve metadata using either parser entry point:

```c
ProgramMetadata metadata = {0};
char error[ERR_MSG_SIZE] = {'\0'};

bool parsed = parse_source_with_metadata(
  &interpreter,
  source,
  source_length,
  &metadata,
  &error
);

// Or, when using includes and optional structured diagnostics:
// parse_source_with_includes_diagnostic_metadata(
//   &interpreter,
//   source,
//   source_length,
//   path,
//   registry,
//   &metadata,
//   &error,
//   &diagnostic
// );

if (parsed) {
  const ProgramInstruction *instruction = metadata.instructions;
  while (instruction != NULL) {
    // Decide how to handle instruction->name and instruction->argc.
    const ProgramMetadataArg *arg = instruction->args;
    while (arg != NULL) {
      // Inspect arg->value.
      arg = arg->next;
    }
    instruction = instruction->next;
  }
}

free_program_metadata(&metadata);
```

Metadata must be zero-initialized before first use. Both entry points clear
previously collected metadata when parsing again, and leave the metadata empty
on parsing failure. `free_program_metadata()` is safe to call repeatedly and
never cleans parsed expressions or symbol storage. The existing parser entry
points continue to work, discarding collected instructions automatically.
The desktop executable collects and releases metadata and recognizes
`symbols-capacity`, `print-result`, and `print-storage-usage`. Unknown host
instructions are collected without being applied.

The parser **does not interpret host-specific instruction meanings**. The
host can ignore unknown instructions, apply known ones, or reject unsupported
values. The parser recognizes **`include-once`** as one exception: it changes
how subsequent includes are handled, but is still collected in metadata like
any other instruction. This instruction requires zero arguments and must appear
at file top level before any runtime expressions or includes. Host-facing
instructions must eventually be preserved alongside the final expressions when a
program is compiled to binary, so hosts loading that binary can make the same
configuration decisions. Parser-only state such as the macro registry,
include-once tracking and parse-time definitions will not be required for
runtime evaluation.

#### Desktop host instructions

`(instruction "symbols-capacity" N)` requests an exact symbol-table capacity.
The parser simply collects the literal; it does **not** interpret, allocate,
resize, or round the table. The desktop host scans the collected metadata
after parsing and uses the requested value, or the default `SYMBOL_CAPACITY`
if the instruction is absent, to allocate the symbol table with `malloc()`.
It attaches that table through `configure_interpreter_symbol_storage()` before
evaluation and releases the host-owned allocation after evaluation cleanup.
The source is parsed **once**, without allocating any symbol table first.

```lisp
(instruction "symbols-capacity" 4096)

(var "answer" 42)
answer
```

The desktop host requires exactly one `u32` literal argument with a positive
power-of-two value. Zero, negative or floating-point values, strings, missing
or extra arguments, and repeated `symbols-capacity` instructions are errors.
A capacity too large for the host’s allocation size or an unsuccessful
`malloc()` also fails. With source mapping enabled, invalid instructions
identify their source location, including the include chain when applicable.
Without source mapping, the host still explains the error. A rejected
instruction does not trigger evaluation.

The instruction may occur in an included file or a selected parse-time
branch. Instructions in excluded branches have no effect. Other hosts may
ignore this instruction or apply another storage policy. The value is an exact
requested capacity, **not** a minimum and not a request for automatic growth.
It must eventually be preserved as metadata in compiled binaries.

`(instruction "print-result")` enables final-result printing in the desktop
host, without requiring the `-p` / `--print-result` CLI option. It takes **no
arguments** and may occur in the main source, an included file, or a selected
parse-time conditional branch:

```lisp
(instruction "print-result")
(+ 123 321)
```

The desktop executable prints `SYM_VARIABLE(TYPE_U32(444))` for this program.
It uses the same result formatter as the CLI `-p` option, including for
`SYM_EMPTY`, arrays, and explicit `(exit)` results. The instruction does not
change the exit status or cause evaluation failures to print a final result.
The parser and evaluator do not interpret this host instruction; other hosts
can ignore it.

The desktop host rejects arguments and duplicate `print-result` instructions,
even when declarations originate from different included files. Invalid
instructions receive source-location and include-chain diagnostics when source
mapping is enabled. Excluded parse-time branches have no effect.

The source instruction supplies a **default**: explicit `-p` or
`--print-result` enables final-result printing, while explicit
`--no-print-result` suppresses it, even if the source declares the instruction.
When both CLI options are supplied, the last one wins. If neither CLI option
nor the source instruction is present, the result is not printed.

`(instruction "print-storage-usage")` requests a storage usage report from
the desktop host. Like `print-result`, it takes no arguments, rejects
duplicate declarations, and may be collected from includes or selected
parse-time branches. The `--print-storage-usage` and
`--no-print-storage-usage` CLI options override the instruction. See
[Storage usage reporting](#storage-usage-reporting) for details.

### Include-once instruction (implemented)

A source file can opt out of repeated inclusion by placing this directive near
its beginning:

```lisp
; lib/math.lisp
(instruction "include-once")
(fn "square" (args "n") (* n n))
```

```lisp
(include "lib/math.lisp")
(include "lib/math.lisp") ; Skipped: the first include registered the file.
```

`(instruction "include-once")` is a **parser-owned** instruction that also
remains in host-facing `ProgramMetadata`. It is collected once per encounter
with the directive, just like other instructions. Subsequent includes of the
same file are skipped entirely, so no additional runtime expressions,
metadata declarations, or source-registry occurrences are produced for those
skipped inclusions. The directive itself never becomes a runtime expression.

The directive takes **no arguments** and must appear at the containing file’s
top level **before any ordinary expressions or includes**. Other parse-time
`(instruction)` declarations, comments, whitespace, and a shebang may precede
it. It does not have to be the very first textual statement. The parser rejects
an `include-once` appearing inside a list or following an ordinary expression
or `(include)`. A file’s top level is relative to that file: an included file
may declare `include-once` even when its `(include)` is nested in an enclosing
expression list in the parent file. No implicit `(do)` scope is introduced.

The parser maintains an **independent per-parse linked list of file identities**
using POSIX device and inode numbers from `stat()`/`fstat()`, as with existing
circular-include detection. This means symbolic links and hard links to the
same file respect its `include-once` declaration, without depending on the
spelling of a pathname. The tracking list is freed after parsing succeeds or
fails; parsing another program starts with a fresh list. The source registry
still tracks actual parsed source occurrences for diagnostics, separately from
this identity list.

Registration happens immediately when the parser encounters the directive,
not after finishing the file. This also suppresses an otherwise circular
include that returns to a file currently being parsed **if that file already
declared `include-once`**:

```lisp
; a.lisp
(instruction "include-once")
(include "b.lisp")
```

```lisp
; b.lisp
(include "a.lisp") ; Skipped, because a.lisp opted in earlier.
```

Without a prior `include-once` declaration, ordinary circular-include detection
remains unchanged and rejects the cycle. `include-once` is not retroactive:
placing it after an include that cycles back to the file cannot prevent that
cycle. Files without the directive can still be included repeatedly, including
through different pathnames.

For source parsed through the ordinary in-memory API with no known filesystem
identity, the instruction is collected, but there is no corresponding file
identity to register; include-once skipping is relevant to the include-enabled
parser API with an identifiable source file. Hosts still decide whether and how
to handle the instruction when inspecting program metadata.

### Parse-time definitions and conditional expressions (implemented)

Parse-time definitions, macros, native parse-time functions and temporary
macro arguments share a namespace independent of runtime symbols.
`(define KEY [AST])` stores an unreduced AST fragment; `(undefine KEY)`
removes it. Omitting the fragment is equivalent to storing the `u32` literal
`1`. A definition can hold a literal, a name, an expression or a sequence.
An empty sequence is distinct from a flag.

```lisp
(define "FLAG")
(define "FOO" (+ 1 2 bar))
(define "bar" 321)
(define "SNAPSHOT" (descend FOO)) ; Stores 324, not the expression.
(define "ITEMS" (seq 1 2 3))
(define "EMPTY" (seq))
(var "bar" 100)
(println (type s (expand FOO))) ; Prints 103 at runtime from `(println (type s (+ 1 2 bar)))`.
(println (type s (descend FOO))) ; Prints 324 from `(println (type s 324))`.
```

`expand` inserts the stored AST without reduction; `descend` reduces an
expression to a parse-time value and inserts the resulting literal. In a
macro, visible named arguments and invocation-local definitions are
substituted automatically, including in call-head positions. Global, host,
CLI and built-in value definitions require explicit `expand` or `descend`
in ordinary syntax. Outside a macro, ordinary runtime names are not
substituted. Explicit parse-time lookup and reduction remain unchanged.
A stored sequence is spliced in place, including when empty.

#### Reduced definitions

`(define-reduced KEY EXPR)` reduces the initializer and stores its resulting
parse-time value instead of retaining the unreduced AST. It has the same
value semantics as `(define KEY (descend EXPR))`, without emitting anything
into runtime storage. `(local-define-reduced KEY EXPR)` does the same for an
invocation-local definition. Both require exactly two operands; neither has
an implicit flag initializer. The string key is computed first, and the
initializer is reduced once before replacing the previous binding.

```lisp
(define "EXPR" (+ 20 22))
(define-reduced "VALUE" (+ 20 22))
(macro-assert (== (type-of EXPR) expr))
(macro-assert (== (type-of VALUE) u32))
(macro "counter" (args)
  (local-define-reduced "i" 0)
  (macro-repeat 3
    (local-define-reduced "i" (+ i 1)))
  (macro-assert (== i 3)))
(expand-macro "counter")
```

The local variant follows the same scope, shadowing and cleanup rules as
`local-define`. Names explicitly constructed with `type name` retain their
literal-name semantics. An initializer that cannot be reduced to a parse-time
value causes a parse-time failure.

#### Invocation-local definitions and references

`(local-define KEY [AST])` has the same initializer semantics as `define`,
including flags, sequences, explicit reduction and AST substitution. It is
valid only during an active macro invocation. A local definition shadows
both a macro argument and a global binding with the same short name, even
if the global binding is subsequently redefined. Ordinary `define` always
writes the global key; repeat `local-define` to update a local binding.
`undefine` removes the local first, revealing the argument or global binding
that would otherwise be visible. Name inspection, reduction and structural
substitution all observe this lookup order.

Each invocation gets its own monotonically increasing, parse-local `uint64_t`
identifier. Its local names are stored in the shared namespace as
`_LOCAL_N_NAME`, where `N` is the invocation identifier. These are ordinary
keys, not reserved names: explicitly using or colliding with them is allowed,
but can interfere with local lookup and cleanup. Nested macro invocations do
not inherit their caller’s locals or arguments. Pass values explicitly as
macro arguments. Loops and conditional forms do not introduce new scopes.

`(define-ref KEY)` reduces a string key and returns an independently owned
string (`s`) containing the visible definition’s actual stored name. It
accepts global, local, host, CLI and built-in value definitions, but rejects
undefined names, macros, native functions and macro arguments (even when an
argument shadows a global definition). To reference an argument, first save
it in a local definition. The returned string identifies a name, not a
particular value or allocation. Redefining that name updates what `get`
retrieves; removing it invalidates the reference until the name is recreated.

```lisp
(macro "increment" (args "ref")
  (define ref (descend (+ (get ref) 1))))

(macro "example" (args)
  (local-define "counter" 0)
  (macro-defer (macro-assert (== counter 2)))
  (expand-macro "increment" (descend (define-ref "counter")))
  (expand-macro "increment" (descend (define-ref "counter")))
  (descend counter))

(expand-macro "example") ; Emits 2.
```

All registered local names are removed after the invocation’s user-defined
`macro-defer` blocks finish, including locals created by a defer. On parse
failure, local cleanup still runs without executing pending user defers.
References do not extend a local binding’s lifetime. Export an AST with
`define` to retain an independent copy beyond the invocation.
Generated includes may explicitly inspect or define locals in the active
invocation, but do not inherit its named macro arguments or automatically
substitute ordinary runtime names. No runtime expressions or metadata are
created by a local declaration or its cleanup.

The CLI accepts `-DNAME`, `-D NAME`, `--define NAME`, and `--define=NAME`.
Each form also accepts `NAME=TYPE:VALUE`, with the same five type identifiers.
The `=` separator is required for a typed assignment; a separate argument
following a flag is not its value. The last CLI definition of a name wins.
Numeric values use the same typed parser as `--var`; strings and names use
the bytes following `TYPE:`. Quote arguments containing spaces for the shell.
For example:

```sh
lispico -DDEBUG -Dlimit=u32:123 -Doffset=i32:-123 -Dratio=f32:1.25 \
  '-Dmessage=s:Hello there' -Dtarget=name:foo program.lisp
```

Source and CLI definitions share one ordered context. Changes take effect
immediately, including inside selected conditions, included files and expanded
macros. Macro parameters shadow earlier definitions; a later definition of
that name takes precedence, and removing it reveals the parameter again.
Ordinary `define` is global; `local-define` creates an invocation-local
binding with higher priority. CLI definitions are processed only before `--`.

Reduction at definition time must be explicit. A counter should store its
next value, not an increasingly large expression or a self-reference:

```lisp
(define "i" 0)
(define-reduced "i" (+ i 1))
```

The previous binding is available until the new AST has been constructed.
Forward references are allowed. Expanding `(define "FOO" (+ FOO 1))` is
valid, but attempting to reduce `FOO` can exceed existing parser limits.
Dedicated circular-dependency and infinite-reduction detection is deferred.

Within a macro, the authored initializer implicitly captures directly
referenced local definitions and visible named arguments. Use `expand` to
capture global syntax. Inserted AST fragments are not recursively substituted or
reprocessed as parse-time functions:

```lisp
(define "FOO" (+ 2 x))
(macro "save" (args "x")
  (define "SAVED" (expand FOO))
  (define "CAPTURED" (+ 2 x)))
(expand-macro "save" (- 5 3))
(expand SAVED) ; (+ 2 x)
(expand CAPTURED) ; (+ 2 (- 5 3))
```

A stored `define`, `when-defined` or other parse-time call inserted into
runtime syntax remains a regular runtime call rather than executing at
parse time. Explicit substitution wrappers in authored syntax, including
`expand-macro`, are processed during construction. The AST obtained by
substitution is not reprocessed. Sequences are spliced without recursively
interpreting their elements.

`get` accepts a name or string key and looks up the corresponding binding.
A key must be nonempty and contain no embedded NUL bytes. An absent target
is a parse-time error. Explicitly constructed name literals (using
`(type name "foo")`) remain names; use `get` to resolve their spelling.
String keys are not subject to the runtime symbol-name length limit.

```lisp
(define "foo" 123)
(define "key" (descend (type name "foo")))
(descend (get key)) ; 123
(descend (get (str "f" "oo"))) ; 123
```

Syntax inspection (`type-of`, `stringify` and `show`)
inspects stored or supplied AST without automatically reducing it.
`stringify` renders literals and unreduced expression trees; `show` renders
the same syntax with its type. Arithmetic and other value-consuming
functions reduce operands as needed; reduction does not change the stored
AST.

All three syntax inspectors resolve a directly referenced name to its
visible binding, without further reduction. An unbound name, a macro or
a native parse-time function causes a parse-time failure. A name already
stored in a definition or supplied as a macro argument remains syntax,
even if that name is unbound. Use `(descend (type name "foo"))` to construct
an explicit name literal, or `kind-of` to inspect namespace bindings.

Presence is separate from truth: `kind-of`, `when-defined`, and
`when-not-defined` observe visible parse-time bindings, not their values. A
definition containing `0` or `""` is still present. Numeric values may be tested
for truth in parse-time boolean expressions.

```lisp
; Run with `-DDEBUG=i32:42`.
(when-defined "DEBUG" (println "Before"))
(undefine "DEBUG")
(when-not-defined "DEBUG" (println "After"))
(define "DEBUG") ; Restores presence with the default u32 value 1.
(when-defined "DEBUG" (println "Defined again"))
```

A macro template has no effect until expanded. `define`, `local-define`,
`define-reduced`, `local-define-reduced` and `undefine` accept a parse-time
expression yielding a string as their key.
For example:

```lisp
(define "key" (descend (str "some" "-" "name")))
(define key 123)
(define (str "b" "ar") 321)
(descend (type s some-name)) ; "123"
(descend bar) ; 321
(undefine (str "some-" "name"))
```

Keys must be nonempty strings without embedded NUL bytes, a leading dash,
or an `=` character. The key is reduced and the AST is captured before the
entry is modified, including when a key refers to the entry being removed.
A `name` value supplied through the CLI must satisfy the same symbol-key
size and nonempty requirements as `type name`. Definitions and removals
create no runtime expression, expression allocation or program instruction.
Both are allowed before `include-once` under the same placement rules as
other parse-time declarations.

The parser stores overrides separately from the borrowed host definitions.
Removing a source-only definition frees its owned storage; removing a host
value masks it without modifying the host’s list. An explicit definition
retains its encounter order even when its value matches the initial host
value. Replacing a value releases the old owned storage after constructing
the replacement AST. All parser-owned definitions are shredded when enabled and
freed on success or failure, so a new parse starts with the original host
values. Runtime variables with matching names are unaffected.

```lisp
(when-defined "DEBUG"
  (println "Debug mode enabled"))

(when-not-defined "DEBUG"
  (println "Release mode"))

(when-defined "ASSERTIONS"
  (assert (== result 42))
  (assert (> limit 0)))
```

A selected conditional contributes its body’s **zero or more expressions as
siblings** at the conditional’s position, just like `(include)`. A disabled
conditional contributes no expressions and does not process nested includes,
instructions, definitions or removals, macro declarations or expansions
inside the excluded body. A disabled branch is scanned **lexically**,
respecting balanced parentheses, quoted strings, escapes, and nested comments,
but its contents are not parsed as Lispico expressions. Its ordinary and parse-
time operations have no side effects. Unterminated strings, comments, and
unbalanced delimiters still fail parsing. Nesting conditions is allowed, and
their flag-name arguments are parse-time expressions resolving to nonempty
strings without embedded NUL bytes. Only the name is evaluated before
selecting the branch. For example, `(when-defined (str "DE" "BUG") 42)`
checks the visible parse-time binding `DEBUG`. No implicit `(do)` scope is
introduced. Conditional forms can appear anywhere `(include)` is accepted,
including within another expression’s argument list. A condition can produce
zero expressions when its branch is disabled or its body is empty.

When a conditional branch is selected, parser-owned instructions such as
`(instruction "include-once")` and `(include)` are processed normally, and
instructions are collected in host-facing metadata. For `include-once`, a
selected conditional at file top level is transparent to the file-level
placement restriction. A disabled conditional does not mark its file as
containing runtime expressions or includes.

Host applications can use `ParseTimeDefinition` nodes from
`src/parse-definitions.h` to provide typed parse-time definitions without
the desktop CLI. The `parse_source_with_definitions()` and
`parse_source_with_includes_diagnostic_metadata_definitions()` entry points
accept a borrowed linked list of those definitions. The host owns the nodes,
names and literal text; parsing does not modify or free them. A zero-initialized
`value` retains the legacy flag meaning (`u32:1`). Typed values use
`ParseTimeValue` with an `EXPR_*` kind and numeric data bits or explicit text
and byte length. Numeric text may be omitted to use canonical formatting.
When multiple host nodes have the same name, the last one wins. Older parse
entry points begin with no initial host definitions; source definitions still
work.

```c
ParseTimeDefinition limit = {
  .name = "LIMIT",
  .value = { .kind = EXPR_U32, .data = 42u },
};
ParseTimeDefinition debug = { .name = "DEBUG", .next = &limit };
ProgramMetadata metadata = {0};
char error[ERR_MSG_SIZE] = {'\0'};

bool success = parse_source_with_definitions(
  &interpreter,
  source,
  source_length,
  &debug,
  &metadata,
  &error
);

free_program_metadata(&metadata);
```

AST macro declarations and expansions are processed in selected branches and
entirely ignored in excluded branches. This ensures parse-time flags can
select between alternative macro definitions without an extra parser pass.

These forms are the intended way to omit development-only assertions from a
compiled Pico program. There is **no proposed** `strip-assertions` instruction:
`(assert)` is an ordinary native function that may be invoked dynamically
through `(call)`, so rewriting all assertion calls at parse time would be
incomplete and inconsistent.

### AST macros and explicit expansion

Macros are **parse-time syntactic templates**, not functions. A macro must be
defined before it is expanded during the same forward parsing traversal,
including when its definition comes from an earlier `(include)`; no separate
pre-scan or second parsing pass is needed. An argument declaration is
**mandatory**, even for a macro with zero parameters. Use `(args …)` for
exact arity or `(var-args …)` for variadic arity:

```lisp
(macro "no-args" (args)
  (println "Hello"))
```

Everything after the argument declaration belongs to the macro’s body.
Those expressions are expanded **as written**, without an implicit `(do)`
wrapper. The macro name and the name passed to `expand-macro` are parse-time
expressions resolving to nonempty strings without embedded NUL bytes.
Declaration names are resolved when the declaration is encountered, including
when generated by another macro. Expansion names are resolved when the
invocation is encountered. Formal parameters remain literal strings and
actual arguments remain raw syntax, except for explicit `macro-splice`
operands, which are inspected before argument binding. Expansion is
always explicit. For example, computed names work in both positions:

```lisp
(macro (str "foo" "-bar") (args "a" "b" "c")
  (+ a b c))

(expand-macro (str "foo" "-bar") 10 20 12) ; 42
```

Macros can emit multiple expressions:

```lisp
(macro "foo" (args "a" "b")
  (* a 2)
  (* b 4)
  (+ a 5))

(+ 10 (expand-macro "foo" 20 30))
```

The expansion is equivalent to:

```lisp
(+ 10 (* 20 2) (* 30 4) (+ 20 5))
```

The three generated expressions are **siblings inside the enclosing argument
list**; they are not collapsed into one expression and do not introduce a
new scope. As with `(include)`, this can happen anywhere an expression list
accepts sibling expressions. If a scope is desired, the macro author writes
`(do …)` explicitly:

```lisp
(macro "scoped-foo" (args "a" "b")
  (do
    (* a 2)
    (* b 4)
    (+ a 5)))
```

Expansion substitutes **complete parsed expression nodes**, not text
fragments or substrings inside strings. An argument replaces each matching
parameter occurrence in the macro body, including a function-name position.
Substitution happens syntactically; it does not evaluate runtime arguments.
Parse-time expressions can explicitly resolve the supplied syntax. For
example:

```lisp
(macro "smth" (args "foo" "bar" "baz")
  (defer (do
    (baz "done")))
  (set bar foo))

(do
  (var "test" 123)
  (expand-macro "smth" 321 "test" println))
```

Expands to:

```lisp
(do
  (var "test" 123)
  (defer (do
    (println "done")))
  (set "test" 321))
```

A repeated parameter duplicates its argument’s expression tree. This means
an argument may be **evaluated more than once at runtime**:

```lisp
(macro "twice" (args "x") (+ x x))
(expand-macro "twice" (some-function))
; Expands to (+ (some-function) (some-function)).
```

Macro names are kept in a parse-time namespace: a macro is **not** callable
through `(call)` and a plain `(foo …)` form remains an ordinary runtime
call, not an implicit macro expansion. Macro expansion validates the name,
argument count, and syntax of macro definitions. Macro templates and actual
arguments are represented by temporary, parser-owned AST nodes, and only the
substituted result enters the runtime expression table. The parser frees all
temporary macro nodes on success and failure. Definitions and
`(expand-macro)` calls disappear from the final expression table; the
resulting expanded expressions participate in ordinary runtime scope and
control-flow semantics.

Macros can expand into other macro calls, selected parse-time conditions,
`(instruction)` declarations, `(include)` directives (when include-aware
parsing is enabled), and further macro definitions. A generated instruction
is collected in ordinary `ProgramMetadata`. A generated macro definition is
available to later expansions in the same forward traversal. Includes emitted
from a macro use the expansion site’s containing file to resolve relative
paths. When a macro introduces another macro definition, the inner
parameters shadow outer macro parameters of the same name.

Parser calls written in the macro body are processed normally. Calls
inserted from actual arguments or definitions are not recursively dispatched.
Recursive invocations coming from the expanded macro body, including
mutually recursive macro definitions, are rejected.

#### Capturing macro expansion as AST

An authored `(expand-macro NAME EXPR…)` can also occur in a definition
initializer or a parse-time expression. Instead of reserving runtime
expression slots, it captures the expanded output as independently owned
AST. Zero emitted expressions produce an empty `(seq)`, one produces that
AST itself, and multiple expressions produce a `(seq …)` containing the
emitted siblings in order (including output from `macro-defer`).

```lisp
(macro "list" (var-args)
  (local-define "result" (nil))
  (local-define-reduced "i" argc)
  (macro-repeat argc
    (local-define-reduced "i" (- i 1))
    (local-define "result" (cons (macro-get-arg i) (expand result))))
  (expand result))

(define "some-list" (expand-macro "list" 10 20 30 40 50))
(macro-assert (== (expr-size some-list) 3))
(macro-assert (== (expr-get some-list 1) 10))
(println (descend (stringify some-list)))
```

The `cons` and `nil` calls here are just AST; they need not be runtime
functions. The expansion can be inspected directly by `type-of`,
`stringify`, `show`, `expr-size`, `expr-is-seq` or `expr-get`. A surrounding
value-consuming function can instead reduce the resulting AST. Macro
expansion itself does not reduce ordinary emitted expressions.

Macro bodies, selected branches, loops, generated includes and deferred
expressions retain their ordinary parse-time effects. In particular,
global definitions and instructions created during capture remain visible.
Local definitions are removed after the invocation’s deferred expressions.
The captured output survives that cleanup, and a later substitution does
not recursively dispatch its contents. Actual arguments remain lazy;
finite nested macro calls supplied as arguments can be captured when
selected, while recursive calls from macro bodies remain errors.

#### Preserving a sequence with `macro-emit`

Ordinary emission recursively splices sequences. To keep a whole tree
as one expression during capture, use `(macro-emit EXPR)` inside a macro.
It takes exactly one operand and captures its syntax using the same rules
as a `define` initializer. Use `expand` to insert a global definition.

```lisp
(macro "payload" (args "entry")
  (local-define "result" (expr-get entry 1))
  (macro-emit result))

(define "ROWS" (expand-macro "payload" (notes (seq (seq)))))
(macro-assert (expr-is-seq ROWS))
(macro-assert (== (expr-size ROWS) 1))
(macro-assert (expr-is-seq (expr-get ROWS 0)))
```

Here the outer sequence contains one empty row. Both wrappers survive.
Expansion continues after `macro-emit`. Each additional emission contributes
a sibling in order, even when the emitted tree is an empty sequence.
When expanding directly into runtime code, the usual splicing rules apply.

#### Variadic macros and indexed argument substitution

`(var-args)` accepts any number of actual arguments, including zero.
`(var-args "first" "second")` requires at least two; the declared names
bind the first two arguments in order. Additional arguments need no names.
Fixed `(args …)` declarations still require an exact argument count.

Every macro invocation (fixed or variadic) has a parse-time `argc` name of
type `u32`, containing the number of actual arguments after explicit
`macro-splice` operations but before ordinary syntax expansion, including
named arguments. Use `(descend argc)` to emit this
count; a bare `argc` in ordinary syntax remains a runtime name unless it
is an explicitly declared macro parameter. The implicit binding follows the
usual encounter-order rules: an explicitly declared parameter named `argc`
shadows it, as does a later global definition until that definition is
undefined. The count itself is not a global definition.

`(macro-get-arg INDEX)` selects the actual argument at the zero-based index,
including named arguments. `INDEX` must resolve to a `u32` smaller than the
actual argument count. It is evaluated in the selecting invocation’s
parse-time environment. Selection outside a macro argument environment,
missing or extra index operands, invalid types, and out-of-range indices
are parse errors. There is no separate runtime function or runtime argument
count limit on macro invocations.

In ordinary syntax, `macro-get-arg` substitutes raw syntax just like a
named parameter. A selected call is not evaluated while parsing; it can
emit zero or more expressions if it contains parse-time splicing. In a
parse-time expression, `macro-get-arg` resolves the selected argument under
the same rules as a named parameter, using the original caller’s bindings.
This preserves numeric spelling for `stringify` and syntax classification
for `type-of`. It does not evaluate arbitrary runtime calls.

```lisp
(macro "sum" (var-args "first")
  (+ first
    (define "i" 1)
    (macro-while (< i argc)
      (macro-get-arg i)
      (define "i" (descend (+ i 1))))
    (undefine "i")))

(expand-macro "sum" 10 (+ 10 20) 2)
; Expands to (+ 10 (+ 10 20) 2).
```

```lisp
(macro "last-plus-one" (var-args)
  (macro-assert (> argc 0))
  (descend (+ (macro-get-arg (- argc 1)) 1)))

(expand-macro "last-plus-one" 10 41)
; Emits the literal 42.
```

Nested invocations have independent counts and argument lists. Forwarded
arguments retain their caller’s binding environment; deferred expressions
can access their arguments until the invocation exits. A generated macro
has its own `argc` and indexed argument references. When an outer argument
containing indexed substitution is captured by a generated definition,
its index is resolved while cloning that supplied syntax, before its
caller’s bindings expire. A generated template’s own indexed references
remain unevaluated until expansion.

#### Explicit macro argument splicing

`(macro-splice EXPR)` is valid as a direct actual argument of
`(expand-macro NAME …)`. Its sole operand must resolve to a structural
`(seq …)` AST. The parser replaces the wrapper with the sequence’s immediate
children, in order, before checking macro arity or binding parameters.
An empty sequence supplies zero arguments. Several splices may be mixed
with ordinary arguments. Named parameters, `argc` and `macro-get-arg` all
observe the resulting argument sequence.

```lisp
(define "ROWS" (seq "first" "second" "third"))

(macro "print-rows" (var-args "first")
  (macro-assert (== argc 3))
  (println first)
  (println (macro-get-arg 1))
  (println (macro-get-arg 2)))

(expand-macro "print-rows" (macro-splice ROWS))
```

A literal sequence, a visible definition, a forwarded macro parameter or
an explicit AST transformation can supply the operand. The operand is
inspected in the caller’s environment. Its children remain syntax, not
runtime values; authored children retain their original caller bindings,
and stored or captured syntax is not recursively reprocessed. Only the
operand is inspected eagerly; unused ordinary arguments and unused children
of a literal sequence remain lazy.

Splicing removes exactly one sequence level. A nested sequence still counts
as one argument; use `expr-flatten-seq` explicitly to flatten nested
sequences first. A plain `(seq …)` or `(expand NAME)` passed to a macro
still counts as one argument even if its later substitution emits several
expressions. `macro-splice` is neither a runtime function nor a general
expression-list splice. Using it directly outside an actual argument list,
providing zero or multiple operands, or supplying a non-sequence operand
is a parse error.

#### Expansion diagnostics and resource limits

With optional source mapping enabled, generated expressions retain the
original source location of their template node, or the actual argument node
when substituted. The source registry lazily allocates macro-expansion trace
storage when needed; it is released by `clean_source_registry()`. Evaluation
failures print expansion sites from innermost to outermost, alongside existing
include traces, for example:

```text
[FAIL] Evaluation failed: macros.lisp:3:3: (assert) assertion failed
Expanded from main.lisp:1:1
```

Parsing failures during expansion identify the outer expansion call site,
and preserve available nested expansion sites in a separate trace. With source
mapping disabled, no macro expansion-location tables or source buffers are
retained for diagnostics. Macro definitions from included files remain usable
after their source buffers are released because their temporary AST nodes own
their string data.

Inlining deliberately trades runtime function-call overhead for more parsed
expressions and potentially larger compiled binaries. The implementation
checks the existing expression and expression-allocation capacities while
constructing the **expanded** tree. It detects macro-body recursion cycles
and limits expansion nesting to `PARSER_MAX_DEPTH`. It does not provide
hygienic renaming, implicit temporary variables, or a general-purpose
parse-time evaluator. Expression arguments are substituted
syntactically, so repeated parameters can repeat side effects at runtime.
Parse-time features remain parser operations, never native-function calls.

Compiling to a Lispico binary should serialize the **already expanded final
expression tree** and any host-facing `ProgramMetadata` instructions. The
Pico or another embedding host can inspect that metadata and choose how to
configure storage and execution. Runtime evaluation need not contain the
parser, macro expansion machinery, or command-line parse-time flags; debug
source/expansion maps may be optional binary sections.

### General parse-time metaprogramming and AST splicing

These forms extend the one-pass macro, include and parse-time definition
system. Structural directives are parser operations, not runtime functions.
They cannot be invoked through `(call)` as parser operations. Authored
parser calls disappear from the final runtime expression table; stored AST
inserted without reduction is not reprocessed for further parser calls.

Parse-time value functions return typed values only within the parse-time
expression evaluator. `descend` is the explicit bridge that emits a
descended value into ordinary expression syntax, including outside macros and in
included files. `macro-get-arg` is a syntax substitution operation like a
named macro parameter, and may also be used within parse-time expressions.
Directives such as `instruction`, `error`, `macro-assert` and the loop and
conditional control operands consume parse-time values directly. `define`
reduces its key but stores its initializer as syntax.
They never invoke the runtime evaluator.

#### `(seq)` as a general expression-list splice

`(seq EXPR…)` produces its zero or more contained expressions as **siblings at
the point of expansion**. It is not a runtime special form, does not create an
implicit `(do)` scope, and does not add an extra AST node to the final program.
It works anywhere parse-time expansion works, including in an ordinary call’s
argument list, a `(do)` body, another macro, or an included file:

```lisp
(+ 1 (seq 2 3))
; Expands to: (+ 1 2 3)

(macro "three" (args) (seq 2 3 4))
(+ 1 (expand-macro "three"))
; Expands to: (+ 1 2 3 4)
```

A list of call arguments is not treated differently from a `(do)` expression
list. The parser does **not** reject expansion merely because it changes the
number of arguments in a surrounding call. Normal evaluation semantics and
argument-count validation apply to the generated call. In particular,
`(seq)` is allowed inside nested argument lists, just like `(include)` and
`(expand-macro)`. An empty `(seq)` contributes no expressions.
`(macro-if)` follows the same rules.

`(seq)` may explicitly wrap a macro body or a selected `(when-defined)` /
`(when-not-defined)` body, although those existing constructs already splice
their bodies without introducing scopes:

```lisp
(when-defined "DEBUG"
  (seq
    (println "One")
    (println "Two")))

(macro "emit-two" (args)
  (seq (println "One") (println "Two")))
```

By contrast, `(do EXPR…)` emits **one ordinary runtime expression**, with its
existing scope and control-flow semantics. There is no implicit `(do)` wrapper.

Splices may be nested. Children are parsed or expanded from left to right, so
`define`, `instruction`, `include`, and other parse-time effects take place in
source order. Empty splices do not count as source expressions for
`include-once`; a splice containing an ordinary expression does. Neither the
wrapper nor its name occupies a final expression slot or text allocation.
Transparent nesting still counts towards `PARSER_MAX_DEPTH` along with
ordinary list nesting. A splice in an actual macro argument remains raw
syntax until that argument is substituted; it does not change the declared
macro’s parameter count.

`seq` only splices expression lists. It is not a literal-producing function,
and does not change the parse-time operand grammar of `error`,
`stringify`, `show`, or `type`.

#### `(expand)` — inserting stored AST

`(expand NAME)` substitutes the AST associated with a parse-time binding.
The operand must be a bound name. Sequences splice their elements as siblings;
a flag expands to `1`. The inserted AST is not recursively processed for
other parse-time calls. The operation works within and outside macros.

#### `(expand-from)` — inserting stored AST by a computed key

`(expand-from KEY)` evaluates exactly one parse-time expression, which must
produce a nonempty string without embedded NUL bytes. It looks up that
string in the same visible binding namespace as `expand`. A missing
binding or a non-string key fails parsing. String keys are not limited by
runtime symbol name length.

Only the key is reduced. The retrieved AST can have any stored type,
including a scalar, a name or an unreduced runtime expression. Like
`expand`, a surrounding value consumer may reduce the retrieved syntax,
but insertion itself does not recursively process its parse-time calls.

Capturing an expansion in a definition or inspecting it preserves all
structural `seq` markers, including empty and deeply nested sequences.
Emitting either expansion into an expression list recursively splices
nested sequences in place, in source order. A plain expansion supplied as
a macro argument still counts as one argument; explicit `macro-splice`
inserts only the immediate children of the sequence.

```lisp
(define "items" (seq 1 (seq 2 (seq (seq) 3 (seq 4)))))
(define "direct" (expand items))
(define "indirect" (expand-from (str "it" "ems")))
(macro-assert (expr-is-seq direct))
(macro-assert (expr-is-seq indirect))
(macro-assert (== (expr-size direct) 2))
(macro-assert (== (show direct) (show indirect)))
(println-poly (expand items)) ; 1234
(println-poly (expand-from "items")) ; 1234
```

See `examples/expand-and-expand-from.lisp` for a complete comparison,
including explicit argument splicing and an unreduced runtime expression.

#### `(descend)` — emitting parse-time literals

`(descend PARSE-TIME-EXPR)` evaluates exactly one parse-time expression and
emits its resulting literal into the runtime AST. No `descend` wrapper or
parse-time function call remains in the expression table. Numeric results
retain their genuine type; boolean expressions produce `u32` values `0` or
`1`. Resolved names (macro arguments, definitions or names produced by
`type`) become runtime name expressions. Bare operands without a
binding or a definition remain invalid; use `type name "foo"` to explicitly
produce a name or `stringify` to obtain its text.

```lisp
(descend (!= (kind-of "DEBUG") empty-kind))
(descend (> 10 2))
; Produces 1 (u32).
(descend (type s (> 10 2)))
; Produces "1".
(descend (or 1 (== (type-of unknown) u32)))
; Produces 1 without resolving the second operand.
```

All internal function names remain ordinary call heads in ordinary source.
A name with a runtime counterpart uses that runtime function there; other
names can be defined by the program or registered by the host. Inside a
parse-time expression, `type`, `str`, arithmetic and the other supported
functions evaluate during parsing. An outer `descend` emits their result;
no additional `descend` is required for nested operands.

`(str STRING-EXPR…)` concatenates zero or more parse-time string
expressions, like runtime `(str)` but without evaluating runtime calls.
It returns an ordinary string literal, preserves embedded `\0` bytes,
inserts no separators, and accepts an empty argument list (producing `""`).
Numeric fragments must be explicitly converted or stringified. Each
fragment is resolved once, in source order. The result is bounded by the
expression allocation’s string-length limit, not `EVAL_ARG_CAPACITY`.

```lisp
(macro "describe" (args "arg1" "arg2")
  (descend
    (str
      (stringify arg1)
      " is greater than "
      (stringify arg2)
      ": "
      (type s (> arg1 arg2)))))

(println (expand-macro "describe" 1_000 20))
; Prints: 1_000 is greater than 20: 1
```

String-producing parse-time expressions can also be used in `error`:

```lisp
(error (str "Comparison: " (type s (> 10 2))))
; Parsing fails with “Comparison: 1”.
```

#### `(macro-if)` branch selection

`(macro-if CONDITION THEN [ELSE])` evaluates its condition **while parsing**,
then expands **only** the selected branch at the call site. `ELSE` is optional;
when omitted and the condition is false, the construct contributes no
expressions. A branch may be one expression, `(seq EXPR…)`, `(do EXPR…)`,
`(expand-macro …)`, or another `(macro-if …)`; the selected expansion may
produce zero, one, or multiple siblings at **any expression-list position**.
No rule requires a selected branch to yield exactly one expression.

```lisp
(macro-if (!= (kind-of "DEBUG") empty-kind)
  (seq
    (include "debug.lisp")
    (println "Debug mode"))
  (seq
    (include "release.lisp")
    (println "Release mode")))

(macro "choose-arguments" (args "value")
  (macro-if (== (type-of value) u32)
    (seq 2 3)
    4))

(+ 1 (expand-macro "choose-arguments" 10))
; Expands to: (+ 1 2 3)

(+ 1 (expand-macro "choose-arguments" "text"))
; Expands to: (+ 1 4)
```

`(macro-if)` works **both inside and outside macros**, including files read
through `(include)`. Definition predicates consult the existing typed definition
context, initialized by `-D` and changed by `(define)` and `(undefine)` in
encounter order, including selected branches, includes, and macro expansions.
`(when-defined)` and `(when-not-defined)` remain supported as shorter
alternatives. Only the chosen branch is processed for includes, declarations,
instructions, errors, and further expansions. An unchosen branch has no
parse-time or runtime effects; ordinary lexical/structural checks still apply.
The condition must resolve to a numeric value, with zero false and nonzero true,
just like `macro-assert`. Exactly two or three operands are required. The
wrapper itself does not count as an ordinary source expression for
`include-once`; only selected expressions affect its placement. Selected
`macro-defer` registrations belong to the current macro invocation as usual.

#### `(macro-repeat)` and `(macro-while)` loops

`(macro-repeat COUNT EXPR…)` resolves its `u32` count once, then expands the
body that many times. `(macro-while COND EXPR…)` resolves its numeric
condition before every iteration, including the first; zero is false and
nonzero is true. Both require at least one body expression. Multiple body
expressions are expanded in source order without a `seq` wrapper:

```lisp
(define "i" 0)
(macro-repeat 5
  (descend i)
  (define "i" (descend (+ i 1))))
(undefine "i")
; Emits five sibling literals: 0 1 2 3 4.

(define "i" 0)
(macro-while (< i 5)
  (descend i)
  (define "i" (descend (+ i 1))))
(undefine "i")
; Emits the same five literals.
```

Each iteration expands the original syntax anew, observing current macro
bindings and definitions. The count of a `macro-repeat` is unaffected
by later definition changes. Loops work inside and outside macro expansions,
including at argument-list positions. No implicit runtime scope, counter,
macro invocation, or definition restoration is introduced. Use an explicit
`do` for a scoped runtime expression, or `(seq)` for an intentionally empty
body. An ordinary runtime control-transfer expression remains runtime code.
There is no indefinite one-argument `macro-repeat` form and no parse-time
break or continue operation.

A zero-iteration loop does not expand its body or register defers. Loops are
transparent to `include-once` placement, and selected body expressions follow
the existing rules in encounter order. Deferred registrations belong to the
current macro invocation, not the loop iteration, and resolve their operands
when that invocation finishes. Any failure stops expansion immediately and
releases owned temporary storage through the normal parser cleanup.

Existing expression, allocation and nesting limits still apply. There is no
additional iteration limit; a nonterminating parse-time loop can prevent
parsing from finishing. A configurable iteration limit may be added later.

All parse-time functions use the same evaluation context. The
following functions return values during parsing; they do not implicitly emit
expressions. Use `descend` to emit a value in ordinary source.

| Internal parse-time function     | Meaning                                       |
| ---                              | ---                                           |
| `(get KEY)`                      | Look up a name or string key.                 |
| `(kind-of KEY)`                  | Return the visible parse-time symbol kind.    |
| `(type TYPE VALUE)`              | Convert a literal to a resolved type.         |
| `(bit-cast TYPE VALUE)`          | Reinterpret all 32 numeric bits.              |
| `(host-endianness)`              | Byte order of the parsing host.               |
| `(type-of AST)`                  | Return the type of an unreduced AST fragment. |
| `(expr-size EXPR)`               | Count immediate AST children.                 |
| `(expr-is-seq EXPR)`             | Test whether an AST is a sequence.            |
| `(stringify ARG)`                | Render literal or expression syntax.          |
| `(show ARG)`                     | Render typed literal or expression.           |
| `(str STRING-EXPR…)`             | Concatenate string expressions.               |
| `(str-len STRING)`               | Byte count before the first NUL.              |
| `(str-size STRING)`              | Full byte count, including NULs.              |
| `(str-char STRING [INDEX])`      | Read a byte as a `u32`.                       |
| `(str-from-chars BYTE…)`         | Construct a string from u32 bytes.            |
| `(str-slice STRING FROM LENGTH)` | Select an exact byte range.                   |
| `(str-take STRING N)`            | Select the first N bytes.                     |
| `(str-drop STRING N)`            | Skip the first N bytes.                       |
| `(has-env-var KEY)`              | Test environment variable presence.           |
| `(read-env-var KEY [DEFAULT])`   | Read an environment string.                   |

#### AST inspection

`(expr-size EXPR)` returns the number of immediate children as `u32`.
`(expr-is-seq EXPR)` returns `1` for a structural `seq` and `0` for an
ordinary list. `(expr-get EXPR INDEX)` selects one immediate child at a
zero-based `u32` index. All three require an operand of type `expr` and
inspect it without reducing it. `expr-get` reduces its index, not its
selected child. An out-of-bounds index or a non-`u32` index fails parsing.

Ordinary lists include their function-name position at index zero. A
structural sequence excludes its `seq` marker from both indexing and
counting. Nested lists and sequences count as single children; they are
not recursively flattened during inspection. An empty list or sequence
has size zero, and every index is out of bounds.

```lisp
(define "TREE" (+ 1 (* 2 3)))
(macro-assert (== (expr-size TREE) 3))
(macro-assert (== (expr-is-seq TREE) 0))
(macro-assert (== (type-of (expr-get TREE 0)) name))
(macro-assert (== (stringify (expr-get TREE 0)) "+"))
(macro-assert (== (expr-get (expr-get TREE 2) 1) 2))
(define "PART" (expr-get TREE 2))
(expand PART) ; (* 2 3)
(descend (expr-get TREE 2)) ; 6

(define "ITEMS" (seq 10 (seq 20 30) 40))
(macro-assert (expr-is-seq ITEMS))
(macro-assert (== (expr-size ITEMS) 3))
(macro-assert (expr-is-seq (expr-get ITEMS 1)))
(macro-assert (== (expr-size (expr-get ITEMS 1)) 2))
(+ (expr-get ITEMS 1)) ; (+ 20 30)
```

Like `macro-get-arg`, `expr-get` is an explicit AST substitution operation.
It works directly in runtime-bound syntax, definition initializers and
macro bodies, including function-name positions. The inserted child is
not recursively processed for substitutions or structural parse-time
functions. A definition containing a selected child owns its own copy.
A surrounding value-consuming function may reduce selected syntax, but
inspection does not modify the stored tree.

`expr-size` and `expr-is-seq` are parse-time value functions: use `descend`
to emit their results into runtime syntax. There are no runtime counterparts
to the three inspection functions. Child selection walks the linked list of
children, so repeated indexed traversal of a large list can take quadratic
time.

#### Sequence flattening

`(expr-flatten-seq EXPR)` requires an unreduced `expr` operand and returns
an independently owned expression. It recursively removes nested structural
`seq` wrappers, splicing their children in order, even inside ordinary lists.
The root remains an expression of the same kind (ordinary list or sequence),
including empty and singleton sequences. Empty nested sequences disappear.
Literal runtime names spelling `seq` do not designate structural sequences.

```lisp
(define "TREE" (seq 10 (seq 20 (seq 30 40)) (+ 1 (seq 2 3))))
(define "FLAT" (expr-flatten-seq TREE))
; FLAT contains (seq 10 20 30 40 (+ 1 2 3)).
(macro-assert (expr-is-seq FLAT))
(macro-assert (== (expr-size FLAT) 5))
(println (descend (show TREE)))
(println (descend (show FLAT)))
```

Like `expr-get`, this is an explicit AST substitution operation, not a
runtime function. It uses syntax inspection to obtain its operand and does
not reduce or execute stored expressions, mutate the original tree, or
recursively process substitutions in its result. A surrounding value consumer
may subsequently reduce the result. Flattening an already flattened tree
preserves its structure.

#### Operand reduction rules

Reduction is lazy: an expression remains syntax until `descend` explicitly
requests reduction or a value-consuming parse-time function needs its
value. Invoking a function is distinct from inspecting the AST representing
that invocation. For example, inspecting an arithmetic call does not perform
arithmetic, even when all of its operands are literals.

**Value-consuming functions** reduce their operands as needed:

- Arithmetic: `+`, `-`, `*`, `/`, `div`, `mod`, `floor`, `ceiling`, `round`,
  `trunc`, `abs`, `min`, `max`, `clamp`, `pow`, `sqrt`, `log`, `log10`,
  `exp`, `sin`, `cos`, `tan`, `asin`, `acos`, `atan`, `atan2`, `hypot`.
- Comparisons: `==`, `!=`, `<`, `<=`, `>`, `>=`.
- Boolean operations: `and`, `or`, `not`, `xor`. `and` and `or` reduce only
  operands reached by short-circuit evaluation.
- Bitwise operations: `bit-and`, `bit-or`, `bit-xor`, `bit-not`, `bit-shl`,
  `bit-shr`, `bit-sar`, `bit-rol`, `bit-ror`, `bit-cast`, `host-endianness`.
- Optional bitwise operations (unless `LISPICO_NO_BITWISE_EXTRAS` is
  defined): `bit-count`, `bit-clz`, `bit-ctz`, `bit-test`, `bit-set`,
  `bit-clear`, `bit-toggle`, `bit-reverse`, `bit-bswap`.
- String operations: `str`, `str-from-chars`, `str-len`, `str-size`,
  `str-char`, `str-slice`, `str-take`, `str-drop`.
- Type conversion: `type` (both the target type and the operand).
- Environment access: `has-env-var`, `read-env-var` (including an optional
  default value).
- Namespace inspection: `kind-of`, `define-ref` (the string key, not the
  bound AST).
- Explicit reduction: `descend`.
- Standalone operations: `define-reduced`, `local-define-reduced` (key and
  initializer), `undefine` (name), `include` (path), `instruction`
  (name and arguments), `macro-assert` (condition and diagnostic string
  fragments, even on success), `error` (string fragments).

**Syntax-consuming functions** do not implicitly reduce the inspected,
stored or substituted AST:

- `type-of`, `stringify`, `show` — inspect AST, regardless of whether it
  could be reduced.
- `error-poly` — stringify unreduced syntax fragments and fail parsing.
- `expr-size`, `expr-is-seq` — inspect the immediate children or sequence
  kind of an unreduced expression.
- `expr-flatten-seq` — flatten nested sequences without reducing their AST.
- `expand` — substitute a bound AST; a surrounding value-consuming
  function may subsequently reduce it.
- `seq` — splice sibling expressions without reducing them to values.
- `macro-emit` — preserve one syntax tree during macro capture.
- `macro-defer` — register body syntax for later structural processing.

Explicit reduction and substitution wrappers are still recognized by
syntax inspection. Structural processing of a body can execute authored
parse-time functions; it is not the same as reducing a body to a value.

**Mixed-operand functions** reduce particular operands but preserve others:

| Function                           | Reduced operands            | Preserved syntax                        |
| ---                                | ---                         | ---                                     |
| `define`, `local-define`           | Name                        | Initializer                             |
| `macro`                            | Name                        | Parameters and body                     |
| `expand-macro`                     | Name                        | Actual arguments                        |
| `macro-get-arg`                    | Index                       | Selected argument, in syntax contexts   |
| `expr-get`                         | Index                       | Inspected expression and selected child |
| `get`                              | Computed key, if needed     | Name key or retrieved AST               |
| `expand-from`                      | String key                  | Retrieved AST                           |
| `macro-if`                         | Condition                   | Selected branch                         |
| `macro-repeat`                     | Count                       | Body                                    |
| `macro-while`                      | Condition on each iteration | Body                                    |
| `when-defined`, `when-not-defined` | Lookup key                  | Selected body                           |

For `get`, `macro-get-arg`, `expr-get` and `expand-from`, the surrounding
context determines whether retrieved syntax is reduced. An inspection
function preserves a direct ordinary call to `get` as an expression; use
`descend` to invoke it there.
`macro-get-arg` and `expr-get` are explicit substitution wrappers, so their
indices are resolved even in syntax inspection. An authored `expand-macro`
is also an explicit wrapper: syntax inspection captures its output, while
value consumption may additionally reduce it. Reduction never updates the
stored AST of a definition or argument.

The three string queries share their runtime counterparts’ implementations
and return `u32` values. `str-len` counts bytes before the
first NUL (or all bytes when there is no NUL); `str-size` counts all
bytes, including embedded NULs. `str-char` reads an unsigned byte at a
zero-based `u32` index, including NUL bytes and bytes after them. As with
`str-char`, the index may be omitted only for a one-byte string, in which
case it defaults to zero. An out-of-bounds index fails parsing. These are
byte operations, not Unicode code-point operations. All operands are
resolved dynamically.

`str-from-chars` accepts zero or more `u32` byte values in the inclusive
range `0`–`255`. It constructs a string containing those bytes in order,
including embedded NULs and bytes that are not valid standalone UTF-8.
With no arguments it produces an empty string. Invalid types and values
outside the byte range fail parsing; there is no implicit conversion or
truncation. At runtime the same function allocates a new mutable string.
The usual runtime argument-count limit applies there; at parse-time the
number of bytes is bounded by the parser’s string and storage limits.

`str-slice` selects `LENGTH` bytes starting at the zero-based index `FROM`;
`str-take` selects the first `N` bytes and `str-drop` skips the first `N`
bytes. All indexes and counts must be `u32`. Out-of-bounds ranges fail
parsing rather than being clamped. Empty ranges are valid, including at the
end of a string. Embedded NULs count as ordinary bytes. These functions
share the runtime range validation, but parse-time results are independent
literal strings, not borrowed runtime views. None of these operations
modifies its operands.

```lisp
(define "TEXT" (descend (str-from-chars 65 0 66)))
(define "TAIL" (descend (str-drop TEXT 1)))
(macro-assert (== (str-size TAIL) 2))
(macro-assert (== (str-char TAIL 0) 0))
(descend (str-slice TEXT 2 1)) ; "B"
```

Both environment functions resolve their operands during parsing and return
a value. The key must be a nonempty string without `=` or embedded
NUL bytes. `has-env-var` returns a `u32` boolean, including true for an
existing empty value. `read-env-var` returns a string snapshot; its
optional string default is used for absent or empty values. Without a default,
an absent variable fails parsing, whereas an existing empty value returns
`""`. A supplied default is resolved and validated even when it is not used.
Default strings preserve embedded NUL bytes. Neither function changes the
process environment. The emitted values do not read the environment again
at runtime.

```lisp
(define "KEY" (descend (str "HO" "ME")))
(descend (has-env-var KEY))
(descend (read-env-var KEY "/"))
```

`macro-assert` is a structural parse-time directive; it emits no expression
on success.

The following additional internal functions share their spelling with runtime
operations. They also evaluate during parsing only in parse-time contexts.

| Internal parse-time function         | Meaning                                          |
| ---                                  | ---                                              |
| `(== A B)` / `(!= A B)`              | Strict literal equality/inequality.              |
| `(< A B)` / `(<= A B)`               | Strict literal ordering.                         |
| `(> A B)` / `(>= A B)`               | Strict literal ordering.                         |
| `(and COND…)`                        | Lazy, left-to-right short-circuit conjunction.   |
| `(or COND…)`                         | Lazy, left-to-right short-circuit disjunction.   |
| `(not COND)`                         | Logical negation of one numeric operand.         |
| `(xor COND…)`                        | True _iff_ an odd number of operands are truthy. |
| `+`, `-`, `*`, `/`, `div`, `mod`     | Basic numeric arithmetic.                        |
| `floor`, `ceiling`, `round`, `trunc` | Numeric rounding.                                |
| `abs`, `min`, `max`, `clamp`         | Numeric magnitude and bounds.                    |
| `pow`, `sqrt`, `log`, `log10`, `exp` | Powers, roots and logarithms.                    |
| `sin`, `cos`, `tan`, `asin`, `acos`  | Trigonometric functions.                         |
| `atan`, `atan2`, `hypot`             | Trigonometry and vector magnitude.               |

`not` and `xor` share their runtime implementations, including numeric
truth conversion and diagnostics. Unlike `and` and `or`, they eagerly
resolve all operands from left to right. Numeric types may be mixed, and
both operations return normalized `u32` booleans. Empty `xor` is false;
`not` requires exactly one operand. The runtime argument capacity does
not apply to parse-time `xor`. A skipped operand of an outer `and` or `or`
is still not evaluated. Ordinary `not` and `xor` calls remain runtime calls.

```lisp
(descend (not false)) ; 1
(descend (xor 1 -2 0.5)) ; 1
(macro-assert (not (xor true true)))
```

All 27 mathematical operations share their calculation and validation with
runtime stdlib. Their argument counts, strict numeric types, left-to-right
arithmetic, overflow checks and finite-value behavior are unchanged. In
particular, unsigned basic arithmetic wraps modulo 2³², signed overflow
fails, and operations that permit non-finite `f32` results at runtime also
permit them during parsing. No runtime argument capacity limit applies to
parse-time arithmetic. The arguments are resolved eagerly from left to right.
Generated numeric results have canonical spelling and retain their exact
typed bits; they are not reparsed from decimal text.

All [bitwise operations](#bitwise-operations), including `bit-cast` and
optional extras when enabled, are also parse-time functions with shared
runtime validation. Use `descend` to emit the result:

```lisp
(define "MASK" (descend (bit-shl 1 7)))
(macro-assert (== MASK 128))
(descend (bit-or MASK 15))
(descend (bit-cast f32 0x3F800000))
(descend (bit-cast u32 (bit-cast f32 0x7F812345)))
```

```lisp
(define "CAPACITY" (descend (* 80 25)))
(macro-assert (== CAPACITY 2000))
(descend (+ CAPACITY 1))
(descend (type s (pow 2 10)))
```

`(descend PARSE-TIME-EXPR)` explicitly emits a parse-time expression’s value,
including a definition reference. For example, `(descend (< 1 2))` emits
`1`, whereas `(< 1 2)` alone remains a runtime call.

`kind-of` accepts one expression resolving to a nonempty string without
embedded NUL bytes. It returns the visible symbol kind, including temporary
macro arguments. It does not accept a name literal; use `stringify` to
convert name syntax to a string. `when-defined` and `when-not-defined`
observe the same namespace. The result is independent of the stored value.
`type-of` returns a `u32` AST type identifier, not a boolean.

```lisp
(define "FLAG" (descend false))
(+ 2 (descend (!= (kind-of (str "FL" "AG")) empty-kind))) ; 3
(descend (== (kind-of "FLAG") empty-kind)) ; 0
(define "KEY" (descend (type name "FLAG")))
(descend (!= (kind-of (stringify KEY)) empty-kind)) ; 1
(descend (==
  (kind-of (stringify (descend (type name "MISSING"))))
  empty-kind)) ; 1
(define "TYPE" (descend i32))
(descend (type TYPE 42))
(descend (type (get "s") 42)) ; "42"
(descend true) ; 1
(descend false) ; 0
```

The parser initially provides the following ordinary parse-time definitions:

| Name             | `u32` value               |
| ---              | ---:                      |
| `u32`            | 1 (`TYPE_U32`)            |
| `i32`            | 2 (`TYPE_I32`)            |
| `f32`            | 3 (`TYPE_F32`)            |
| `s`              | 4 (`TYPE_STRING`)         |
| `name`           | 100 (parse-time only)     |
| `expr`           | 101 (classification)      |
| `true`           | 1                         |
| `false`          | 0                         |
| `empty-kind`     | 0 (`SYM_EMPTY`)           |
| `var-kind`       | 1 (`SYM_VARIABLE`)        |
| `native-fn-kind` | 4 (`SYM_NATIVE_FUNCTION`) |
| `macro-kind`     | 200 (parse-time only)     |

The following thirteen numeric constants are also initially defined, using
exactly the same typed C values as runtime stdlib registration:

| Name               | Type  | Value          |
| ---                | ---   | ---            |
| `pi`               | `f32` | π              |
| `e`                | `f32` | Euler’s number |
| `byte-order-le`    | `u32` | 1              |
| `byte-order-be`    | `u32` | 2              |
| `u32-min`          | `u32` | 0              |
| `u32-max`          | `u32` | 4_294_967_295  |
| `i32-min`          | `i32` | -2_147_483_648 |
| `i32-max`          | `i32` | 2_147_483_647  |
| `f32-min`          | `f32` | `-FLT_MAX`     |
| `f32-max`          | `f32` | `FLT_MAX`      |
| `f32-min-positive` | `f32` | `FLT_MIN`      |
| `f32-true-min`     | `f32` | `FLT_TRUE_MIN` |
| `f32-epsilon`      | `f32` | `FLT_EPSILON`  |

Macros and global definitions replace one another under the same name.
`undefine` removes the visible local definition first, or otherwise removes
the global binding, including a macro or native parse-time function. An
overridden initial global binding does not reappear. Macro arguments shadow
older global bindings, and newer global bindings shadow arguments until
removed. Local definitions take precedence over both. An active macro
invocation retains its original definition through
its deferred operations, even when replaced or removed during expansion.

All native parse-time functions have kind `native-fn-kind`. A standalone
function such as `when-defined` or `macro` cannot be invoked in a parse-time
value expression. Overriding a native function prevents invoking its
original implementation. Runtime functions are independent of this namespace.

CLI and host definitions override these initial values. Source `define`
and `undefine` can replace or remove them; they are not reserved names.
`type-of` inspects the supplied or stored AST without reducing expression
lists, even when they are valid parse-time expressions. A direct unbound
name, macro or native parse-time function causes a parse-time failure; use
`kind-of` to inspect symbol kinds. A bound AST containing a name remains
`name` regardless of whether that name is defined. Explicit `descend`
requests reduction. `expr` is an AST classification, not a conversion
target or CLI definition type. Initial type identifiers are independent of
their runtime counterparts. The numerical identifiers remain unchanged if
their initial bindings are overridden.

```lisp
(define "TYPE" (descend u32))
(descend (== (type-of (descend (< 123 321))) TYPE)) ; 1
(descend (!= (type-of (descend (< 123 321))) 3)) ; 1
(arr-new "foo" (descend u32) 16)
(define "ARR-TYPE" (descend u32))
(arr-new "bar" (descend ARR-TYPE) 16)
```

`type-of` inspects the unreduced AST kind of expressions, definitions, named
macro arguments and `macro-get-arg`. A supplied bare name remains `name` even
when defined; a stored expression remains `expr`. Explicit `descend` requests
reduction. The same rule applies to forwarded arguments and captured AST
fragments.

```lisp
(define "FOO" 42)
(macro "inspect" (args "x")
  (macro-assert (== (type-of x) name))
  (macro-assert (== (stringify x) "FOO"))
  (macro-assert (== (type-of (macro-get-arg 0)) name))
  (macro-assert (== (type-of (descend x)) u32)))
(expand-macro "inspect" FOO)
```

These lookups never consult runtime variables. Inspection of an unreduced
stored or supplied expression such as `(/ 1 0)` does not execute it.
Explicitly reducing it still fails.

Both `(and)` and `(or)` evaluate left to right and **short-circuit**.
As at runtime, numeric zero is false and nonzero is true; `(and)` with no
arguments is true and `(or)` with no arguments is false.
The remaining operands of `(and (!= (kind-of "FEATURE") empty-kind) …)` are
not evaluated when `FEATURE` is absent.
The same laziness applies to nested comparisons and transformations: only
operands needed to determine the selected branch are evaluated.

```lisp
(macro "check" (args "arg1" "arg2")
  (macro-if
    (and
      (or
        (== (type-of arg1) u32)
        (== (type-of arg1) i32))
      (== (type-of arg2) s))
    (seq (foo) (bar))
    (seq (baz) (bzz))))
```

#### Strict literal comparisons and explicit conversions

The six parse-time comparisons use the same **strict type checking** as
Lispico’s runtime comparisons. They compare two literal values of the same
type and return a parse-time boolean result (`u32` false/true). They never
implicitly promote `u32`, `i32`, or `f32` or silently accept type mismatches.
This applies to both equality and ordering:

| Condition expression          | Result                                            |
| ---                           | ---                                               |
| `(== 123 123)`                | True (`u32` with `u32`).                          |
| `(== 123 123.0)`              | **Parse-time failure** (different types).         |
| `(== 123 (type u32 123.0))`   | True after explicit conversion.                   |
| `(< -1 (type i32 1))`         | True after explicit conversion.                   |
| `(== "foo" "foo")`            | True.                                             |
| `(< "abc" "abd")`             | True.                                             |
| `(== "123" 123)`              | **Parse-time failure** (different types).         |
| `(== arg1 arg2)`              | Compare resolved literals when their types match. |
| `(== some-name some-name)`    | True if the name is bound or defined.             |
| `(== (stringify arg1) "foo")` | True for the name or string `foo`.                |
| `(== unknown unknown)`        | **Parse-time failure** if not bound or defined.   |

String comparisons must match runtime `(==)`, `(!=)`, `(<)`, `(<=)`, `(>)`,
and `(>=)` **exactly**: compare the common byte prefix using `memcmp()`, then
compare byte lengths when the prefixes are equal. Do not use `strcmp()`;
embedded `\0` bytes are meaningful. For numeric comparisons, use the
respective `u32`, `i32`, or `f32` comparison directly, matching runtime
semantics for equal-typed operands.

In parse-time comparisons, unquoted references such as `arg1` and `arg2`
refer to macro parameters or local or global parse-time definitions. Resolve the
binding or definition first, then compare its literal value. A bare operand
without a binding or definition is a parse-time error. A resolved value is
not invalid merely because it has the `name` kind.

Two supplied `name` arguments may be compared with `==` or `!=` using their
exact spelling. A `name` compared with another kind fails strict type
checking. Ordering a `name` is not supported; its diagnostic should suggest
`stringify` to compare names as strings, including lexicographical
ordering and name-versus-string comparisons. For example:

```lisp
(macro "check-name" (args "arg1" "arg2")
  (macro-if
    (and
      (== (type-of arg1) name)
      (== (type-of arg2) name)
      (== arg1 arg2))
    (println "Names are equal")))

; Stringify when comparing name text with a string literal, or ordering names.
(macro "check-name-text" (args "arg1")
  (macro-if (== (stringify arg1) "foo")
    (println "Argument spells foo")))
```

#### `(type)` for explicit literal conversions

In a parse-time expression, `(type TYPE VALUE)` performs the same scalar
conversions, range checks, truncation and formatting as runtime `(type)`.
`TYPE` is a parse-time expression resolving to a supported `u32` type number.
Initial type definitions, macro parameters and computed type identifiers all
work. The `name` target is parse-time only and converts strings into name
expressions. Unquoted names are not runtime symbol lookups; use `stringify`
for name text. Supported internal calls can be nested freely; unsupported
runtime-only calls are rejected without evaluation.

In ordinary source, `(type …)` is a runtime call. Use `descend` to emit a
converted literal during parsing:

```lisp
(var "signed" (descend (type i32 123)))
(var "float" (descend (type f32 123)))
(var "decimal-text" (descend (type s 1_000_000)))
; The last value is the string literal "1000000".

(macro-if (== 123 (type u32 123.0))
  (println "Same value and type"))
```

The `name` target produces an ordinary `EXPR_NAME` from a string, without
looking up the symbol during parsing. For example:

```lisp
(var "smth" 42)
(assert (== (descend (type name "smth")) 42))
(assert (== (descend (type name (str "sm" "th"))) 42))
(assert (== (descend (stringify (descend (type name "smth")))) "smth"))
(assert (== ((descend (type name "+")) 1 2) 3))
```

The string must be nonempty, shorter than `SYMBOL_NAME_SIZE` in bytes, and
contain no embedded NUL. The string is a symbol key, not source to reparse;
keys such as `"a b"` and `"123"` work if defined through string-based symbol
operations. The ordinary runtime name resolution rules apply, including
undefined variables and reserved names such as `empty`. Generated names
can also be passed through macro arguments, inspected by `type-of`,
compared with other names, or emitted via `descend`. They are not a new
runtime value type. Generating a name does not reparse it as a new
parse-time operation.

`(type s 1_000_000)` produces `"1000000"`, following runtime numeric
formatting. By contrast, `(stringify 1_000_000)` produces
`"1_000_000"`. The parser must construct a **genuinely typed literal** for
numeric conversions: `(type i32 123)` must not collapse to an ordinary
untyped source `123` (which would parse as `u32`) or survive as a runtime
`(type i32 123)` call. Converted numeric literals retain their type through
macro forwarding. The `type-of` function can inspect that type without
reparsing numeric text; the future binary compiler will need to preserve it.

#### `(stringify)` and source-spelling preservation

`(stringify ARG)` is a **parse-time AST transformation**, not a runtime
string conversion. It accepts a direct literal, a bound or supplied AST
fragment, or an explicitly reduced value. Unreduced
expression trees are rendered using the Lispico expression renderer shared
with `--debug-expressions`, without evaluating their contents or emitting
them into runtime storage.

| Source syntax (or substituted argument) | Generated string literal                |
| ---                                     | ---                                     |
| `some-variable` (supplied `EXPR_NAME`)  | `"some-variable"`                       |
| `some-variable` (unbound direct name)   | Parse-time failure                      |
| `"some-variable"` (`EXPR_STRING`)       | `"some-variable"` (identity of value)   |
| `1_000_000` (`u32`)                     | `"1_000_000"`                           |
| `-1_000` (`i32`)                        | `"-1_000"`                              |
| `1_234.5_0` (`f32`)                     | `"1_234.5_0"`                           |
| `1.25e+3` (`f32`)                       | `"1.25e+3"`                             |
| `(descend (type s 1_000_000))`          | `"1000000"` (converted string identity) |
| `(+ 1 2)`                               | `"(+ 1 2)"`                             |
| `(descend (+ 1 2))`                     | `"3"`                                   |
| `(str "x")`                             | `"(str \"x\")"`                         |
| `(descend (str "x"))`                   | `"x"`                                   |
| `(println "x")`                         | `"(println \"x\")"`                     |
| `(seq 1 2 3)`                           | `"1 2 3"`                               |
| `(seq)`                                 | `""`                                    |

A directly stringified numeric literal preserves its **original source
spelling**, including underscores, signs, base prefixes, decimal points and
exponent notation. It is not reformatted from its parsed value. The parser
retains the original numeric lexeme through temporary AST creation, macro
substitution and nested forwarding. Existing strings retain their **string
value**, not an extra layer of quote characters. Once an explicit `type`
conversion produces a new typed literal, a subsequent stringify uses that
new literal’s canonical representation instead of the original number’s
spelling.

Inside an unreduced expression tree, numbers and strings use the debug
renderer’s canonical source representation, including escaping, indentation
and reconstruction of typed literals. Directly supplied expressions are
rendered without reduction, just like stored and substituted expressions.
Use `descend` to explicitly reduce an expression before stringifying it.

```lisp
(define "FOO" (+ 1 2 bar))
(define "ITEMS" (seq 1 2 3))
(define "EMPTY" (seq))
(define "bar" 321)
(descend (stringify FOO)) ; "(+ 1 2 bar)"
(descend (stringify (descend FOO))) ; "324"
(descend (stringify ITEMS)) ; "1 2 3"
(descend (stringify EMPTY)) ; ""
```

A stored `seq` is rendered as its sequence of expressions, separated by
spaces, rather than a `(seq …)` call. Empty sequences contribute no text.
Nested sequence wrappers at the sequence level are also flattened. There
is no trailing newline or separator. A flag definition still renders as
`"1"`.

Inside a list, `stringify` and `error-poly` preserve structural sequence
arguments, including empty ones. For example, stringifying a stored
`(song (seq a-minor a-minor))` retains the inner `(seq …)` so reparsing
the text as a definition preserves the structure seen by `expr-is-seq`.

```lisp
(macro "freeze-target" (args "target")
  (freeze (descend (stringify target))))

(var "some-variable" 1)
(expand-macro "freeze-target" some-variable)
; Expands to: (freeze "some-variable")

(macro "print-source-number" (args "value")
  (println (descend (stringify value))))
(expand-macro "print-source-number" 1_000_000)
; Expands to: (println "1_000_000")
```

Nested macro forwarding preserves the **syntax resulting from the previous
expansion**. Passing `1_000_000` directly through several macros retains its
`u32` kind and spelling; forwarding `(stringify value)` makes the
receiving macro see type `s`, and forwarding `(type i32 value)` makes it
see a real `i32` literal. Argument introspection never evaluates runtime
variables. No substitution occurs inside existing string-literal text.

#### `(show)` for typed AST diagnostics

`(show ARG)` inspects a literal or unreduced expression tree, like
`type-of` and `stringify`. It returns a type-aware string without the
runtime `SYM_VARIABLE` wrapper. Numbers preserve their original spelling;
strings use the runtime value formatter’s quoted and escaped representation.
Expression trees use the same source renderer as `stringify`, enclosed in
`TYPE_EXPR(…)`. Unlike `stringify`, `show` preserves structural `seq`
wrappers, including nested and empty sequences. A literal runtime call
headed by the name `seq` uses the ordinary literal-name reconstruction
notation instead. Capturing an expansion of multiple expressions produces
a new sequence; previously expanded wrappers are not reconstructed.

| Argument                      | Resulting string content    |
| ---                           | ---                         |
| `123_000`                     | `TYPE_U32(123_000)`         |
| `-1_000`                      | `TYPE_I32(-1_000)`          |
| `1.25e+3`                     | `TYPE_F32(1.25e+3)`         |
| `"foo"`                       | `TYPE_STRING("foo")`        |
| `foo` (unbound direct name)   | Parse-time failure          |
| `foo` (supplied name AST)     | `TYPE_NAME(foo)`            |
| `(descend (type name "foo"))` | `TYPE_NAME(foo)`            |
| `(type i32 123)`              | `TYPE_EXPR((type i32 123))` |
| `(descend (type i32 123))`    | `TYPE_I32(123)`             |
| `(+ 1 2)`                     | `TYPE_EXPR((+ 1 2))`        |
| `(descend (+ 1 2))`           | `TYPE_U32(3)`               |
| `(println "x")`               | `TYPE_EXPR((println "x"))`  |
| `(seq 1 2 3)`                 | `TYPE_EXPR((seq 1 2 3))`    |
| `(seq)`                       | `TYPE_EXPR((seq))`          |

Use `descend` to request reduction explicitly. Direct, stored and supplied
expression trees follow the same inspection rules. The result can be used
in a parse-time `error` or emitted via `descend` as a runtime string.

#### `(error)` for immediate parse-time failures

`(error [STRING-EXPR…])` takes **zero or more parse-time string expressions**,
concatenates their resulting string contents **without separators**, and
stops parsing when reached. String literals, substituted string arguments
(including nested forwarding), and string-producing literal transformations
are supported.
With no arguments, `(error)` reports the default message `Parse-time error`.
A non-string result or an unsupported expression is rejected
during parsing. Parse-time `(str)` and `(type)` use their parse-time
implementations; runtime-only calls are never evaluated. `error` is
not a native function and cannot be invoked through `(call)` as a parser
operation.

```lisp
(error "Expected " "a supported configuration" ".")
; Parsing fails with: Expected a supported configuration.
```

```lisp
(when-defined "UNSUPPORTED"
  (error "This build configuration is unsupported"))

(macro "reject" (args "message")
  (error "Unsupported: " message))
(expand-macro "reject" "configuration")
; Parsing fails with: Unsupported: configuration
```

`error` works at top level, inside ordinary argument lists, in includes,
and in macro expansions. Unexpanded macro bodies and unselected
`when-defined` / `when-not-defined` branches do not trigger it. A runtime
`if` is not a parse-time condition: an `error` in either runtime branch
still aborts parsing, before any runtime side effects occur.

Diagnostics preserve the failing source or outer macro expansion call site,
with include and available nested expansion traces. Like runtime `fail`, the
message is a bounded C string: the first embedded NUL terminates the visible
message, and long messages are truncated to fit `ERR_MSG_SIZE` (including
any location prefix in the legacy parser API). Every fragment is validated,
even after truncation or a NUL. Empty string fragments are allowed, and
`(error "")` reports an empty message. No runtime expressions are emitted;
normal parser failure cleanup releases partial expressions and metadata.

`error` accepts string-valued parse-time expressions directly. For example:

```lisp
(error "Expected at least " (type s 100) " elements.")
; Expected at least 100 elements.
```

An `error` in an unselected `macro-if` branch is not reached:

```lisp
(macro "require-u32" (args "value")
  (macro-if (!= (type-of value) u32)
    (error "Expected u32, received " (show value) ".")))

; Expanding require-u32 with -1_000 will fail while parsing:
; Expected u32, received TYPE_I32(-1_000).

```

#### `(error-poly)` for polymorphic parse-time diagnostics

`(error-poly [EXPR…])` concatenates the native parse-time `stringify`
representation of every argument without separators, then fails parsing.
Unlike `error`, it inspects unreduced syntax, preserving original numeric
spellings, names and ASTs. Use an explicit `descend` for reduced values.

```lisp
(error-poly "Expected " 1_000 ", got " (descend (+ 20 22)))
; Parsing fails with: Expected 1_000, got 42

(error-poly "Unreduced: " (+ 1 2))
; Parsing fails with: Unreduced: (+ 1 2)
```

All diagnostic rules of `error` apply, including the default message with
no arguments, truncation at the first embedded NUL or `ERR_MSG_SIZE` limit,
and validation of every argument even after truncation. No runtime function
is registered. `error-poly` uses the native stringification implementation,
independently of the visible `stringify` binding.

#### `(macro-assert)` for parse-time assertions

`(macro-assert COND [STRING-EXPR…])` requires one numeric parse-time
condition and accepts zero or more parse-time string expressions as an
optional diagnostic message. Like runtime `assert`, numeric zero is false
and nonzero is true, for all three numeric types. The condition and each
message fragment are resolved once, in encounter order. All fragments
must be strings even when the condition succeeds; only `and` and `or`
short-circuit their own operands. Arbitrary runtime expressions are never
evaluated.

```lisp
(define "LIMIT" 100)
(macro-assert (> LIMIT 0))
(macro-assert (== (get "LIMIT") 100) "Unexpected limit")
(macro-assert (< LIMIT 10) "Expected less than 10, got " (type s LIMIT))
; (macro-assert) assertion failed: Expected less than 10, got 100
```

A successful assertion emits no runtime expressions or metadata. It does
not itself prevent a subsequent `include-once` declaration. A false
condition stops parsing with `(macro-assert) assertion failed`, followed by
`: ` and the concatenated message if any fragment is nonempty. Like
`error`, the diagnostic is limited by `ERR_MSG_SIZE`, the first embedded
NUL ends the visible message, and all fragments are still validated.
Assertions preserve include and expansion traces and participate in normal
parse-failure cleanup. They are not literal-producing functions and cannot
be used as parse-time value operands or invoked through runtime `call`.
Unexpanded macros and unselected parse-time branches do not trigger them.
An ordinary runtime `if` does not suppress a parse-time assertion.

#### `macro-defer` for deferred macro expansion

`(macro-defer EXPR…)` registers zero or more expressions with the current macro
expansion invocation. Registration emits nothing and does not resolve or
expand its operands. The source must still satisfy the frontend’s syntax
rules. An empty registration is a no-op inside an active expansion.

After the ordinary macro body has expanded, deferred blocks run in reverse
registration order (LIFO), like runtime `defer`. Each block processes its
expressions in their original source order, like `seq`. Any emitted runtime
expressions are appended as siblings to the invocation’s output, even if
the registration appeared inside an ordinary `do` or argument list.

```lisp
(macro "calculate" (args "a" "b")
  (define "temporary" (descend (+ a b)))
  (macro-defer (undefine "temporary"))
  (descend (* temporary 2)))

(expand-macro "calculate" 10 20)
(macro-assert (== (kind-of "temporary") empty-kind))
; Emits the literal 60 and removes the temporary definition.
```

Ordinary `define` remains global: removing a global temporary definition does
not restore an earlier global value. Use `local-define` for automatic
invocation-local cleanup after all user defers. Deferred expressions resolve
parameters and definitions when they run, including changes made after
registration. Each invocation has its own stack; nested invocations finish their
own defers before returning to their caller. A registration encountered through
argument substitution or an included file belongs to the currently expanding
macro. Deferred syntax retains its source locations and binding environment; any
generated includes use the invocation’s expansion context.

Registration outside an active macro or while its own stack is being drained
is a parse-time error. A deferred expression may expand a nested macro with
its own defers. Unselected branches do not register defers. If the body or a
deferred expression fails, parsing stops immediately, remaining defers are
not expanded, and all owned temporary storage is released, with shredding when
enabled. No runtime defer entries or runtime scopes are created by registration.

## Command-line interface

The desktop interpreter parses its command line without third-party argument
parsing libraries. The reusable parser is in `src/parse-cli-args.{c,h}`.

```text
Usage: lispico [OPTIONS] [SOURCE_FILE] [-- SCRIPT_ARGS…]

Options:
  -s, --source-file FILE         Read source from FILE (or “-” for stdin)
      --source-file=FILE         Alternative form for the source path

      --debug-expressions        Render expanded expressions without evaluation
      --debug-expressions-renderer NAME
                                 Select expression renderer
      --debug-expressions-renderer=NAME
                                 Alternative renderer selection

  -p, --print-result             Print the final evaluation result
      --no-print-result          Suppress final-result printing

      --memory-shredding         Enable secure memory erasure
      --no-memory-shredding      Disable secure memory erasure (default)

      --print-storage-usage      Print storage usage to stderr
      --no-print-storage-usage   Suppress storage usage printing (default)

      --symbol-hash-cache        Cache parsed and scoped name hashes (default)
      --no-symbol-hash-cache     Disable optional name hash caches

      --symbol-index-cache       Cache exact symbol lookups (default)
      --no-symbol-index-cache    Disable exact symbol lookup cache

  -DNAME, -D NAME                Define a parse-time flag (repeatable)
  -DNAME=TYPE:VALUE              Define a parse-time value (last wins)
  -D NAME=TYPE:VALUE             Define a parse-time value (last wins)
      --define NAME              Long form of -D (also --define=NAME)
      --define NAME=TYPE:VALUE   Long form of -D (also --define=NAME=TYPE:VALUE)

      --expression-initial-capacity N
                                 Initial expressions (default: 4096)
      --expression-max-capacity N
                                 Maximum expressions (default: 1048576)
      --expression-allocation-initial-capacity N
                                 Initial allocations (default: 512)
      --expression-allocation-max-capacity N
                                 Maximum allocations (default: 131072)
      --fixed-expression-storage
                                 Disable growth; use initial capacities
                                 Capacity options also accept NAME=N

      --no-source-map            Use expression indices instead of line and column
      --source-context-before N  Show N preceding source lines (default: 3)
      --source-context-before=N  Alternative form of --source-context-before
      --source-highlight=MODE    Source renderer: bat (default), none or sh
      --source-highlight MODE    Alternative form of --source-highlight
      --source-highlight-sh=CMD  Shell command for sh mode
      --source-highlight-sh CMD  Alternative form of --source-highlight-sh

      --var NAME TYPE:VAL        Define a mutable variable (repeatable)
      --arr NAME TYPE N VALUE…   Define an array from N arguments
      --arr-new NAME TYPE N      Define a zero-initialized array of length N
      --arr-set NAME IDX VAL     Set an element of a previously defined array
      --freeze NAME              Freeze a previously defined variable or array

  -h, --help                     Display this help and exit

Types: u32, i32, f32, s. Numeric true/false become typed 1/0.
Array values are separate arguments; --freeze prevents later --arr-set.
Short flags may be grouped, for example “-ps FILE”; “-s” must be last.
Only arguments after “--” are forwarded in the script’s “args” array.
The original “argc”/“argv” remain unchanged.
```

`-D` / `--define` flags select parse-time conditional branches without
creating runtime variables. Repeated definitions override previous values.
Use `-DDEBUG` for a flag or `-DDEBUG=u32:1` for a typed value. For details,
see [parse-time conditions](#parse-time-extensions).

Without a source file, Lispico reads `/dev/stdin`. Exactly one source file may
be specified, either positionally or through `--source-file` / `-s`; specifying
more than one is an error. Options may appear before or after a positional
source file, until `--` is encountered.

Use `--source-file` or `-s` for a file whose name begins with a dash, to avoid
interpreting it as a command-line option:

```sh
lispico --source-file=-my-script.lisp
lispico -s -my-script.lisp
```

The special path `-` also means standard input (`/dev/stdin`):

```sh
lispico -s -
```

The `-p` and `-h` flags may be grouped with other short options. `-s` requires
a separate following file-path argument and **must be the final letter** in
any short-option group. For example, `-ps script.lisp` is valid, while
`-psh script.lisp` and `-sp script.lisp` are invalid. The joined forms `-sFILE`
and `-psFILE` are not supported; use `-s FILE` or `-ps FILE` instead.

`-h` / `--help` displays usage information and exits with code `0` without
reading or evaluating a source file. Invalid arguments display an error and
the same usage information on stderr, then exit with code `1`.

Evaluation failures report the one-based source line and byte column of the
innermost failing expression by default. Source locations are kept in an
optional table separate from the expression storage. Each location also holds
an ID identifying its source file. The host may register source file paths and
buffers in a separate `SourceRegistry` (`src/source-registry.{c,h}`). The
main source remains host-owned under source ID `0`; included source paths and
buffers are registry-owned when mapping is enabled and freed when the registry
is cleaned. The desktop parser assigns a distinct source ID to each included
file occurrence. Internally, top-level and list-child sequences are built by
appending expression ranges. Ordinary expressions contribute one node;
parse-time `(include)` expands to zero or more sibling nodes without a wrapper.

Use `--no-source-map` to disable the location table and report
`Expression Index N:` instead of `Line N Column N:`. The source registry is
also unnecessary when source mapping is disabled. Failures before an expression
is evaluated have no location prefix. Source mapping does not change evaluation
behavior or parser errors.

When source mapping is enabled, Lispico also prints the failing source line
and up to three lines immediately preceding it, followed by an `↑` marker
under the failing expression. For example:

```text
[FAIL] Evaluation failed: Line 3 Column 8: Undefined variable
1 | (var "x" 123)
2 | (do
3 |   (+ x missing))
  |        ↑
```

Use `--source-context-before=N` to change the number of preceding lines.
For example, `--source-context-before=0` shows only the failing line,
while `--source-context-before=5` shows up to five lines before it.
`--source-context-before N` is also accepted. When `--no-source-map` is
specified, no source excerpt is printed. Positions are byte-based; tabs
are expanded to four spaces and ASCII control characters are escaped in
excerpts. The reusable renderer is in `src/source-location.{c,h}`.

### Source highlighting

By default, Lispico tries to use `bat` to syntax-highlight the excerpt. If `bat`
is unavailable, fails, or returns empty output, Lispico silently falls back to
its own plain source renderer. `bat` only provides ANSI syntax colors: Lispico
still prints the line numbers, context, and `↑` marker. Before invoking `bat`,
Lispico expands every source tab to exactly four spaces, matching the built-in
arrow alignment. It sends the entire source through standard input so
highlighting can retain the context of multiline strings or comments, while
requesting only the relevant lines. The `bat` preset suppresses the
highlighter’s stderr. The file type is passed to `bat` as its `--language`
argument. The Lispico CLI uses `lisp`; other frontends can supply their own
file type through `print_source_highlight()`.

```sh
lispico --source-highlight=bat program.lisp
lispico --source-highlight=none program.lisp
```

The selected renderer can also come from `LISPICO_SOURCE_HIGHLIGHT`. The
CLI option always takes priority over the environment variable, and the
built-in default is `bat`. Supported values are `bat`, `none`, and `sh`.
The separate-argument form `--source-highlight MODE` is also supported.
For reproducible plain-text diagnostics in tests, use
`--source-highlight=none`.

#### Custom shell renderer

Use `--source-highlight=sh` to let an external shell expression render the
**entire excerpt**, including any line numbers, colors, and column marker.
Provide the expression with `--source-highlight-sh=COMMAND`,
`--source-highlight-sh COMMAND`, or `LISPICO_SOURCE_HIGHLIGHT_SH`. The CLI
command takes priority over the environment command. Selecting `sh` without
a nonempty command is a configuration error.

The command is executed using C’s `system()` shell-command interface in a
separate child process. It receives the **unchanged original source** on
standard input, and its standard output is directed into Lispico’s diagnostic
stderr stream. Its stderr is inherited and is **not** suppressed. The child
receives additional context variables without changing Lispico’s own process
environment:

| Variable                             | Description                                                         |
| ---                                  | ---                                                                 |
| `LISPICO_SOURCE_CONTEXT_BEFORE`      | Requested number of preceding lines                                 |
| `LISPICO_SOURCE_CONTEXT_LINE`        | One-based failing source line; last line of the requested excerpt   |
| `LISPICO_SOURCE_CONTEXT_COLUMN`      | One-based byte column of the failing expression                     |
| `LISPICO_SOURCE_CONTEXT_BYTE_OFFSET` | Zero-based source byte offset                                       |
| `LISPICO_SOURCE_CONTEXT_FIRST_LINE`  | First line of the requested excerpt, clamped to line 1              |
| `LISPICO_SOURCE_CONTEXT_FILE_TYPE`   | Source file type supplied by the frontend (e.g. `lisp`, `confetti`) |

`LISPICO_SOURCE_CONTEXT_FIRST_LINE` saves custom commands from calculating
the context range themselves. For example, with three preceding lines and an
error on line 2, the requested range is lines **1–2**, not a nonexistent
line −1 through 2. The command can use
`--line-range="$LISPICO_SOURCE_CONTEXT_FIRST_LINE:$LISPICO_SOURCE_CONTEXT_LINE"`
directly, or ignore the requested range and render any content it chooses.

For example, this shell renderer uses `bat`’s native whole-line highlighting
and adds a separate `↑` using the supplied error column:

```sh
export LISPICO_SOURCE_HIGHLIGHT=sh
export LISPICO_SOURCE_HIGHLIGHT_SH='
  bat \
    --language="$LISPICO_SOURCE_CONTEXT_FILE_TYPE" \
    --color=always \
    --paging=never \
    --style=plain \
    --wrap=never \
    --highlight-line="$LISPICO_SOURCE_CONTEXT_LINE" \
    --line-range="$LISPICO_SOURCE_CONTEXT_FIRST_LINE:$LISPICO_SOURCE_CONTEXT_LINE" \
    -
  printf "%*s↑\n" "$((LISPICO_SOURCE_CONTEXT_COLUMN - 1))" ""
'

lispico program.lisp
```

`bat` supports highlighting an entire line but does not provide a native
column marker. The example’s `printf` uses byte columns, so its arrow is
intended for ASCII source without tabs. Custom renderers that expand tabs
or display wide Unicode characters should adjust their marker themselves.
Unlike the `bat` preset, `sh` receives the original tabs unchanged.

The shell expression is executable code; only use commands you trust. If it
fails, Lispico keeps any output and inherited stderr messages, adds a warning
with the command’s exit status, and **does not fall back** to plain rendering.
The highlighter’s status does not change Lispico’s evaluation exit code.
`--no-source-map` takes precedence over all highlighting settings: no
highlighter is run and the expression-index diagnostic remains unchanged.
The process launcher is in `src/source-highlight.{c,h}`.

### Debugging expanded expressions

`--debug-expressions` performs the entire parse, including includes and
metaprogramming, then renders the resulting program to stdout without
initializing runtime symbols or evaluating expressions. Parsing and output
failures are reported to stderr. Evaluation-specific host instruction
validation and result printing are skipped in this mode. The storage usage
instruction is still recognized and validated. The normal parse-time `-D`
options apply.

```sh
lispico -DDEBUG --debug-expressions program.lisp > expanded.lisp
lispico --debug-expressions --debug-expressions-renderer lispico program.lisp
lispico --debug-expressions --debug-expressions-renderer=lispico program.lisp
lispico --debug-expressions \
  --debug-expressions-renderer=lispico-confetti program.lisp > expanded.confetti
```

Both executables support the `lispico` and `lispico-confetti` renderers.
The default renderer is `lispico` in Lispico and `lispico-confetti` in
Lispico Confetti. A renderer selection requires `--debug-expressions`.
Unknown renderer names are rejected.

All collected instructions are printed at the top, in encounter order,
including duplicates and `include-once`. No parse-time definitions, macros,
loops, assertions or other already-applied operations remain except those
needed to recreate literal values. The renderer does not optimize the tree.

For example, the following program:

```lisp
(instruction "symbols-capacity" (* 1024 4))
(macro-repeat 2 (println "Hello"))
(+ 20 22)
```

renders as:

```lisp
(instruction "symbols-capacity" 4096)

(println "Hello")
(println "Hello")
(+ 20 22)
```

Reparsing the output is intended to reconstruct the same tree and typed
metadata. Ordinary scalars are rendered directly. Exceptional literals are
annotated with comments and reconstructed using existing parse-time forms:
nonnegative `i32` values use `(descend (type 2 …))`, otherwise unspellable
names use `(descend (type 100 …))`, and long strings use
`(descend (str …))`. Numeric type IDs avoid dependence on CLI overrides.
Byte escapes preserve all string contents,
including embedded NUL and non-ASCII bytes. Normal finite `f32` values use
round-trip precision and explicit float syntax;
infinities, subnormals and NaNs use `(descend (bit-cast 3 0x…))`, preserving
all 32 stored bits (including NaN sign and payload) on supported binary32
platforms.

The renderer does not impose an output-size limit. The resulting program may
exceed the original frontend’s source size or nesting limits when reparsed.
Source locations and include provenance are not recreated; moving all
`include-once` instructions to the top applies them to the new flattened
file. Runtime CLI variables and arguments, environment and external state
must still be supplied as appropriate when running the reconstructed program.

The public read-only C API is declared in `src/expression-render.h`:

```c
bool render_expressions(
  const Interpreter *interpreter,
  const ProgramMetadata *metadata,
  ExpressionRenderer renderer,
  FILE *stream,
  char (*error)[ERR_MSG_SIZE]
);
```

The caller owns the stream and metadata. No runtime symbol table is needed;
`NULL` metadata is accepted. A failed write can leave partial output. The
renderer rejects unsupported host-constructed kinds (e.g. `EXPR_ARRAY`) and
invalid tree links rather than silently changing the program.

Future extensions (not implemented):

- Compact renderers and source-location annotations.
- Instruction filtering, including `--debug-expressions-omit-instruction`;
  omit all instructions, remove duplicates, or retain the last occurrence.

### Final evaluation result

The interpreter **does not print the final result by default**. Printing from
explicit functions such as `(println)` still works. Use `-p` or
`--print-result`, or place `(instruction "print-result")` in the source, to
display the result of normal evaluation or `(exit)`, using the usual
`SYM_VARIABLE(…)`, `SYM_ARRAY(…)`, or `SYM_EMPTY` representation. Use
`--no-print-result` to suppress the final result even when the source includes
the instruction. Explicit CLI options override the source instruction; when
both CLI options are supplied, the last wins. These settings do not change the
program’s exit status or evaluation error output.

### Storage usage reporting

Use `--print-storage-usage` or the zero-argument host instruction
`(instruction "print-storage-usage")` to print a snapshot of the interpreter’s
retained storage to stderr. Reporting is disabled by default. An explicit
`--no-print-storage-usage` suppresses the report even when the program requests
it; the last explicit CLI option wins.

```lisp
(instruction "print-storage-usage")
(var "message" (str "hello" " world"))
(println message)
```

```sh
lispico --print-storage-usage program.lisp
lispico --debug-expressions --print-storage-usage program.lisp > expanded.lisp
```

The report is printed after evaluation (including explicit exits and
reported evaluation failures), before cleanup. With `--debug-expressions`, it
is printed after rendering and includes only parser storage; the rendered
program stays on stdout. Neither reporting nor suppressing it changes the
program’s exit status. Parse failures or rejected host instructions do not
produce a storage report.

The report lists occupied entries, current allocated capacities (not the
configured growth maxima), and used and allocated bytes for the expression,
expression allocation, source-location, source-file and macro provenance
tables. It also accounts for the main source buffer, retained included source
buffers and their paths, individual macro trace records, and program
instruction metadata. Included buffers are counted by their full allocation
size, not just the length of their text. Optional unallocated tables report
zero capacity.

After evaluation, it also reports symbols (including built-ins and retained
local symbol slots), runtime allocation tracking, deferred expressions and
the evaluator’s jump, scoped hash and symbol index caches, when compiled in.
The optional allocation-indexed hash table is accounted for in parser
storage. Expression and runtime payload
sizes are taken from the respective allocation descriptors. This includes
string terminators, array element storage, string-array descriptors and
separately allocated string elements. Shared references, slices and
repeated references to deduplicated literals are not counted again. Runtime
allocations not yet reclaimed by `(gc)` remain included.

Parser and runtime subtotals and a grand total use bytes below 1024, KiB from
1024 bytes, and MiB from 1048576 bytes. KiB and MiB values include the exact
byte count in parentheses. Only the reserved table sizes and backing
allocations contribute to the total; occupied table sizes are informational.

This is a storage snapshot, not the process’s resident memory or a peak-memory
measurement. It excludes allocator overhead, temporary parser/evaluator
allocations already released, stack frames, unrelated host resources and
borrowed CLI data (including host-owned CLI array descriptors). The main
source buffer is counted once even when source mapping is disabled.
Rendering-only reports omit evaluator storage, including the host’s reserved
runtime table buffers, since evaluation does not take place.

Hosts can use the shared read-only `print_interpreter_storage_usage()` helper
in `src/storage-usage.h` with their own stream and main source buffer sizes.
For accurate source accounting, register owned source buffers with
`register_owned_source_file_sized()`, which also records the full size for
wiping on release. The existing unsized registration function records only
the known logical source length.

### Initial variables

Use `--var NAME TYPE:VALUE` to define variables before evaluation. Numbers
are mutable; CLI-provided strings and arrays are borrowed immutable references
rather than runtime copies. Variable bindings remain replaceable using
`(override)`. Use `--freeze NAME` to prevent rebinding a symbol before
the script runs, using the same rules as `(freeze "NAME")`.

```sh
lispico \
  --var count u32:1_000 \
  --var signed i32:-123 \
  --var fraction f32:1.25 \
  --var converted i32:123 \
  --var decimal f32:123 \
  --var enabled u32:true \
  --var negative-flag i32:false \
  --var ratio f32:true \
  --var message 's:Hello, world!' \
  --var limit u32:100 \
  --freeze limit \
  -s program.lisp
```

Supported type prefixes are `u32:`, `i32:`, `f32:`, and `s:` (string). Numeric
values follow Lispico’s native numeric grammar, including underscores and
exponents, and are checked against the requested type’s range. Explicit
conversion is permitted: `i32:123` and `f32:123` are valid, but `u32:-123` and
`u32:123.456` are not. The lowercase pseudo-booleans `true` and `false` work
for all three numeric types, becoming typed `1` and `0` respectively.

For strings, only the **first** colon separates the type from the value.
Therefore `s:https://example.com:8080/` is valid. An empty string is `s:`.
Shell quoting controls spaces; no extra quoting or escape syntax is applied to
the string contents by the CLI parser.

Duplicate CLI definitions (including an array and a scalar with the same name)
are an error. Command-line variables and arrays take precedence over built-in
symbols, including native functions, `argc`, `argv`, and `args`: they are
deliberately registered last, and the user is free to override them. The
language literal `empty` is not a symbol and cannot be defined as a variable.

### Initial arrays

Use `--arr NAME TYPE COUNT VALUE…` to define a fixed-length array populated
from exactly `COUNT` separate command-line arguments:

```sh
lispico \
  --arr numbers u32 6 1 2 3 4 5 6 \
  --arr names s 3 'Alice' 'Bob' 'Charlie' \
  program.lisp
```

The supported element types are `u32`, `i32`, `f32` and `s`. Numeric elements
use the same conversions and pseudo-booleans as `--var`. String elements are
passed literally, without an `s:` prefix or any special escaping imposed by
Lispico. An array can be empty: `--arr numbers u32 0`.

The element count is important: while consuming those elements, the parser
does not interpret `--`, `--help`, or any other option-looking string as an
option. For example, the following defines four string elements:

```sh
lispico --arr values s 4 '[' ']' '--help' '' program.lisp
```

Alternatively, use `--arr-new NAME TYPE LENGTH` for a zero-initialized array
and `--arr-set NAME INDEX VALUE` to populate selected zero-based indices:

```sh
lispico \
  --arr-new numbers u32 4 \
  --arr-set numbers 0 123 \
  --arr-set numbers 1 321 \
  --arr-set numbers 3 567 \
  program.lisp
```

The resulting array contains `[123, 321, 0, 567]`. Missing numeric elements
are zero; missing string elements are empty strings. `--arr-set` requires an
array already declared earlier on the command line, rejects invalid indices,
and uses that array’s declared type to parse its value. It also works on arrays
created with `--arr`.

These options work naturally with Bash arrays, without any array-specific
string serialization or escaping:

```bash
numbers=(10 20 30 40)

lispico \
  --arr numbers u32 "${#numbers[@]}" "${numbers[@]}" \
  program.lisp

values=(
  'hello, world'
  'some [text]'
  '--help'
  ''
)

lispico \
  --arr values s "${#values[@]}" "${values[@]}" \
  program.lisp
```

### Freezing command-line definitions

`--freeze NAME` freezes the **symbol binding** of a previously declared CLI
scalar or array. This is distinct from the immutable-reference flag on
borrowed CLI string and array values.
Option order matters: freezing a name before its `--var`, `--arr` or `--arr-new`
definition fails. Once frozen, the array cannot be modified by later
`--arr-set` options, and the script cannot change it either.

```sh
lispico \
  --var limit u32:100 \
  --freeze limit \
  --arr-new numbers u32 4 \
  --arr-set numbers 0 123 \
  --freeze numbers \
  program.lisp
```

Only definitions made on the command line can be targeted by `--freeze`; it
does not look up built-in symbols. CLI strings and arrays are borrowed without
copying their underlying data; this is independent of `--freeze` and prevents
in-place mutation through the borrowed values during evaluation.

### Original arguments and script arguments

The process arguments remain available unchanged as `argc` (a `u32`) and
`argv` (an array of strings), including the executable name, interpreter
options, source file and `--` separator. A separate `args` array contains
**only** the arguments after the first standalone `--`. The separator itself
is excluded. When no separator is present, `args` is an empty string array.

For example:

```sh
lispico -ps program.lisp --var answer u32:42 -- --debug 'two words'
```

The script initially sees:

```text
argc = 9
argv = [
  "lispico", "-ps", "program.lisp", "--var", "answer", "u32:42",
  "--", "--debug", "two words"
]
args = ["--debug", "two words"]
```

Everything following `--` is passed through unchanged and never interpreted
as an executable option. Source-file selection must therefore happen before
`--`. These arrays use separate descriptor storage but borrow their string
contents from the process arguments. Both arrays and their string elements are
**immutable references** during Lispico evaluation; use `(override)` with a new
array to replace a binding rather than modifying the borrowed storage.

## Usage examples

Enter a nix-shell (for supplying dependencies):

```sh
nix-shell
```

Build the interpreter:

```sh
./build.sh
```

Try something:

```console
$ ./lispico -p <<< '(println "hello")'
hello
SYM_EMPTY

$ ./lispico -p <<< '(println "hello")(+ 10 5)(+ (last-val) 3)'
hello
SYM_VARIABLE(TYPE_U32(18))

$ ./lispico -p examples/hello-world.lisp
Hello, World!
SYM_EMPTY

$ ./lispico -p <<'LISP'
(var "foo" 123)
(set "foo" (+ foo 3))
(type f32 foo)
LISP
SYM_VARIABLE(TYPE_F32(126.000000))
```

Or try all examples (note that test environment variables required for some
examples):

```sh
(set -eu; . tests/examples.env; find examples/ -maxdepth 1 -type f -name '*.lisp' | while read -r f; do (set -x; ./lispico -p "$f") done)
```

You can also just build `lispico` derivation (or add it to your NixOS config):

```console
$ nix-build -A lispico

$ result/bin/lispico -p <<< '(println "hello")'
hello
SYM_EMPTY
```

## Immutable references and shared backing storage

An **immutable reference** is a **read-only view** of existing string or array
storage. The view may not be modified through its own variable, but the
original mutable owner may modify the same storage. This is *not* an immutable
snapshot, copy-on-write, or a frozen symbol.

- `(immutable-ref STRING/ARRAY)` returns an immutable view **without allocating**.
  Numbers, `TYPE_VOID`, labels, and unsupported kinds are rejected.
- `(is-immutable-ref VALUE)` checks **only the value itself**, not string
  elements inside an array. Non-string/non-array values return `false`.
- `(has-immutable-refs VALUE)` checks the value and any string elements inside
  an array. Non-string/non-array values return `false`.
- `(copy STRING/ARRAY)` creates a **new, independent mutable value**, even when
  the source is an immutable reference. All string elements are copied deeply
  into writable, NUL-terminated storage. Numbers, `TYPE_VOID`, and other kinds
  are rejected rather than silently returned unchanged.

Arrays can be mutable while individual string elements contain immutable
references. The containing array can still replace those elements using
`(arr-set)`. No implicit conversion makes the containing array immutable.

```lisp
(var "text" "hello")
(var "view" (immutable-ref text))
(assert (is-immutable-ref view))
(assert (== (is-immutable-ref text) false))

(str-set "text" 0 (str-char "H"))
(assert (== view "Hello")) ; Live view of the same backing bytes.

; (str-set "view" 0 65) ; Evaluation failure: immutable reference.
; (set "view" "other") ; Evaluation failure: in-place string write.
(override "view" "other") ; Rebinding the variable is allowed.

(var "words" (arr (immutable-ref "first") "second"))
(assert (== (is-immutable-ref words) false))
(assert (has-immutable-refs words))
(arr-set "words" 0 "replacement")
(assert (== (has-immutable-refs words) false))
```

### Explicit mutable copies

`(copy)` takes exactly one string or array. It never returns an immutable
reference. Unlike ordinary variable assignment, which preserves immutable
references without copying, `(copy)` always constructs independent mutable
storage (apart from the ordinary NULL-backed representation of an empty value).
For string arrays, every string element receives its own mutable copy,
regardless of whether that element was an immutable reference. The returned
array and all its string elements therefore report `false` for
`(is-immutable-ref)` and `(has-immutable-refs)`.

```lisp
(var "text" "hello")
(var "view" (immutable-ref text))
(var "independent" (copy view))

(str-set "text" 0 (str-char "H"))
(assert (== view "Hello")) ; The read-only view sees the source’s write.
(assert (== independent "hello")) ; The copy does not share the data.
(str-set "independent" 0 (str-char "w"))
(assert (== independent "wello"))

(var "words" (arr (immutable-ref "first") "second"))
(var "writable-words" (copy (immutable-ref words)))
(assert (== (is-immutable-ref writable-words) false))
(assert (== (has-immutable-refs writable-words) false))
(arr-set "writable-words" 0 "replacement")
(assert (== (arr-get words 0) "first"))
```

Copies are length-based: a string may contain embedded `\0` bytes, and a
non-NUL-terminated read-only view is copied with a new trailing `\0` byte.
`(copy)` uses runtime-managed allocations and does not trigger `(gc)`.
Assigning the resulting mutable value to another variable still follows the
existing **copy-by-default** rules, so that assignment can create another copy.

Mutable string and array values continue to receive independent copies when
bound to variables or user-function parameters. **Immutable references share
storage**, preserving their flags, backing pointers, and nested string-element
flags through assignments, argument binding, and array-element access.
Constructors such as `(str)` and `(str-from-chars)` create mutable string
data; the explicit `(copy)` operation makes an independent mutable value
on demand.
String-array constructors allocate their descriptor array but preserve any
immutable string-element references without allocating their byte buffers.

The immutable-reference flag belongs to the **reference**, not to the source
allocation. `(freeze "NAME")` instead prevents rebinding the named symbol.
A mutable symbol can hold an immutable reference and later be rebound with
`(override)` or `(local)`. `(str-resize)` replaces the named string’s storage
with a newly allocated writable string, so existing views continue referring
to the old allocation. In-place writes through `(str-set)` and string `(set)`,
and element writes through `(arr-set)`, reject immutable views.

`String` and `Array` carry `base` and `immutable_ref` fields; `String` also
carries `nul_terminated`. `data` identifies the first visible byte or element,
whereas `base` identifies the beginning of the original backing allocation.
For ordinary allocated strings and arrays, `data` and `base` coincide.
`(str-slice)`, `(str-take)`, and `(str-drop)` now produce immutable views,
which may point into the interior of the original allocation (`data != base`).
Their visible end is not necessarily NUL-terminated; `nul_terminated` records
whether a trailing NUL is known to be present at `data[length]`.

The existing manual collector uses each live value’s **`base`** pointer to
mark runtime allocations. It also traces individual string elements in arrays,
GC root frames, evaluation results, and suspended recursive local bindings.
The collector never frees parser-owned expression strings, host-owned CLI
buffers, or symbol-name storage. `(gc)` remains explicit and there is no
reference counting or copy-on-write.

**Lifetime:** An immutable view keeps *runtime-managed backing allocations*
reachable through `(gc)` as long as the view remains reachable. It does not
extend the lifetime of buffers supplied by a C host. Host-provided immutable
references require their backing memory to remain alive for the duration of
use. Changing a source variable by allocating replacement storage does not
retarget an existing view; modifying the original backing bytes through a
writable alias remains visible.

**CLI arguments:** CLI-defined strings and arrays now borrow their original
argument storage as immutable references. String-array elements borrow their
individual argument strings too. The built-in `argv` and `args` arrays, and
their string elements, are also immutable references. Numeric CLI variables
remain ordinary mutable numbers. CLI `--arr-set` initialization still works
*before* evaluation, but attempting to mutate these array or string views from
a Lispico script fails. Their symbol bindings can still be replaced using
`(override)` unless explicitly frozen using `--freeze`.

### Immutable-reference standard-library and allocation audit

`tests/c/immutable-reference-audit.c` checks the final reference-propagation
rules and allocation counts without relying on timing-sensitive performance
thresholds. The measured values below are **runtime allocation-table entry
increases for one operation** (with input storage already available; copied
strings are nonempty and have non-NULL data pointers):

| Operation                                         | Runtime allocations | Storage behavior                                   |
| ---                                               | ---:                | ---                                                |
| `(immutable-ref STRING)`                          | 0                   | Borrow existing byte storage                       |
| `(fn … (immutable-args …) …)` binding a string    | 0                   | Borrow the caller’s string as a read-only view     |
| `(get-arg N)` in an immutable declaration         | 0                   | Borrow a string/array as a read-only view          |
| `(str-slice STRING FROM LENGTH)`                  | 0                   | Interior read-only view                            |
| `(var-ref "NAME")`                                | 0                   | Borrow a symbol-table name                         |
| `(variables)` with two defined symbols            | 1                   | Mutable descriptor array; borrowed names           |
| `(copy STRING)`                                   | 1                   | Independent, writable byte buffer                  |
| `(arr-concat A B)` with immutable string elements | 1                   | New descriptor array; borrowed string bytes        |
| `(copy ARRAY)` with two string elements           | 3                   | New array storage and two independent byte buffers |

Runtime allocation counts are distinct from system allocation calls, number
of bytes copied, and elapsed time. Copying a nonempty string duplicates
`String.length` bytes plus a terminator; immutable views duplicate no string
bytes. These checks do **not** establish an end-to-end speedup or a historical
before/after timing comparison. The standard example-measurement suite still
provides per-program timing and memory observations.

A separate regression in the same C test verifies that string-array `(set)`
remains atomic on allocation-capacity failures and handles source/destination
descriptor aliasing. It also verifies that mutable items are copied, immutable
items remain shared, and empty elements retain their zero-initialized state.

## Memory management and cleanup

Lispico uses **evaluation-lifetime memory allocation**. Dynamically allocated
strings and arrays are tracked by the evaluator and remain allocated until
evaluation cleanup, unless explicitly reclaimed with `(gc)`.

There is no automatic garbage collection. Runtime values may be reclaimed
manually, keeping memory management predictable on embedded platforms.

### Host-configurable memory management

Initialization and shredding have different purposes. Initialization produces
zero-filled storage required for correct execution (including new strings,
arrays and storage tables). It cannot be disabled. Shredding erases discarded
program data, including temporary buffers and allocations before release.
Resetting a reusable buffer uses shredding when enabled, otherwise ordinary
initialization; the buffer is cleared in either case.

#### Shredding policy

The embedded API defaults to optimization-resistant shredding. The desktop
executable defaults to no shredding for performance. Enable or disable it
explicitly with `--memory-shredding` or `--no-memory-shredding`. Repeated CLI
options use the last value. An explicit CLI selection locks the policy before
parsing and takes precedence over source instructions.

```lisp
(instruction "memory-shredding")
; Subsequent parse-time and runtime cleanup uses shredding.
(instruction "no-memory-shredding")
; Subsequent cleanup skips optional shredding.
```

Both instructions accept no arguments and take effect as soon as the parser
encounters them, including in expanded macros and included sources. They emit
no runtime expressions. The last effective instruction determines the policy
for evaluation and cleanup. An instruction cannot retroactively erase data
released before it was encountered. Use `--memory-shredding` to enable the
policy before parsing potentially sensitive source or parse-time data.

Shredding is a best-effort erasure policy, not a guarantee against all memory
remanence, process dumps, library buffering or copies outside Lispico’s
control. Disabling it may leave residual program data in released storage.
It does not expose uninitialized data through ordinary language operations.

#### Allocator interface

`src/memory-operations.h` provides `MemoryOperations`, a tagged union with
`MEMORY_SIMPLE` and `MEMORY_CONTEXTUAL` kinds. Simple callbacks use the
standard C allocation signatures. Contextual callbacks additionally receive
an opaque `void *context` as their first argument. Both kinds provide:

- `allocate(size)` — Required; equivalent to `malloc()`.
- `allocate_initialized(count, size)` — Optional; equivalent to `calloc()`.
  Without it, Lispico checks multiplication overflow, allocates and initializes.
- `reallocate(data, size)` — Optional; equivalent to `realloc()`. Used only
  when effective shredding is disabled and independent relocation is safe.
  Otherwise Lispico allocates, copies, optionally shreds and deallocates.
  Failure must leave the original allocation unchanged.
- `deallocate(data)` — Required; equivalent to `free()`.
- `initialize(data, size)` — Required; zero-fill the specified byte range.
- `shred(data, size)` — Optional; zero-fill using optimization-resistant
  erasure. `NULL` means that shredding is unavailable.

Allocation callbacks must supply suitably aligned storage and return `NULL`
on failure. Reallocation is requested only for nonzero sizes. The clearing
callbacks must accept any valid writable byte range, including stack and
borrowed buffers, not just allocations created by the allocator. Callback
configuration and allocator contexts must remain valid for the lifetime of
all associated allocations. Do not change the allocator while any owned
storage is live.

`default_memory_operations()` returns the simple interface with standard C
allocation functions, ordinary `memset()` initialization and Lispico’s secure
shred implementation. The existing configuration functions retain their
secure defaults. To select a policy or supply custom callbacks, use
`configure_interpreter_storage_with_memory()`:

```c
MemoryState memory = {
  .custom = true,
  .operations = default_memory_operations(),
  .shredding_disabled = true,
  .shredding_locked = false,
};

// Storage and growth policy are configured as before.
if (!configure_interpreter_storage_with_memory(
  &interpreter,
  &storage,
  &growth,
  &memory
)) {
  // Handle failure.
}
```

A zero-initialized `MemoryState` uses the secure default interface. Set
`.custom = true` when providing callback operations; otherwise the default
operations are used. A locked policy ignores source requests. An unlocked
request to enable unavailable shredding fails during parsing; a configuration
that explicitly locks unavailable shredding on is rejected. A host may use
`request_memory_shredding()` and `memory_shredding_enabled()` to request or
inspect the policy. Policy changes apply to future cleanup, not past frees.

Each interpreter owns a copy of the interface. Contextual allocators can
maintain independent pools or share a thread-safe pool between interpreters.
The host must keep a shared context alive until all its allocations have been
released. The tagged interface leaves room for future thread-aware callback
kinds without requiring thread-local state in the existing implementations.

#### Allocation ownership and independent results

Runtime allocation adoption transfers ownership only on success. A buffer
passed to `adopt_runtime_data()` must have been allocated by an allocator
compatible with the interpreter’s `deallocate` callback. Use
`memory_allocate(&interpreter.memory, size)` for such buffers.

`ProgramMetadata` retains the allocator configuration used to create its
contents. `SourceRegistry` owns its independent allocation configuration;
set its `.memory` before registering sources if it should use a custom
allocator, for example:

```c
SourceRegistry registry = {
  .dynamic = true,
  .memory = memory,
};
```

The parser updates the registry’s shredding policy but does not replace its
allocator. These independent objects can be freed after interpreter
destruction, provided their allocator context remains valid. Owned source
buffers and paths registered by the host must match the registry’s allocator.
The original standalone C helper APIs use default memory operations; their
`_with_memory` variants accept an explicit memory state where applicable.

Host-level CLI preparation and source highlighting, process-wide standard
stream buffers, and C library internal allocations remain outside a custom
interpreter’s allocator. These resources can have lifetimes independent of
an interpreter. The desktop host retains ownership of its own storage.

### Manual garbage collection

`(reset "NAME")` is a way to drop an existing variable’s reference to a
string or array allocation by replacing its value with `TYPE_VOID`. It does
not perform garbage collection: a later explicit `(gc)` may reclaim that
allocation only when it has no other references. Resetting a symbol does not
invalidate values still held by other variables or active expressions.

- `(gc)` — Manually reclaim unreachable runtime allocations and return a `u32`
  count of freed `EvalRuntimeAllocation` entries. Accepts no arguments.

The collector uses a simple **mark-and-sweep** algorithm:

1. Mark all runtime allocations reachable from live values.
2. Traverse the runtime allocation table, shred unmarked allocations when
   enabled, and free them.
3. Replace each freed entry with the last entry in the table, keeping the table
   packed without shifting the remaining entries.
4. Clear the marks on surviving allocations during sweeping, preparing them
   for the next `(gc)` call.

The following values are considered GC roots:

- **Symbols:** All currently defined scalar and array variables in the
  interpreter’s symbol table.
- **Evaluation result:** The most recent value stored in
  `Interpreter::eval_outcome.result`.
- **Temporary evaluator values:** Values registered through active
  `EvalGCRootFrame` instances, including native-function arguments, sequence
  results, and values preserved during deferred evaluation.
- **Suspended local bindings:** Saved symbols in recursive `(do)` scope
  activations, including function scopes hidden from normal name lookup.

For scalar strings, the collector marks the runtime allocation identified by
the `String.base` pointer. A string view can start inside that allocation;
its visible `data` pointer does not have to match the allocation start.

For arrays, the collector marks `Array.base`, which identifies the backing
storage for its elements. String arrays additionally mark each visible
`String.base` pointer, even when an element is an interior view of another
allocation. Zero-initialized string elements with NULL backing pointers do
not reference any runtime allocations. The collector does not trace string
elements outside an array view’s visible range.

The return value counts **freed runtime allocations**, not Lispico variables
or array elements. For example, a string array containing two independently
allocated strings may occupy three runtime allocations: one for the array
storage and two for the string buffers.

A GC call does not modify existing symbols, resize variables, or free parser
allocations. Only unreachable runtime allocations are reclaimed.

Example:

```lisp
(var "message" "Hello")
(override "message" "Hi")

(assert (== (gc) 1)) ; The previous string buffer is no longer referenced
(assert (== message "Hi"))
(assert (== (gc) 0)) ; The remaining allocations are still reachable
```

Since the evaluator retains its most recent evaluation result, an otherwise
unused temporary value may survive one collection and become collectible on
a subsequent call.

Calling `(gc)` is optional. Programs that never invoke it retain their runtime
allocations until evaluation cleanup.

The collector does not automatically discover arbitrary pointers held by host
applications or custom native functions. Such pointers do not count as GC roots
unless their values are also reachable through Lispico symbols or explicitly
registered evaluator root frames.

Host applications and custom native functions must therefore avoid retaining
unprotected runtime pointers across `(gc)` calls.

### Evaluation cleanup

Memory is managed in three categories:

- **Evaluation memory:** Runtime allocations, such as dynamically created
  strings and arrays. These are tracked by the evaluator and can be reclaimed
  with `(gc)` when unreachable. All remaining runtime allocations are shredded
  when enabled and freed by `clean_evaluation()`.

  Native modules can register a previously allocated buffer with
  `adopt_runtime_data(interpreter, data, allocated_size)`; ownership passes
  to the evaluator only when it returns `true`. Adopted allocations participate
  in garbage collection just like allocations created by
  `allocate_runtime_data()`.

- **Symbols:** Global variables, labels, and native function registrations.
  The symbol table is reset by `clean_symbols()`, regardless of shredding.

- **Expressions:** Parsed expressions and their associated allocations,
  including string literals. These are shredded when enabled and freed by
  `clean_expressions()`. Expression allocations are not managed by `(gc)`.

#### Reusing an interpreter

`evaluate(interpreter, settings_cb, state)` starts a new evaluation of the
existing parsed expressions. It clears the symbol table and previous runtime
allocations, registers the platform-independent stdlib, and invokes the
optional settings callback before executing the first expression. The callback
can register host-defined symbols and native functions, or report a failure.
Platform-specific functions supplied by the desktop host are not automatically
registered by the core evaluator. Host-defined symbols must be populated on
each run, not inserted into the symbol table before calling `evaluate()`.

A host can parse once and evaluate the same program repeatedly, passing
new input through the settings callback. Successful, failed, and explicitly
terminated evaluations can all be followed by another evaluation. The parsed
expression tables and their optional source-location table remain intact.
Global variables and runtime-owned values from the previous run do not survive
this reset; external side effects are not undone. A host must copy any needed
runtime-backed results before starting another evaluation.

Parsing a different source clears the old parsed expressions first; a parsing
failure leaves the expression tables empty rather than restoring the previous
program. Clean up the previous evaluation and symbols before replacing its
parsed expressions, since those may hold references to the old expression
storage. If using a source registry for another program, release its old
contents and register the new main source as entry `0` before the next parse.
Release any separately collected `ProgramMetadata` with
`free_program_metadata()` when it is no longer needed (or reuse it through the
metadata-aware parser API, which clears its previous contents).

After evaluating a program, call:

```c
clean_evaluation(interpreter);
clean_symbols(interpreter);
clean_expressions(interpreter);
```

When shredding is enabled, evaluator stack frames and temporary argument/value
descriptors are explicitly wiped after they are no longer needed. Frames for
`(do)` scopes, user-defined function calls, and GC roots link to earlier active
frames, but do not own them. Each frame is unlinked and wiped independently when
its evaluation finishes; following those links to wipe earlier frames would
corrupt the caller’s state. Similarly, wiping a temporary string or array
descriptor does not wipe the allocation it references. Referenced data remains
available until an explicit `(gc)` reclaims it or evaluation cleanup releases
it.

Manual garbage collection does not replace these cleanup operations.
In particular, `(gc)` does not free reachable allocations or reset the symbol
table and parsed expressions.

**Important:** The `EvalOutcome` returned by `evaluate()` may contain pointers
to memory managed by the evaluator or the parsed expressions. These pointers
become invalid after the corresponding cleanup functions are called.

If the resulting value needs to survive cleanup, make an independent copy of
its data **before** cleanup. Copying the `EvalOutcome`, `Datum`, `String`, or
`Array` structures alone is not sufficient for strings and arrays, because
their underlying data is referenced through pointers.

Strings must be copied using their explicit lengths, and arrays containing
strings require copying both the array elements and their referenced string
data.

Numeric results are stored directly in the value structure and do not require
additional allocations or deep copying.

### Interpreter instances and thread safety

Lispico supports multiple independent interpreter instances through the
`Interpreter` structure. Each instance maintains its own parser, evaluator,
symbol table, runtime allocations, and control-flow state.

Interpreter instances can be used concurrently by separate threads, subject
to the following requirements:

* Each instance must have its own non-overlapping writable storage buffers.
* The host must keep those buffers valid for the lifetime of the instance.
* Parsing, evaluation, symbol modification, and cleanup of the **same**
  interpreter instance must not happen concurrently.
* Different interpreter instances do not require a shared interpreter-level
  mutex.
* Host-provided callbacks and native functions must synchronize access to
  any shared mutable application state.
* Shared external resources, such as standard output, may require additional
  synchronization if interleaved operations are undesirable.
* The host must not change process-wide settings, such as the C locale,
  concurrently with interpreter operations that depend on them.

Interpreter-owned runtime allocations are tracked and cleaned up separately
for each instance. Cleaning up one interpreter does not release another
interpreter’s storage or allocations.

#### Concurrency testing

Two C tests cover interpreter isolation:

* `tests/c/interpreter-isolation.c` verifies independent state and cleanup
  across multiple interpreter instances.
* `tests/c/interpreter-multi-thread.c` exercises concurrent parsing,
  evaluation, allocation, control flow, failures, and cleanup using eight
  pthreads and 3,000 iterations per thread.

The multithreaded test runs with pthreads in the ordinary C test suite. A
separate GCC ThreadSanitizer build (`tests/run-memory-checks.sh thread`)
instruments both the test and all interpreter objects using
`-fsanitize=thread` to detect data races in exercised code paths.

Passing these tests provides evidence of thread safety but does not guarantee
the absence of all concurrency bugs. The host remains responsible for
synchronization of shared resources and for ensuring that each interpreter
instance is accessed safely.

## Testing

You can run all the ordinary (non-instrumented) tests:

```console
# Enter nix-shell first (to supply dependencies)
$ nix-shell

# Build the interpreter first
$ ./build.sh

# Run all test suites sequentially
$ tests/run.sh
```

Or you can run them individually:

```console
# Enter nix-shell first (to supply dependencies)
$ nix-shell

# Build the interpreter first
$ ./build.sh

$ tests/run-examples.sh
$ tests/run-file-io.sh
$ tests/run-cli.sh
$ tests/run-source-highlight.sh
$ tests/run-c.sh
```

The standalone parser tests are in `tests/c/parse-cli-args.c` and run with
`tests/run-c.sh`. The executable integration tests in `tests/run-cli.sh` check
argument parsing, typed scalars and arrays, interpolation, freezing, and
CLI error behavior. `tests/run-source-highlight.sh` tests the `bat` preset
with a fake executable, including tab conversion and silent fallback, as well
as shell execution, context variables, environment overrides, and warnings.
All are also run in CI.

The `tests/c/storage-ownership.c` and `tests/c/parser-storage-growth.c`
suites exercise fixed and owned tables, capacity boundaries, relocation,
source mapping, macro provenance and parser reuse. The growth suite compares
a large expanded program against a fixed-capacity reference, including its
expressions, allocations, locations and expansion traces. The CLI tests
also check default growth, custom and fixed capacities, and termination of
expression-producing macro loops at the configured maximum, with and without
source mapping.

The `tests/c/storage-usage.c` suite checks exact storage accounting, shared
literal and array references, source buffer capacities, macro provenance,
metadata, runtime allocations, binary units and rendering-only reports.
The CLI suite also verifies instruction handling, option precedence, output
streams, reporting after evaluation failure, and grown capacities.

The binary output tests cover all 18 printing and file-writing functions.
`tests/c/binary-output-registration.c` checks all 64 ways a host can select
the native, little-endian and big-endian groups for streams and files.
`tests/run-cli.sh` sends 513 floats across two conversion-buffer boundaries
and compares stdout, stderr and the combined file against independent
byte sequences. The samples include negative zero, a NaN payload and the
smallest positive subnormal.

The `tests/c/memory-wiping.c` suite verifies `wipe_memory()` directly and
uses GNU-compatible linker wrappers (configured in `memory-wiping.env`)
to inspect the full requested allocation size immediately before `free()`.
It checks runtime buffers, expression allocations, metadata, temporary parser
allocations and recursive local snapshots on success and failure, including
injected parser allocation failures. The wrappers are test-only, require a
linker supporting `--wrap`, and do not alter the interpreter’s allocator API.
The suite also verifies `resize_memory()` on growth, shrinking, initial
allocation and failure; source registry relocation; mapped and unmapped
include buffers; and streaming file-buffer growth and optional shrinking.
For binary output, the wrappers check that printing and writing to a
NUL-terminated filename make no Lispico allocation attempts. A filename
slice without a terminator requires one temporary copy. The tests check
its erasure on success and validation failure, and inject a failure at
the copy allocation. Internal C library stream buffers are outside these
allocation counts.

Tracked allocations are poisoned to check the full allocation, including
unused capacity. A tracked `realloc()` call is rejected. This is not a general
heap leak check; sanitizer and leak-checking builds are separate.

### Sanitizers and leak checking

On Linux, the nix-shell supplies GCC and Valgrind (`pkgs.valgrind`). Run the
memory checks in separate configurations:

```sh
nix-shell --pure --run './tests/run-memory-checks.sh address'
nix-shell --pure --run './tests/run-memory-checks.sh thread'
nix-shell --pure --run './tests/run-memory-checks.sh valgrind'
```

* `address`: AddressSanitizer, UndefinedBehaviorSanitizer and LeakSanitizer.
  Builds the interpreter and all C tests with `-O1 -g`, frame pointers and
  `-fsanitize=address,undefined`. Leak detection is enabled, recovery is
  disabled and diagnostics cause a nonzero exit status. Runs all C tests,
  example regressions, file I/O, CLI and source highlighting tests against
  the instrumented builds.
* `thread`: ThreadSanitizer instruments all interpreter objects and the
  multithreaded test, independently of the address sanitizer build. Data
  race reports cause a nonzero exit status.
* `valgrind`: builds unsanitized test executables with debug information and
  runs Memcheck on eight representative C suites covering parser failures,
  macros, control-flow unwinding, evaluation reuse, ownership, storage
  boundaries and memory wiping. Invalid accesses and definite, indirect
  or possible leaks fail the run (`--error-exitcode=99`). Still-reachable
  allocations are reported but do not by themselves constitute a failure.
  Valgrind is required for this mode, not silently skipped when missing.

The configurations build in temporary output directories, leave the ordinary
executables untouched, and run sequentially with longer per-test timeouts.
The ordinary regression tests and their exact-output fixtures are unchanged.
The CI workflow runs all three configurations in separate Nix-shell jobs;
no sanitizer or Valgrind packages are installed via the host package manager.
On the isolated Linux CI runners only, the sanitizer jobs attempt to reduce
`vm.mmap_rnd_bits` to 28 if necessary to avoid shadow-memory mapping failures.
If the runner denies this change, the job reports a warning and continues
with the existing kernel setting.

The C runner can also build a selected set of suites from shared interpreter
objects, e.g.:

```sh
tests/run-c.sh tests/c/parser-limits.c tests/c/memory-wiping.c
```

The runner accepts `C_TEST_TIMEOUT` (default `30s`), `C_TEST_OUTPUT_DIR`
(default `.`), and `C_TEST_VALGRIND=1` to run selected unsanitized tests under
Memcheck. Do not mix Valgrind with sanitizer compiler flags.

Measure time and memory usage for all examples individually:

```sh
nix-shell --run './build.sh && tests/measure-examples.sh'
```

## Development environment

### [direnv](https://direnv.net) example

Create `.envrc`:

```sh
use nix
```

### Local Vim configuration example

```vim
se cc=81,101 tw=100

" Prevent *.h files from being detected as C++
augroup force_c_headers
  autocmd!
  autocmd BufReadPost,BufNewFile *.h setlocal filetype=c
augroup END

" I prefer different treesitter syntax highlighting over default commonlisp one
augroup force_custom_lisp_syntax_hl
  autocmd!
  autocmd BufReadPost,BufNewFile *.lisp setlocal filetype=scheme
augroup END

let g:ale_linters_explicit = 1
let g:ale_linters = {'c': ['cc'], 'sh': ['shellcheck']}
let g:ale_c_cc_executable = 'gcc'
let g:ale_c_cc_options = '-std=c23 -Wall -Wextra -Wpedantic -Wno-pragma-once-outside-header'
```

## License

SPDX: MIT

All files in this repository (apart from third-party dependencies) are
licensed under [MIT](LICENSE).
