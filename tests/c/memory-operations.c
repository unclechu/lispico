#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../src/parse.h"
#include "../../src/storage.h"
#include "../../src/source-registry.h"

#include "utils/memory-operations-test.h"

int main(void) {
  check_memory_operations();
  check_memory_program(
    parse_source_with_includes_diagnostic_metadata_definitions,
    "(instruction \"memory-shredding\")\n"
    "(define \"TREE\" (+ 1 2))\n"
    "(macro-assert (== (descend TREE) 3))\n"
    "(macro \"value\" (args \"n\") (descend (+ n 1)))\n"
    "(var \"n\" (expand-macro \"value\" 41))\n"
    "(assert (== (expand-macro \"value\" (macro-splice (seq 41))) n))\n"
    "(macro \"keep\" (args \"x\") (macro-emit x))\n"
    "(define \"ROWS\" (expand-macro \"keep\" (seq (seq))))\n"
    "(arr-new \"a\" u32 2)\n"
    "(str-new \"b\" 8)\n"
    "(assert (== (arr-get a 0) 0))\n"
    "(assert (== (str-size b) 8))\n"
    "(assert (== (str-len b) 0))\n"
    "(assert (== (stringify n) \"42\"))\n"
    "n\n",
    "(instruction \"no-memory-shredding\")\n42\n",
    "(instruction \"memory-shredding\" 1)\n",
    "(instruction \"memory-shredding\")\n"
    "(define \"SECRET\" \"temporary text\")\n"
    "(undefine \"SECRET\")\n"
    "(instruction \"no-memory-shredding\")\n42\n"
  );
  return 0;
}
