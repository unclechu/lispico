#include <string.h>

#include "wipe-memory.h"

// Explicitly wipe memory (in case there’s sensitive data is present).
//
// `volatile` guards from optimizations.
void wipe_memory(void *data, size_t size) {
  volatile unsigned char *p = data;
  while (size-- > 0) *p++ = 0;
}

// Allocate first so even an unsuccessful resize leaves the caller’s original
// data and ownership intact. Unlike `realloc()`, relocation cannot release the
// previous storage without first wiping it.
void* resize_memory(void *data, size_t old_size, size_t new_size) {
  if (new_size == 0 || (data == NULL && old_size != 0)) return NULL;

  void *replacement = malloc(new_size);
  if (replacement == NULL) return NULL;

  if (data != NULL) {
    size_t copy_size = old_size < new_size ? old_size : new_size;
    if (copy_size != 0) memcpy(replacement, data, copy_size);
    wipe_memory(data, old_size);
    free(data);
  }
  return replacement;
}
