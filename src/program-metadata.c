#include <stdlib.h>
#include <string.h>

#include "program-metadata.h"
#include "wipe-memory.h"

void free_program_metadata(ProgramMetadata *metadata) {
  if (metadata == NULL) return;

  ProgramInstruction *instruction = metadata->instructions;
  while (instruction != NULL) {
    ProgramInstruction *next_instruction = instruction->next;

    if (instruction->name != NULL) {
      // +1 to include `\0`
      memory_shred(
        &metadata->memory,
        instruction->name,
        strlen(instruction->name) + 1u
      );
      memory_deallocate(&metadata->memory, instruction->name);
    }

    ProgramMetadataArg *arg = instruction->args;
    while (arg != NULL) {
      ProgramMetadataArg *next_arg = arg->next;
      if (arg->value.type == TYPE_STRING && arg->value.as.string.data != NULL) {
        char *data = (char*)arg->value.as.string.data;
        // +1 to include `\0`
        memory_shred(
          &metadata->memory,
          data,
          arg->value.as.string.length + 1u
        );
        memory_deallocate(&metadata->memory, data);
      }
      memory_shred(&metadata->memory, arg, sizeof(*arg));
      memory_deallocate(&metadata->memory, arg);
      arg = next_arg;
    }

    memory_shred(&metadata->memory, instruction, sizeof(*instruction));
    memory_deallocate(&metadata->memory, instruction);
    instruction = next_instruction;
  }

  memory_reset(&metadata->memory, metadata, sizeof(*metadata));
}
