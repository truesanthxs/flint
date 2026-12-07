#define _POSIX_C_SOURCE 200809L

#include "ast.h"
#include "codegen.h"
#include "parser.h"
#include "semantic.h"

#include <errno.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

typedef enum {
    COMMAND_BUILD,
    COMMAND_RUN,
    COMMAND_CHECK,
    COMMAND_EMIT_ASM,
    COMMAND_HELP,
    COMMAND_VERSION
} Command;

typedef struct {
    Command command;
    const char *input_path;
    const char *output_path;
    bool has_output;
} Options;

static void print_usage(FILE *stream) {
    fputs("FLINT 0.2.0\n"
          "Usage: flint <build|run|check|emit-asm> source.fl [-o output]\n"
          "       flint <help|version>\n", stream);
}

static bool parse_options(int argc, char **argv, Options *options) {
    if (argc == 1 || (argc == 2 && strcmp(argv[1], "help") == 0)) {
        options->command = COMMAND_HELP;
        return true;
    }
    if (argc == 2 && strcmp(argv[1], "version") == 0) {
        options->command = COMMAND_VERSION;
        return true;
    }
    if (argc < 3) return false;
    if (strcmp(argv[1], "build") == 0) options->command = COMMAND_BUILD;
    else if (strcmp(argv[1], "run") == 0) options->command = COMMAND_RUN;
    else if (strcmp(argv[1], "check") == 0) options->command = COMMAND_CHECK;
    else if (strcmp(argv[1], "emit-asm") == 0) options->command = COMMAND_EMIT_ASM;
    else return false;
    options->input_path = argv[2];
    for (int i = 3; i < argc; ++i) {
        if (strcmp(argv[i], "-o") == 0 && i + 1 < argc) {
            options->output_path = argv[++i];
            options->has_output = true;
        } else {
            fprintf(stderr, "flint: unexpected argument '%s'\n", argv[i]);
            return false;
        }
    }
    return true;
}

static char *read_source(const char *path, size_t *length) {
    FILE *file = fopen(path, "rb");
    if (file == NULL) {
        fprintf(stderr, "flint: cannot open '%s': %s\n", path, strerror(errno));
        return NULL;
    }
    if (fseek(file, 0, SEEK_END) != 0) {
        fprintf(stderr, "flint: cannot seek '%s'\n", path);
        fclose(file);
        return NULL;
    }
    long file_size = ftell(file);
    if (file_size < 0 || fseek(file, 0, SEEK_SET) != 0) {
        fprintf(stderr, "flint: cannot read '%s'\n", path);
        fclose(file);
        return NULL;
    }
    char *source = malloc((size_t)file_size + 1);
    if (source == NULL) {
        fprintf(stderr, "flint: out of memory reading '%s'\n", path);
        fclose(file);
        return NULL;
    }
    *length = fread(source, 1, (size_t)file_size, file);
    if (ferror(file)) {
        fprintf(stderr, "flint: failed while reading '%s'\n", path);
        free(source);
        fclose(file);
        return NULL;
    }
    source[*length] = '\0';
    fclose(file);
    return source;
}

static void print_diagnostic(const char *path, const char *code, const char *message,
                             FlSpan span, const char *source) {
    fprintf(stderr, "error[%s]: %s\n  --> %s:%u:%u\n", code, message,
            path, span.line, span.column);
    const char *line_start = source;
    for (unsigned line = 1; line < span.line && *line_start != '\0'; ++line) {
        const char *newline = strchr(line_start, '\n');
        if (newline == NULL) return;
        line_start = newline + 1;
    }
    const char *line_end = strchr(line_start, '\n');
    size_t line_length = line_end == NULL ? strlen(line_start) : (size_t)(line_end - line_start);
    fprintf(stderr, "%4u | %.*s\n     | ", span.line, (int)line_length, line_start);
    for (unsigned column = 1; column < span.column; ++column) fputc(' ', stderr);
    fputs("^\n", stderr);
}

static int run_process(char *const arguments[]) {
    pid_t child = fork();
    if (child == 0) {
        execvp(arguments[0], arguments);
        fprintf(stderr, "flint: cannot run %s: %s\n", arguments[0], strerror(errno));
        _exit(127);
    }
    if (child < 0) {
        perror("flint: fork");
        return 127;
    }
    int status = 0;
    if (waitpid(child, &status, 0) < 0) return 127;
    return WIFEXITED(status) ? WEXITSTATUS(status) : 128;
}

static char *default_output_name(const char *input_path) {
    size_t length = strlen(input_path);
    if (length > 3 && strcmp(input_path + length - 3, ".fl") == 0) length -= 3;
    char *output = malloc(length + 1);
    if (output == NULL) return NULL;
    memcpy(output, input_path, length);
    output[length] = '\0';
    return output;
}

static int compile_source(const Options *options) {
    size_t source_length = 0;
    char *source = read_source(options->input_path, &source_length);
    if (source == NULL) return 1;
    FlAstArena *arena = fl_ast_arena_create();
    if (arena == NULL) {
        fputs("flint: cannot create compilation arena\n", stderr);
        free(source);
        return 1;
    }

    FlProgram syntax_tree = {0};
    FlParseError parse_error = {0};
    if (!fl_parse_program(source, source_length, arena, &syntax_tree, &parse_error)) {
        print_diagnostic(options->input_path, "E001", parse_error.message, parse_error.span, source);
        fl_ast_arena_destroy(arena);
        free(source);
        return 1;
    }
    FlSemanticError semantic_error = {0};
    if (!fl_analyze_program(&syntax_tree, &semantic_error)) {
        print_diagnostic(options->input_path, "E002", semantic_error.message, semantic_error.span, source);
        fl_ast_arena_destroy(arena);
        free(source);
        return 1;
    }
    if (options->command == COMMAND_CHECK) {
        puts("FLINT check passed");
        fl_ast_arena_destroy(arena);
        free(source);
        return 0;
    }

    FlIrProgram ir = {0};
    char stage_error[256] = {0};
    if (!fl_lower_to_ir(&syntax_tree, arena, &ir, stage_error, sizeof(stage_error))) {
        fprintf(stderr, "error[E003]: %s\n", stage_error);
        fl_ast_arena_destroy(arena);
        free(source);
        return 1;
    }
    fl_optimize_ir(&ir);
    FILE *assembly = tmpfile();
    if (assembly == NULL) {
        perror("flint: temporary assembly file");
        fl_ast_arena_destroy(arena);
        free(source);
        return 1;
    }
    if (!fl_codegen_x86_64(&ir, assembly, stage_error, sizeof(stage_error))) {
        fprintf(stderr, "error[E004]: %s\n", stage_error[0] == '\0' ? "failed to generate assembly" : stage_error);
        fclose(assembly);
        fl_ast_arena_destroy(arena);
        free(source);
        return 1;
    }
    if (fflush(assembly) != 0) {
        fputs("flint: failed to write generated assembly\n", stderr);
        fclose(assembly);
        fl_ast_arena_destroy(arena);
        free(source);
        return 1;
    }
    if (options->command == COMMAND_EMIT_ASM) {
        rewind(assembly);
        int byte;
        while ((byte = fgetc(assembly)) != EOF) fputc(byte, stdout);
        fclose(assembly);
        fl_ast_arena_destroy(arena);
        free(source);
        return ferror(stdout) ? 1 : 0;
    }

    char assembly_path[] = "/tmp/flint-asm-XXXXXX";
    char object_path[] = "/tmp/flint-obj-XXXXXX";
    int assembly_fd = mkstemp(assembly_path);
    int object_fd = mkstemp(object_path);
    if (assembly_fd < 0 || object_fd < 0) {
        perror("flint: create temporary build files");
        if (assembly_fd >= 0) close(assembly_fd);
        if (object_fd >= 0) close(object_fd);
        fclose(assembly);
        fl_ast_arena_destroy(arena);
        free(source);
        return 1;
    }
    FILE *assembly_file = fdopen(assembly_fd, "w");
    rewind(assembly);
    int byte;
    while ((byte = fgetc(assembly)) != EOF) fputc(byte, assembly_file);
    fclose(assembly);
    fclose(assembly_file);
    close(object_fd);

    char *assembler_arguments[] = {"nasm", "-f", "elf64", assembly_path, "-o", object_path, NULL};
    int result = run_process(assembler_arguments);
    unlink(assembly_path);
    if (result != 0) {
        unlink(object_path);
        fl_ast_arena_destroy(arena);
        free(source);
        return result;
    }

    char *allocated_output = NULL;
    const char *output_path = options->output_path;
    if (!options->has_output) {
        allocated_output = default_output_name(options->input_path);
        output_path = allocated_output;
    }
    char *linker_arguments[] = {"gcc", "-no-pie", object_path, "-o", (char *)output_path, NULL};
    result = run_process(linker_arguments);
    unlink(object_path);
    if (result == 0 && options->command == COMMAND_RUN) {
        char executable_path[4096];
        const char *path = output_path;
        if (strchr(output_path, '/') == NULL) {
            snprintf(executable_path, sizeof(executable_path), "./%s", output_path);
            path = executable_path;
        }
        char *execution_arguments[] = {(char *)path, NULL};
        result = run_process(execution_arguments);
        unlink(output_path);
    }
    free(allocated_output);
    fl_ast_arena_destroy(arena);
    free(source);
    return result;
}

int main(int argc, char **argv) {
    Options options = {0};
    if (!parse_options(argc, argv, &options)) {
        print_usage(stderr);
        return 2;
    }
    if (options.command == COMMAND_HELP) {
        print_usage(stdout);
        return 0;
    }
    if (options.command == COMMAND_VERSION) {
        puts("FLINT 0.2.0");
        return 0;
    }
    return compile_source(&options);
}
