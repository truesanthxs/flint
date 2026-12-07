#include "ast.h"

#include <stdlib.h>
#include <string.h>

struct FlAstArena {
    void **allocations;
    size_t count;
    size_t capacity;
};

FlAstArena *fl_ast_arena_create(void) {
    return calloc(1, sizeof(FlAstArena));
}

void fl_ast_arena_destroy(FlAstArena *arena) {
    if (arena == NULL) return;
    for (size_t i = 0; i < arena->count; ++i) free(arena->allocations[i]);
    free(arena->allocations);
    free(arena);
}

void *fl_ast_alloc(FlAstArena *arena, size_t size) {
    if (arena == NULL) return NULL;
    void *allocation = calloc(1, size);
    if (allocation == NULL) return NULL;
    if (arena->count == arena->capacity) {
        size_t next_capacity = arena->capacity == 0 ? 64 : arena->capacity * 2;
        void **next = realloc(arena->allocations, next_capacity * sizeof(void *));
        if (next == NULL) {
            free(allocation);
            return NULL;
        }
        arena->allocations = next;
        arena->capacity = next_capacity;
    }
    arena->allocations[arena->count++] = allocation;
    return allocation;
}

char *fl_ast_copy_text(FlAstArena *arena, const char *text, size_t length) {
    char *copy = fl_ast_alloc(arena, length + 1);
    if (copy != NULL) {
        memcpy(copy, text, length);
        copy[length] = '\0';
    }
    return copy;
}
