#pragma once

#include "stdlib-macros.h"
#include "symbol.h"

ADD_STDLIB_FN_TYPE_DEF(std_has_env_var);
ADD_STDLIB_FN_TYPE_DEF(std_read_env_var);

#define POPULATE_STDLIB_ENV_VAR() \
  ADD_FN_SYMBOL("has-env-var", std_has_env_var); \
  ADD_FN_SYMBOL("read-env-var", std_read_env_var);
