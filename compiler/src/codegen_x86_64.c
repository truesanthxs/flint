#include "codegen.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef struct { const char *text; unsigned label; } StringEntry;

static void function_symbol(const char *name, char *output, size_t capacity) {
    if (strcmp(name, "main") == 0) snprintf(output, capacity, "main");
    else snprintf(output, capacity, "fl_fn_%s", name);
}

static int string_label(StringEntry *strings, size_t *count, const char *text) {
    for (size_t i = 0; i < *count; ++i)
        if (strcmp(strings[i].text, text) == 0) return (int)strings[i].label;
    unsigned label = (unsigned)*count;
    strings[*count] = (StringEntry){text, label};
    (*count)++;
    return (int)label;
}

static const char *label_name(unsigned label, char *buffer, size_t capacity) {
    snprintf(buffer, capacity, ".Lflint_%u", label);
    return buffer;
}

static void emit_stack_alignment(FILE *output, size_t depth, const char *call) {
    if ((depth & 1U) != 0) fprintf(output, "    sub rsp, 8\n");
    fprintf(output, "    call %s\n", call);
    if ((depth & 1U) != 0) fprintf(output, "    add rsp, 8\n");
}

static bool emit_function(const FlIrFunction *function, FILE *output,
                          StringEntry *strings, size_t *string_count,
                          char *error, size_t error_capacity) {
    static const char *const argument_registers[] = {"rdi", "rsi", "rdx", "rcx", "r8", "r9"};
    if (function->parameter_count > sizeof(argument_registers) / sizeof(argument_registers[0])) {
        snprintf(error, error_capacity, "x86-64 backend supports up to six function parameters");
        return false;
    }
    char symbol[256];
    function_symbol(function->name, symbol, sizeof(symbol));
    fprintf(output, "global %s\n%s:\n    push rbp\n    mov rbp, rsp\n", symbol, symbol);
    size_t frame_size = function->local_count * 8;
    if ((frame_size & 15U) != 0) frame_size += 8;
    if (frame_size != 0) fprintf(output, "    sub rsp, %zu\n", frame_size);
    for (size_t i = 0; i < function->parameter_count; ++i) {
        if (function->parameter_types[i] == FL_TYPE_I32) {
            fprintf(output, "    movsxd rax, %s\n    mov [rbp-%zu], rax\n",
                    i == 0 ? "edi" : i == 1 ? "esi" : i == 2 ? "edx" :
                    i == 3 ? "ecx" : i == 4 ? "r8d" : "r9d", (i + 1) * 8);
        } else if (function->parameter_types[i] == FL_TYPE_BOOL) {
            fprintf(output, "    test %s, %s\n    setne al\n    movzx rax, al\n    mov [rbp-%zu], rax\n",
                    argument_registers[i], argument_registers[i], (i + 1) * 8);
        } else {
            fprintf(output, "    mov [rbp-%zu], %s\n", (i + 1) * 8, argument_registers[i]);
        }
    }

    size_t stack_depth = 0;
    for (const FlIrInstruction *instruction = function->first;
         instruction != NULL; instruction = instruction->next) {
        char target[64];
        switch (instruction->opcode) {
            case FL_IR_PUSH_INTEGER:
                fprintf(output, "    mov rax, %lld\n    push rax\n", instruction->integer);
                stack_depth++;
                break;
            case FL_IR_PUSH_BOOLEAN:
                fprintf(output, "    mov rax, %lld\n    push rax\n", instruction->integer);
                stack_depth++;
                break;
            case FL_IR_PUSH_STRING: {
                int id = string_label(strings, string_count, instruction->text);
                fprintf(output, "    lea rax, [rel flint_str%d]\n    push rax\n", id);
                stack_depth++;
                break;
            }
            case FL_IR_LOAD_LOCAL:
                fprintf(output, "    mov rax, [rbp-%zu]\n    push rax\n", (instruction->slot + 1) * 8);
                stack_depth++;
                break;
            case FL_IR_STORE_LOCAL:
                if (stack_depth == 0) { snprintf(error, error_capacity, "invalid IR stack underflow at local store"); return false; }
                fprintf(output, "    pop rax\n");
                if (instruction->type == FL_TYPE_I32) fprintf(output, "    movsxd rax, eax\n");
                if (instruction->type == FL_TYPE_BOOL) fprintf(output, "    test rax, rax\n    setne al\n    movzx rax, al\n");
                fprintf(output, "    mov [rbp-%zu], rax\n", (instruction->slot + 1) * 8);
                stack_depth--;
                break;
            case FL_IR_DROP:
                if (stack_depth == 0) { snprintf(error, error_capacity, "invalid IR stack underflow at discard"); return false; }
                fprintf(output, "    add rsp, 8\n"); stack_depth--; break;
            case FL_IR_NEGATE:
            case FL_IR_NOT:
                if (stack_depth == 0) { snprintf(error, error_capacity, "invalid IR stack underflow at unary operation"); return false; }
                fprintf(output, "    pop rax\n"); stack_depth--;
                if (instruction->opcode == FL_IR_NEGATE) {
                    if (instruction->type == FL_TYPE_I32)
                        fprintf(output, "    neg eax\n    movsxd rax, eax\n");
                    else fprintf(output, "    neg rax\n");
                }
                else fprintf(output, "    test rax, rax\n    sete al\n    movzx rax, al\n");
                fprintf(output, "    push rax\n"); stack_depth++; break;
            case FL_IR_ADD: case FL_IR_SUBTRACT: case FL_IR_MULTIPLY:
            case FL_IR_DIVIDE: case FL_IR_MODULO:
            case FL_IR_EQUAL: case FL_IR_NOT_EQUAL: case FL_IR_LESS:
            case FL_IR_LESS_EQUAL: case FL_IR_GREATER: case FL_IR_GREATER_EQUAL:
            case FL_IR_AND: case FL_IR_OR:
                if (stack_depth < 2) { snprintf(error, error_capacity, "invalid IR stack underflow at binary operation"); return false; }
                fprintf(output, "    pop rcx\n    pop rax\n"); stack_depth -= 2;
                bool is_i32 = instruction->type == FL_TYPE_I32;
                const char *accumulator = is_i32 ? "eax" : "rax";
                const char *right_register = is_i32 ? "ecx" : "rcx";
                switch (instruction->opcode) {
                    case FL_IR_ADD: fprintf(output, "    add %s, %s\n", accumulator, right_register); break;
                    case FL_IR_SUBTRACT: fprintf(output, "    sub %s, %s\n", accumulator, right_register); break;
                    case FL_IR_MULTIPLY: fprintf(output, "    imul %s, %s\n", accumulator, right_register); break;
                    case FL_IR_DIVIDE: case FL_IR_MODULO:
                        if (is_i32) {
                            fprintf(output, "    cdq\n    idiv ebx\n");
                            if (instruction->opcode == FL_IR_MODULO) fprintf(output, "    mov eax, edx\n");
                        } else {
                            fprintf(output, "    cqo\n    idiv rbx\n");
                            if (instruction->opcode == FL_IR_MODULO) fprintf(output, "    mov rax, rdx\n");
                        }
                        break;
                    case FL_IR_AND: fprintf(output, "    and rax, rbx\n"); break;
                    case FL_IR_OR: fprintf(output, "    or rax, rbx\n"); break;
                    default: {
                        const char *condition = instruction->opcode == FL_IR_EQUAL ? "e" :
                            instruction->opcode == FL_IR_NOT_EQUAL ? "ne" :
                            instruction->opcode == FL_IR_LESS ? "l" :
                            instruction->opcode == FL_IR_LESS_EQUAL ? "le" :
                            instruction->opcode == FL_IR_GREATER ? "g" : "ge";
                        fprintf(output, "    cmp %s, %s\n    set%s al\n    movzx rax, al\n", accumulator, right_register, condition);
                        break;
                    }
                }
                if (is_i32 && instruction->opcode != FL_IR_EQUAL && instruction->opcode != FL_IR_NOT_EQUAL &&
                    instruction->opcode != FL_IR_LESS && instruction->opcode != FL_IR_LESS_EQUAL &&
                    instruction->opcode != FL_IR_GREATER && instruction->opcode != FL_IR_GREATER_EQUAL)
                    fprintf(output, "    movsxd rax, eax\n");
                fprintf(output, "    push rax\n"); stack_depth++; break;
            case FL_IR_CALL: {
                if (instruction->count > 6 || stack_depth < instruction->count) {
                    snprintf(error, error_capacity, "invalid or unsupported call argument count"); return false;
                }
                for (size_t i = instruction->count; i > 0; --i) {
                    fprintf(output, "    pop %s\n", argument_registers[i - 1]);
                    stack_depth--;
                }
                char callee[256];
                function_symbol(instruction->text, callee, sizeof(callee));
                emit_stack_alignment(output, stack_depth, callee);
                if (instruction->type != FL_TYPE_VOID) {
                    fprintf(output, "    push rax\n"); stack_depth++;
                }
                break;
            }
            case FL_IR_PRINT:
                if (stack_depth == 0) { snprintf(error, error_capacity, "invalid IR stack underflow at print"); return false; }
                fprintf(output, "    pop rsi\n"); stack_depth--;
                if (instruction->type == FL_TYPE_STRING) fprintf(output, "    lea rdi, [rel flint_string_format]\n");
                else if (instruction->type == FL_TYPE_BOOL) {
                    unsigned skip = 60000U + (unsigned)instruction->span.offset;
                    fprintf(output, "    test rsi, rsi\n    jz .Lflint_bool_%u\n    lea rsi, [rel flint_true]\n    jmp .Lflint_bool_done_%u\n.Lflint_bool_%u:\n    lea rsi, [rel flint_false]\n.Lflint_bool_done_%u:\n    lea rdi, [rel flint_string_format]\n", skip, skip, skip, skip);
                } else fprintf(output, "    lea rdi, [rel flint_integer_format]\n");
                fprintf(output, "    xor eax, eax\n");
                emit_stack_alignment(output, stack_depth, "printf wrt ..plt");
                break;
            case FL_IR_LABEL:
                fprintf(output, "%s:\n", label_name(instruction->label, target, sizeof(target)));
                break;
            case FL_IR_JUMP:
                fprintf(output, "    jmp %s\n", label_name(instruction->label, target, sizeof(target)));
                break;
            case FL_IR_JUMP_IF_ZERO:
                if (stack_depth == 0) { snprintf(error, error_capacity, "invalid IR stack underflow at branch"); return false; }
                fprintf(output, "    pop rax\n    test rax, rax\n    jz %s\n", label_name(instruction->label, target, sizeof(target)));
                stack_depth--; break;
            case FL_IR_RETURN:
                if (instruction->type != FL_TYPE_VOID && stack_depth > 0) {
                    fprintf(output, "    pop rax\n"); stack_depth--;
                } else if (instruction->type == FL_TYPE_VOID) {
                    fprintf(output, "    xor eax, eax\n");
                }
                fprintf(output, "    leave\n    ret\n");
                break;
        }
    }
    return true;
}

bool fl_codegen_x86_64(const FlIrProgram *program, FILE *output,
                       char *error, size_t error_capacity) {
    StringEntry strings[1024];
    size_t string_count = 0;
    error[0] = '\0';
    fprintf(output, "default rel\nextern printf\nsection .text\n");
    for (const FlIrFunction *function = program->functions; function != NULL; function = function->next) {
        if (!emit_function(function, output, strings, &string_count, error, error_capacity)) return false;
    }
    fprintf(output, "section .rodata\nflint_integer_format: db 37, 108, 100, 10, 0\nflint_string_format: db 37, 115, 10, 0\nflint_true: db 116, 114, 117, 101, 0\nflint_false: db 102, 97, 108, 115, 101, 0\n");
    for (size_t i = 0; i < string_count; ++i) {
        fprintf(output, "flint_str%u: db ", strings[i].label);
        size_t length = strlen(strings[i].text);
        for (size_t j = 0; j < length; ++j)
            fprintf(output, "%s%u", j == 0 ? "" : ", ", (unsigned char)strings[i].text[j]);
        if (length != 0) fputs(", ", output);
        fputs("0\n", output);
    }
    return ferror(output) == 0;
}
