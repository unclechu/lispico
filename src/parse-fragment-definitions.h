#pragma once

#define _POSIX_C_SOURCE 200809L

#include <sys/stat.h>

#include "parse.h"
#include "number.h"
#include "storage.h"
#include "wipe-memory.h"

// File identities that declared (instruction "include-once") during this parse.
// This list is independent of the source registry and active include frames.
typedef struct IncludeOnceEntry {
  dev_t device;
  ino_t inode;
  struct IncludeOnceEntry *next;
} IncludeOnceEntry;

typedef struct IncludeFrame {
  dev_t device;
  ino_t inode;
  const struct IncludeFrame *previous;
} IncludeFrame;

typedef struct {
  SourceRegistry *registry;
  const IncludeFrame *active;
} IncludeContext;

// A source override of an initial host definition, e.g. `(define "LIMIT" 42)`
// or `(undefine "LIMIT")`. The node owns its inline name and complete AST.
typedef struct SourceDefinition {
  struct SourceDefinition *next;
  bool defined; // False masks an initial host definition.
  struct MacroNode *syntax; // Owned AST; NULL masks an initial definition.
  uint64_t generation; // Encounter order of the most recent successful `define`.
  size_t size; // Allocation size, including the inline name.
  char name[];
} SourceDefinition;

// One global definition context shared by all files, conditions and expansions
// in a parse. Source overrides never modify the caller’s linked list.
typedef struct {
  const ParseTimeDefinition *host;
  SourceDefinition *source;
  uint64_t generation; // Shared encounter counter for definitions and macro binding snapshots.
} ParseTimeDefinitionContext;

// A deferred Confetti syntax diagnostic in a conditional body. It is not a
// runtime `ExpressionKind` and can only report an error if that node is emitted.
#define MACRO_NODE_SYNTAX_ERROR 0u

// An implicitly quoted Confetti target, e.g. `x = 42` or `$x[i]`. Its
// sole child is the bare name AST, substituted before becoming `EXPR_STRING`.
// This wrapper is private syntax and never occupies a runtime expression slot.
#define MACRO_NODE_QUOTED_NAME (UINT32_MAX - 1u)

// Lispico Confetti `expr` bypasses parse-time dispatch for the list itself.
#define MACRO_NODE_RAW_LIST (UINT32_MAX - 2u)

// Raw macro syntax is held outside the runtime expression table. Nodes contain
// complete expressions, so substitutions never modify string fragments.
// For example, `(macro "twice" (args "x") (+ x x))` stores `(+ x x)` as a
// list node whose first child is `+`, followed by two name nodes `x`.
// `(expand-macro "twice" (+ 1 2))` also stores `(+ 1 2)` as a `MacroNode` tree
// until substitution. Neither tree is evaluated or stored in runtime storage yet.
typedef struct MacroNode {
  uint32_t kind; // `ExpressionKind` or a private `MACRO_NODE_*` syntax kind.
  uint32_t data; // Numeric value or its 32-bit representation, e.g. for `42`.
  char *text; // Owned name, decoded string, numeric spelling or deferred syntax diagnostic.
  size_t text_length; // Text length in bytes, excluding the terminating `\0`.
  ExpressionSourceLocation location; // Original position in the template or argument source.
  struct MacroNode *first_child; // First expression inside a list, e.g. `+` in `(+ x x)`.
  struct MacroNode *next; // Next sibling, either in a list, body or actual argument sequence.
  bool literal_name; // A constructed name value, not a reference to a definition.
  bool captured_argument; // Root of actual syntax cloned into a generated macro.
} MacroNode;

// One formal parameter declared in `(args "a" "b" "c")`.
// The linked list stores the names `a` -> `b` -> `c` in declaration order,
// without quotes. Actual argument syntax belongs to `MacroNode`, not `MacroParameter`.
typedef struct MacroParameter {
  char *name;
  struct MacroParameter *next;
} MacroParameter;

// One named parse-time template, e.g. `(macro "foo" (args "a" "b") (* a 2) (+ b 5))`.
// `name` is `foo`, `parameters` is `a` -> `b`, and `body` is a sibling chain
// of two list nodes: `(* a 2)` -> `(+ b 5)`. The `(macro …)` and `(args …)`
// wrappers themselves are not stored in `body` or emitted at runtime.
typedef struct MacroDefinition {
  char *name; // Owned literal macro name, without quotes.
  MacroParameter *parameters; // Owned formal parameter list, NULL for `(args)`.
  MacroNode *body; // Owned template expressions, NULL for an empty body.
  size_t parameter_count; // Number of formal parameters (2 in the example above).
  uint64_t generation; // Encounter order; zero until registration succeeds.
  size_t active_count; // Invocations borrowing this definition.
  bool retired; // Replaced or removed; no longer visible.
  bool variadic; // `(var-args …)` permits additional unnamed arguments.
  ExpressionSourceLocation location; // Opening `(` of the macro definition.
  struct MacroDefinition *next; // Next definition in the macro context.
} MacroDefinition;

// Parse-local registry of macro definitions in encounter order. After
// `(macro "a" (args) 1) (macro "b" (args) 2)`, `first` is `a` and `last` is `b`.
// Included files and selected conditions share this registry; forward references
// to macros not yet registered are rejected. The registry owns the definitions
// and releases them at the end of the parse, whether parsing succeeds or fails.
typedef struct {
  MacroDefinition *first;
  MacroDefinition *last;
} MacroContext;

// One temporary mapping from a formal parameter to its actual argument syntax.
// `(expand-macro "foo" 20 (+ 1 2))` with `(args "a" "b")` creates bindings
// `a` -> `20` and `b` -> `(+ 1 2)`, not `b` -> `3`.
// The argument may itself refer to an outer macro parameter, so its original
// binding environment must travel with the argument. For example, if `outer`
// passes its `x` to `inner` as `(expand-macro "inner" x)`, resolving the inner
// parameter must look up `x` in outer’s bindings, not in inner’s bindings.
// The binding borrows its name, value and environment; it does not own them.
typedef struct MacroBinding {
  const char *name; // Formal parameter name or implicit `argc`.
  const MacroNode *value; // Actual argument AST node supplied by the caller.
  uint64_t generation; // Definition counter when this parameter was bound.
  const struct MacroBinding *value_bindings; // Environment in which `value` was supplied.
  struct MacroBinding *next; // Next binding of this invocation, not the outer environment.
  // The implicit `argc` binding is also the tail of each invocation’s binding
  // list. It retains all actual syntax, including unnamed arguments. Its
  // `value_bindings` points to the environment supplying those arguments.
  bool implicit_argc;
  const MacroNode *arguments;
  size_t argument_count;
} MacroBinding;

typedef struct MacroDeferScope MacroDeferScope;

// One active expansion on the parser’s expansion stack. If `outer` expands
// `(expand-macro "inner" x)`, inner’s frame points back to outer’s frame.
// This stack detects recursion through macro bodies and bounds expansion depth.
// Substituted fragments retain the active trace, but are not recursively
// dispatched as parser operations.
typedef struct MacroExpansionFrame {
  const MacroDefinition *macro; // Definition being expanded.
  const struct MacroExpansionFrame *previous; // Next outer active frame.
  const MacroExpansionTrace *trace; // Registry-owned provenance, if source mapping is enabled.
  MacroDeferScope *defer_scope; // Actual invocation, even during argument substitution.
} MacroExpansionFrame;

// One LIFO registration owns a copy of the deferred syntax, but borrows the
// bindings of the invocation or its callers. These outlive deferred expansion.
// The frame snapshot preserves recursion checks and provenance of substituted
// argument syntax without retaining a pointer to a temporary argument frame.
// Its previous frame belongs to the caller, which is still on the C stack.
typedef struct MacroDeferredRegistration {
  MacroNode *body;
  const MacroBinding *bindings;
  MacroExpansionFrame frame;
  struct MacroDeferredRegistration *next;
} MacroDeferredRegistration;

struct MacroDeferScope {
  MacroDeferredRegistration *first;
  bool exiting;
};

typedef struct {
  Interpreter *interpreter;

  // Input text
  const char *source;
  size_t length;
  const char *path;
  bool is_included;
  uint32_t source_id;
  IncludeContext *includes; // `NULL` for the original single-source parser API.
  ProgramMetadata *metadata; // Owned by the current parse operation.
  MacroContext *macros; // Shared across includes and selected conditions.
  const MacroExpansionFrame *active_macro; // Parent when parsing macro-generated includes.
  ParseTimeDefinitionContext *definitions; // Shared host definitions and source overrides.
  uint32_t splice_depth; // Nesting of transparent parse-time lists, including conditions.
  IncludeOnceEntry **include_once_entries; // Shared across the entire parse operation.
  uint32_t file_base_depth; // Depth at which this file was included.
  bool has_source_expressions; // Instructions do not count as source expressions.

  // Parsing character position relative to the input
  size_t position;
  // Current line of the input where the parser is currently looking at
  size_t line;
  // Current column of the line of the input where the parser is currently looking at
  size_t column;

  // S-expression current depth
  uint32_t depth;

  // Error message pointer to report error message to
  char (*error)[ERR_MSG_SIZE];
  ParseDiagnostic *diagnostic; // Optional, for the host’s error renderer.
} Parser;

// A sequence of sibling expressions. An empty range has both indices set to
// EXPR_NONE. Includes return zero or more expressions here.
typedef struct {
  uint32_t first;
  uint32_t last;
} ParsedExpressions;
