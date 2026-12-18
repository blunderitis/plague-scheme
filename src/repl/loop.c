#include "loop.h"
#include <errno.h>
#include <stdlib.h>
#include "runtime/prims.h"
#include <string.h>
#ifdef _WIN32
#include <io.h>
#define process_environment _environ
#define interactive_input() _isatty(_fileno(stdin))
#else
#include <unistd.h>
extern char **environ;
#define process_environment environ
#define interactive_input() isatty(STDIN_FILENO)
#endif

pscm_vm *pscm_cli_create(const char *const *argv, file_resolver_t *files, pscm_error *error) {
    return pscm_cli_create_with_ports(argv, files, stdin, stdout, stderr, error);
}

pscm_vm *pscm_cli_create_with_ports(const char *const *argv, file_resolver_t *files, FILE *input,
                                    FILE *output, FILE *diagnostics, pscm_error *error) {
    pscm_vm *vm = pscm_vm_create_with_ports(input, output, diagnostics, error);
    if (!vm || !pscm_vm_set_process_context(vm, argv, (const char *const *)process_environment, error)) {
        fprintf(stderr, "%s\n", error->message);
        pscm_vm_destroy(vm);
        return NULL;
    }
    pscm_vm_set_gc_interval(vm, 1024 * 1024);
    pscm_vm_set_include_resolver(vm, pscm_load_relative, files);
    pscm_vm_set_library_resolver(vm, pscm_load_library_file, files);
    return vm;
}

int pscm_cli_finish(pscm_vm *vm, file_resolver_t *files, pscm_status status, const pscm_error *error) {
    int code = 1;
    if (status == PSCM_OK) code = 0;
    else if (status == PSCM_EXIT || status == PSCM_EMERGENCY_EXIT) {
        scm_val value = error->exit_value;
        if (value == SCM_TRUE) code = 0;
        else if (scm_is_fixnum(value) && scm_to_fixnum(value) >= 0 && scm_to_fixnum(value) <= 255)
            code = (int)scm_to_fixnum(value);
    } else {
        fprintf(stderr, "%s\n", error->message);
    }
    free(files->filename);
    pscm_vm_destroy(vm);
    return code;
}

void pscm_print_results(FILE *output, scm_val value) {
    size_t count = scm_values_count(value);
    for (size_t i = 0; i < count; i++) {
        scm_val item;
        scm_values_ref(value, i, &item);
        if (item != SCM_VOID) {
            pscm_write_value(output, item);
            fputc('\n', output);
        }
    }
}

static pscm_status repl_loop(pscm_vm *vm, char *buffer, pscm_error *error) {
    size_t size = 0;
    int tty = interactive_input();
    for (;;) {
        if (tty) { fputs(size ? "... " : "> ", stdout); fflush(stdout); }
        /* Count bytes explicitly so a NUL cannot hide the rest of a submission. */
        int byte;
        while ((byte = fgetc(stdin)) != EOF) {
            if (!byte || size == SOURCE_LIMIT) {
                snprintf(error->message, sizeof(error->message), "<stdin>: %s",
                         !byte ? "NUL in Scheme source" : "source exceeds 64 KiB");
                return PSCM_ERROR;
            }
            buffer[size++] = (char)byte;
            if (byte == '\n') break;
        }
        if (ferror(stdin)) {
            snprintf(error->message, sizeof(error->message), "<stdin>: read failed");
            return PSCM_ERROR;
        }
        if (!size) return PSCM_OK;
        buffer[size] = 0;
        scm_val value;
        pscm_status status = pscm_eval(vm, "<stdin>", buffer, &value, error);
        if (status == PSCM_INCOMPLETE) {
            if (byte == EOF) return PSCM_INCOMPLETE;
            continue;
        }
        if (status == PSCM_EXIT || status == PSCM_EMERGENCY_EXIT) return status;
        if (status == PSCM_ERROR) fprintf(stderr, "%s\n", error->message);
        else pscm_print_results(stdout, value);
        fflush(stdout);
        pscm_vm_collect(vm);
        size = 0;
    }
}

pscm_status pscm_cli_run(pscm_vm *vm, const char *path, int interactive, pscm_error *error) {
    char *buffer = malloc(SOURCE_LIMIT + 1);
    if (!buffer) {
        snprintf(error->message, sizeof(error->message), "Out of memory");
        return PSCM_ERROR;
    }
    pscm_status status = PSCM_OK;
    if (path) {
        source_status read = pscm_read_path(path, buffer);
        if (read == SOURCE_OK) {
            status = (interactive ? pscm_eval : pscm_eval_program)(vm, path, buffer, NULL, error);
        } else {
            const char *reason = read == SOURCE_OPEN_ERROR ? strerror(errno)
                                                          : "unreadable, oversized or non-text Scheme source";
            snprintf(error->message, sizeof(error->message), "%s: %s", path, reason);
            status = PSCM_ERROR;
        }
    }
    if (status == PSCM_OK && interactive) status = repl_loop(vm, buffer, error);
    free(buffer);
    return status;
}
