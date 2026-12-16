#include "control.h"
#include "lexer.h"
#include "parser.h"
#include "macros.h"
#include "memory.h"
#include "codegen.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Compiler inputs can exceed the evaluator's per-submission limit. */
static char *read_file(const char *path) {
    FILE *file = fopen(path, "rb");
    if (!file) {
        perror(path);
        return NULL;
    }
    char *source = NULL;
    size_t used = 0, capacity = 0;
    int invalid = 0;
    do {
        source = compiler_reserve(source, &capacity, used, 8192, 1);
        size_t n = fread(source + used, 1, capacity - used - 1, file);
        invalid = ferror(file) || memchr(source + used, 0, n);
        used += n;
    } while (!invalid && !feof(file));
    if (fclose(file) || invalid) {
        fprintf(stderr, "%s: unreadable or non-text Scheme source\n", path);
        free(source);
        return NULL;
    }
    source[used] = 0;
    return source;
}

static void print_usage(const char *prog) {
    fprintf(stderr, "Usage: %s [options] <input.scm>\n", prog);
    fprintf(stderr, "Options:\n");
    fprintf(stderr, "  -o <file>    Output file (default: stdout)\n");
    fprintf(stderr, "  -L <dir>     Add library search path\n");
    fprintf(stderr, "  --host       Generate pscm_compiled_main for a native host instead of main\n");
    fprintf(stderr, "  --repl       Start an evaluator REPL after compiled initialization\n");
    fprintf(stderr, "  --list-imports List imported names after expansion\n");
    fprintf(stderr, "  -t           Tokenize only (debug)\n");
    fprintf(stderr, "  -p           Parse only (debug)\n");
    fprintf(stderr, "  -h           Show this help\n");
}

static int tokenize(const char *source) {
    lexer_t lex;
    lexer_init(&lex, source);

    token_t tok;
    do {
        tok = lexer_next(&lex);
        printf("%d:%d %s", tok.line, tok.column, token_type_name(tok.type));
        if (tok.type == TOK_SYMBOL || tok.type == TOK_STRING || tok.type == TOK_NUMBER_TEXT) {
            fputs(" \"", stdout);
            fwrite(tok.start, 1, tok.length, stdout);
            putchar('"');
        } else if (tok.type == TOK_NUMBER) {
            if (tok.is_float) {
                printf(" %g", tok.value.flonum);
            } else if (tok.is_rational) {
                printf(" %lld/%lld", (long long)tok.value.rational.numerator,
                       (long long)tok.value.rational.denominator);
            } else {
                printf(" %lld", (long long)tok.value.integer);
            }
        } else if (tok.type == TOK_BOOLEAN) {
            printf(" %s", tok.value.boolean ? "#t" : "#f");
        } else if (tok.type == TOK_ERROR) {
            printf(" %s", tok.start);
        }
        printf("\n");
    } while (tok.type != TOK_EOF && tok.type != TOK_ERROR);

    return tok.type == TOK_ERROR;
}

static int compile(const char *input_file, const char *output_file, char **paths, size_t path_count,
                   ast_node_t **exprs, size_t count, int list_imports, int interactive, int hosted) {
    macro_env_t *env = macro_env_create(input_file);
    compiler_modules_t *modules = compiler_modules_create(env, input_file, paths, path_count);
    char *error = NULL;
    size_t expanded_count = 0;
    ast_node_t **expanded = compiler_expand_program(modules, exprs, count, &expanded_count, &error);
    int status = 1;
    if (error) {
        fprintf(stderr, "Error: %s\n", error);
        goto done;
    }
    FILE *out = output_file ? fopen(output_file, "w") : stdout;
    if (!out) {
        perror(output_file);
        goto done;
    }
    status = 0;
    if (list_imports) {
        macro_print_imports(env, out);
    } else {
        codegen_t cg = {0};
        expanded = lower_control(env, expanded, &expanded_count);
        codegen_init(&cg, out, input_file);
        cg.hosted = hosted;
        cg.repl_scope = interactive ? env : NULL;
        cg.modules = compiler_module_images(modules);
        codegen_emit_program(&cg, expanded, expanded_count);
        codegen_destroy(&cg);
        if (cg.had_error) {
            fprintf(stderr, "Error: %s\n", cg.error_message);
            status = 1;
        }
    }
    if (output_file) {
        int failed = ferror(out);
        if (fclose(out) || failed) {
            fprintf(stderr, "%s: write failed\n", output_file);
            status = 1;
        }
    }
done:
    free(error);
    free(expanded); /* The source and macro environment own the nodes. */
    compiler_modules_destroy(modules);
    macro_env_free(env);
    return status;
}

int main(int argc, char **argv) {
    const char *input_file = NULL;
    const char *output_file = NULL;
    int tokenize_only = 0;
    int interactive = 0;
    int hosted = 0;
    int list_imports = 0;
    int parse_only = 0;
    char **lib_paths = NULL;
    size_t num_lib_paths = 0, path_capacity = 0;
    char *source = NULL;
    ast_node_t **exprs = NULL;
    size_t count = 0, capacity = 0;
    int status = 1;

    // Parse arguments
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-o") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "Missing argument for -o\n");
                goto done;
            }
            output_file = argv[++i];
        } else if (strcmp(argv[i], "-L") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "Missing argument for -L\n");
                goto done;
            }
            lib_paths = compiler_reserve(lib_paths, &path_capacity, num_lib_paths, 1, sizeof(*lib_paths));
            lib_paths[num_lib_paths++] = argv[++i];
        } else if (strcmp(argv[i], "--host") == 0) {
            hosted = 1;
        } else if (strcmp(argv[i], "--repl") == 0) {
            interactive = 1;
        } else if (strcmp(argv[i], "--list-imports") == 0) {
            list_imports = 1;
        } else if (strcmp(argv[i], "-t") == 0) {
            tokenize_only = 1;
        } else if (strcmp(argv[i], "-p") == 0) {
            parse_only = 1;
        } else if (strcmp(argv[i], "-h") == 0) {
            print_usage(argv[0]);
            status = 0;
            goto done;
        } else if (argv[i][0] == '-') {
            fprintf(stderr, "Unknown option: %s\n", argv[i]);
            goto done;
        } else {
            input_file = argv[i];
        }
    }

    if (!input_file) {
        print_usage(argv[0]);
        goto done;
    }

    source = read_file(input_file);
    if (!source) goto done;
    if (tokenize_only) {
        status = tokenize(source);
        goto done;
    }

    parser_t parser;
    parser_init(&parser, source, input_file);
    while (!parser.had_error) {
        ast_node_t *expr = parser_parse(&parser);
        if (!expr) break;
        exprs = compiler_reserve(exprs, &capacity, count, 1, sizeof(*exprs));
        exprs[count++] = expr;
    }
    if (parser.had_error) {
        fprintf(stderr, "%s\n", parser.error_message);
    } else if (parse_only) {
        for (size_t i = 0; i < count; i++) ast_print(exprs[i]);
        status = 0;
    } else {
        status = compile(input_file, output_file, lib_paths, num_lib_paths, exprs, count,
                         list_imports, interactive, hosted);
    }
done:
    for (size_t i = 0; i < count; i++) ast_free(exprs[i]);
    free(exprs);
    free(source);
    free(lib_paths);
    if (fflush(stdout) || ferror(stdout)) {
        fputs("stdout: write failed\n", stderr);
        status = 1;
    }
    return status;
}
