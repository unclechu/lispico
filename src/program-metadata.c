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
      wipe_memory(instruction->name, strlen(instruction->name) + 1u); // +1 to include `\0`
      free(instruction->name);
    }

    ProgramMetadataArg *arg = instruction->args;
    while (arg != NULL) {
      ProgramMetadataArg *next_arg = arg->next;
      if (arg->value.type == TYPE_STRING && arg->value.as.string.data != NULL) {
        char *data = (char*)arg->value.as.string.data;
        wipe_memory(data, arg->value.as.string.length + 1u); // +1 to include `\0`
        free(data);
      }
      wipe_memory(arg, sizeof(*arg));
      free(arg);
      arg = next_arg;
    }

    wipe_memory(instruction, sizeof(*instruction));
    free(instruction);
    instruction = next_instruction;
  }

  wipe_memory(metadata, sizeof(*metadata));
}
