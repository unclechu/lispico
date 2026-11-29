#pragma once

#include "stdlib-macros.h"
#include "symbol.h"

ADD_STDLIB_FN_TYPE_DEF(std_var);
ADD_STDLIB_FN_TYPE_DEF(std_local);
ADD_STDLIB_FN_TYPE_DEF(std_get);
ADD_STDLIB_FN_TYPE_DEF(std_var_ref);
ADD_STDLIB_FN_TYPE_DEF(std_variables);
ADD_STDLIB_FN_TYPE_DEF(std_local_variables);
ADD_STDLIB_FN_TYPE_DEF(std_reset);
ADD_STDLIB_FN_TYPE_DEF(std_set);
ADD_STDLIB_FN_TYPE_DEF(std_override);
ADD_STDLIB_FN_TYPE_DEF(std_rebind);
ADD_STDLIB_FN_TYPE_DEF(std_freeze);
ADD_STDLIB_FN_TYPE_DEF(std_is_frozen);

bool get_variable_name(const Datum *datum, char (*name)[SYMBOL_NAME_SIZE]);

#define POPULATE_STDLIB_VARIABLES() \
  ADD_FN_SYMBOL("var", std_var); \
  ADD_FN_SYMBOL("local", std_local); \
  ADD_FN_SYMBOL("get", std_get); \
  ADD_FN_SYMBOL("var-ref", std_var_ref); \
  ADD_FN_SYMBOL("variables", std_variables); \
  ADD_FN_SYMBOL("local-variables", std_local_variables); \
  ADD_FN_SYMBOL("reset", std_reset); \
  ADD_FN_SYMBOL("set", std_set); \
  ADD_FN_SYMBOL("override", std_override); \
  ADD_FN_SYMBOL("rebind", std_rebind); \
  ADD_FN_SYMBOL("freeze", std_freeze); \
  ADD_FN_SYMBOL("is-frozen", std_is_frozen);
