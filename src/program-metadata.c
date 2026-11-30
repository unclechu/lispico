#include <stdlib.h>
#include <string.h>

#include "program-metadata.h"
#include "wipe-memory.h"

void free_program_metadata(ProgramMetadata *metadata) {
  if (metadata == NULL) return;

  for (size_t i = 0; i < metadata->instructions_count; ++i) {
    ProgramInstruction *instruction = &metadata->instructions[i];

    if (instruction->name != NULL) {
      wipe_memory(instruction->name, strlen(instruction->name) + 1u);
      free(instruction->name);
    }

    for (size_t j = 0; j < instruction->argc; ++j) {
      Value *value = &instruction->args[j].value;
      if (value->type == TYPE_STRING && value->as.string.data != NULL) {
        char *data = (char*)value->as.string.data;
        wipe_memory(data, value->as.string.length + 1u);
        free(data);
      }
    }
    if (instruction->args != NULL) {
      wipe_memory(instruction->args, instruction->argc * sizeof(*instruction->args));
      free(instruction->args);
    }
  }

  if (metadata->instructions != NULL) {
    wipe_memory(
      metadata->instructions,
      metadata->instructions_count * sizeof(*metadata->instructions)
    );
    free(metadata->instructions);
  }

  *metadata = (ProgramMetadata) {0};
}
