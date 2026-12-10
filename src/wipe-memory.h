#pragma once

#include <stdlib.h>

void wipe_memory(void *data, size_t size);

// Allocate replacement storage, preserving the smaller of the old and new
// sizes. Wipe the entire previous allocation before freeing it on success.
// A NULL input requires an old size of zero. A zero new size is rejected.
// On failure, the original allocation remains owned by the caller and is
// unchanged. Additional bytes in a grown allocation are uninitialized.
void* resize_memory(void *data, size_t old_size, size_t new_size);
