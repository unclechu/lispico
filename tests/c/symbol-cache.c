#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "../../src/evaluate.h"
#include "../../src/parse.h"
#include "../../src/parse-cli-args.h"
#include "../../src/storage.h"

static void parse(Interpreter *interpreter, const char *source) {
  char error[ERR_MSG_SIZE] = {'\0'};
  assert(parse_source(interpreter, source, strlen(source), &error));
}

// Find a parsed text allocation by inspecting the expression table, rather
// than assuming any particular allocation order after text deduplication.
static String parsed_name(Interpreter *interpreter, const char *name) {
  for (uint32_t i = 0; i < interpreter->expression_count; ++i) {
    const Expression *expression = &interpreter->storage.expressions[i];
    if (expression->kind != EXPR_NAME && expression->kind != EXPR_STRING) continue;
    String string = expression_name_string(interpreter, expression->data);
    if (string.length == strlen(name) && memcmp(string.data, name, string.length) == 0)
      return string;
  }
  assert(false);
  return (String) {0};
}

static void check_cli(void) {
  CliOptions options = {0};
  char error[ERR_MSG_SIZE] = {'\0'};
  char *default_args[] = {"lispico"};
  assert(parse_cli_args(1, default_args, &options, error, sizeof(error)) == CLI_PARSE_OK);
  assert(options.symbol_hash_cache && options.symbol_index_cache);
  clean_cli_args(&options);

  char *args[] = {
    "lispico",
    "--no-symbol-hash-cache",
    "--no-symbol-index-cache",
    "--symbol-hash-cache",
  };
  assert(parse_cli_args(4, args, &options, error, sizeof(error)) == CLI_PARSE_OK);
  assert(options.symbol_hash_cache && !options.symbol_index_cache);
  clean_cli_args(&options);
}

int main(void) {
  static Expression expressions[4096] = {0};
  static ExpressionAllocation allocations[1024] = {0};
  static Symbol symbols[1024] = {0};
  static EvalRuntimeAllocation runtime[512] = {0};
  static uint32_t deferred[64] = {0};
  InterpreterStorage storage = {
    .expressions = expressions,
    .expression_capacity = 4096,
    .expression_allocations = allocations,
    .expression_allocation_capacity = 1024,
    .symbols = symbols,
    .symbol_capacity = 1024,
    .runtime_allocations = runtime,
    .runtime_allocation_capacity = 512,
    .deferred_expression_indices = deferred,
    .deferred_expression_capacity = 64,
  };
  Interpreter interpreter = {0};
  assert(configure_interpreter_storage(&interpreter, &storage));
  assert(!interpreter.symbol_hash_cache_enabled && !interpreter.symbol_index_cache_enabled);
  check_cli();

  // Host-provided metadata must share hashes for duplicate names and strings.
  parse(&interpreter, "\"costarring\" costarring \"liquid\" \"a\\0b\"");
  uint32_t hashes[1024] = {0};
  assert(!prepare_symbol_hash_cache_with_storage(&interpreter, hashes, 1));
  assert(prepare_symbol_hash_cache_with_storage(&interpreter, hashes, 1024));
  assert(!interpreter.expression_allocation_hashes_owned);
  String first = parsed_name(&interpreter, "costarring");
  String second = parsed_name(&interpreter, "liquid");
  assert(first.hash_valid && second.hash_valid);
  assert(first.name_hash == symbol_name_hash("costarring"));
  // These two distinct ASCII names collide under 32-bit FNV-1a.
  assert(first.name_hash == second.name_hash);
  assert(expressions[0].data == expressions[1].data);
  assert(hashes[expressions[3].data] == 0); // Embedded NUL is not a valid name.

  // Exercise an exact negative result, a later insertion, and a hash collision.
  interpreter.symbol_index_cache_enabled = true;
  assert(symbol_lookup_cached(&interpreter, "costarring", &first, EXPR_NONE, false) == NULL);
  Symbol *one = symbol_define(&interpreter, "costarring", SYM_VARIABLE);
  Symbol *two = symbol_define(&interpreter, "liquid", SYM_VARIABLE);
  assert(one != NULL && two != NULL && one != two);
  assert(one->name_hash == two->name_hash);
  assert(symbol_lookup_cached(&interpreter, "costarring", &first, EXPR_NONE, false) == one);
  assert(symbol_lookup_cached(&interpreter, "liquid", &second, EXPR_NONE, false) == two);
  assert(symbol_lookup_cached(&interpreter, "costarring", &first, EXPR_NONE, true) == NULL);
  Symbol *function = symbol_define(&interpreter, "_FN_costarring", SYM_LABEL);
  assert(function != NULL);
  assert(symbol_lookup_cached(&interpreter, "costarring", &first, EXPR_NONE, true) == function);
  assert(symbol_lookup_cached(&interpreter, "costarring", &first, EXPR_NONE, false) == one);

  // Resolve a scoped miss, then define the local. The global cached slot
  // must not mask a newly inserted nearer symbol.
  EvalLocalScopeFrame scope = { .expression_index = 42 };
  interpreter.local_scope = &scope;
  assert(symbol_lookup_scoped_cached(&interpreter, "costarring", &first) == one);
  Symbol *local = symbol_define(&interpreter, "_LOCAL_42_costarring", SYM_VARIABLE);
  assert(local != NULL);
  assert(symbol_lookup_scoped_cached(&interpreter, "costarring", &first) == local);
  interpreter.local_scope = NULL;
  assert(symbol_lookup_scoped_cached(&interpreter, "costarring", &first) == one);

  #if EVAL_SYMBOL_INDEX_CACHE_ENTRY_COUNT > 0
    bool populated = false;
    for (uint32_t i = 0; i < EVAL_SYMBOL_INDEX_CACHE_ENTRY_COUNT; ++i)
      if (interpreter.symbol_index_cache[i].valid) populated = true;
    assert(populated);
  #endif
  clean_symbols(&interpreter);
  assert(symbol_lookup_cached(&interpreter, "costarring", &first, EXPR_NONE, false) == NULL);
  clean_expressions(&interpreter);
  assert(interpreter.expression_allocation_hashes == NULL);
  for (size_t i = 0; i < 1024; ++i) assert(hashes[i] == 0);
  #if EVAL_SCOPED_HASH_CACHE_ENTRY_COUNT > 0
    for (uint32_t i = 0; i < EVAL_SCOPED_HASH_CACHE_ENTRY_COUNT; ++i)
      assert(!interpreter.scoped_hash_cache[i].valid);
  #endif
  #if EVAL_SYMBOL_INDEX_CACHE_ENTRY_COUNT > 0
    for (uint32_t i = 0; i < EVAL_SYMBOL_INDEX_CACHE_ENTRY_COUNT; ++i)
      assert(!interpreter.symbol_index_cache[i].valid);
  #endif

  // Run identical source in all four independent runtime configurations.
  // A mutation through a writable alias must never use a stale cached hash.
  const char source[] =
    "(var \"x\" 10) "
    "(var \"y\" 20) "
    "(var \"literal\" (immutable-ref \"x\")) "
    "(var \"writable\" \"x\") "
    "(var \"view\" (immutable-ref writable)) "
    "(var \"ref\" (var-ref \"x\")) "
    "(var \"slice\" (str-take \"xy\" 1)) "
    "(assert (== (get literal) 10)) "
    "(assert (== (get view) 10)) "
    "(str-set \"writable\" 0 (str-char \"y\")) "
    "(assert (== (get view) 20)) "
    "(assert (== (get ref) 10)) "
    "(assert (== (get slice) 10)) "
    "(override \"writable\" \"x\") "
    "(str-set \"writable\" 0 (str-char \"y\")) "
    "(assert (== (get writable) 20)) "
    "(fn \"x\" 77) "
    "(assert (== (x) 77)) "
    "(assert (== x 10)) "
    "(repeat 3 (do "
      "(local \"x\" 5) "
      "(assert (== (get \"x\") 5)) "
      "(assert (== (get literal) 5)) "
      "(assert (== (call \"x\") 77)) "
      "(set \"x\" 6) "
      "(assert (== x 6)))) "
    "(assert (== x 10)) "
    "(get writable)";
  for (uint32_t mode = 0; mode < 4; ++mode) {
    parse(&interpreter, source);
    if (mode & 1u) assert(prepare_symbol_hash_cache(&interpreter));
    interpreter.symbol_index_cache_enabled = (mode & 2u) != 0;
    EvalOutcome result = evaluate(&interpreter, NULL, NULL);
    if (result.kind != EVAL_OK) fprintf(stderr, "%s\n", result.as.fail_msg);
    assert(result.kind == EVAL_OK);
    assert(result.result.kind == SYM_VARIABLE);
    assert(result.result.as.value.type == TYPE_U32 && result.result.as.value.as.u32 == 20);
    Symbol *writable = symbol_lookup(&interpreter, "writable");
    Symbol *literal = symbol_lookup(&interpreter, "literal");
    Symbol *view = symbol_lookup(&interpreter, "view");
    Symbol *slice = symbol_lookup(&interpreter, "slice");
    assert(writable != NULL && literal != NULL && view != NULL && slice != NULL);
    assert(!writable->as.variable.as.string.hash_valid);
    assert(!writable->as.variable.as.string.has_expression_allocation);
    assert(literal->as.variable.as.string.hash_valid == ((mode & 1u) != 0));
    assert(literal->as.variable.as.string.has_expression_allocation);
    assert(!view->as.variable.as.string.hash_valid && !slice->as.variable.as.string.hash_valid);
    #if EVAL_SCOPED_HASH_CACHE_ENTRY_COUNT > 0
      if (mode & 1u) {
        bool populated = false;
        for (uint32_t i = 0; i < EVAL_SCOPED_HASH_CACHE_ENTRY_COUNT; ++i)
          if (interpreter.scoped_hash_cache[i].valid) populated = true;
        assert(populated);
      }
    #endif
    // Repeated evaluation reuses program hashes but rebuilds symbol slots.
    result = evaluate(&interpreter, NULL, NULL);
    assert(result.kind == EVAL_OK && result.result.as.value.as.u32 == 20);
  }
  destroy_interpreter_storage(&interpreter);
  puts("Symbol hash and index cache tests passed");
  return 0;
}
