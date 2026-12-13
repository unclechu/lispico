#pragma once

#include <string.h>

#include "expression.h"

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

// Only a structural list head is a splice. A constructed literal name or a
// raw Confetti list may spell `seq` without designating that operation.
static inline bool macro_expression_is_sequence(const MacroNode *node) {
  const MacroNode *head = node->first_child;
  return (
    node->kind == EXPR_LIST &&
    head != NULL &&
    head->kind == EXPR_NAME &&
    !head->literal_name &&
    head->text != NULL &&
    strcmp(head->text, "seq") == 0
  );
}
