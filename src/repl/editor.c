/* Length-delimited requests for clients with a persistent interaction environment.
 * The program's standard ports never read or write the protocol streams. */
#include "loop.h"
#include "runtime/prims.h"
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#include <windows.h>
#endif

enum { PATH_LIMIT = 32768, OUTPUT_LIMIT = 1024 * 1024 };

static FILE *scratch_stream(void) {
#ifdef _WIN32
    /* tmpfile can require write access to the root of the drive on Windows. */
    wchar_t dir[MAX_PATH + 1], name[MAX_PATH + 1];
    DWORD length = GetTempPathW(MAX_PATH + 1, dir);
    if (!length || length > MAX_PATH || !GetTempFileNameW(dir, L"psc", 0, name)) return NULL;
    FILE *stream = _wfopen(name, L"w+bD");
    if (!stream) DeleteFileW(name);
    return stream;
#else
    return tmpfile();
#endif
}

static int read_size(size_t *size, size_t limit, int separator) {
    *size = 0;
    int c = fgetc(stdin);
    if (c < '0' || c > '9') return 0;
    do {
        unsigned digit = (unsigned)(c - '0');
        if (*size > (limit - digit) / 10) return 0;
        *size = *size * 10 + digit;
        c = fgetc(stdin);
    } while (c >= '0' && c <= '9');
    return c == separator;
}

static int output_full(void *context) {
    long pos = ftell(context);
    return pos < 0 || pos > OUTPUT_LIMIT;
}

static int respond(FILE *stream, const char *status, const char *diagnostic) {
    if (fflush(stream)) return 0;
    long remaining = ftell(stream);
    if (remaining < 0) return 0;
    if (remaining > OUTPUT_LIMIT) {
        remaining = OUTPUT_LIMIT;
        status = "error";
        diagnostic = "Output truncated at 1 MiB";
    }
    rewind(stream);
    if (printf("%s %ld %zu\n", status, remaining, strlen(diagnostic)) < 0) return 0;
    while (remaining > 0) {
        char block[4096];
        size_t count = remaining < (long)sizeof(block) ? (size_t)remaining : sizeof(block);
        if (fread(block, 1, count, stream) != count || fwrite(block, 1, count, stdout) != count) return 0;
        remaining -= (long)count;
    }
    rewind(stream);
    return fputs(diagnostic, stdout) >= 0 && !fflush(stdout);
}

static int serve(pscm_vm *vm, FILE *out, char *filename, char *source) {
    if (puts("PSCM1") < 0 || fflush(stdout)) return 1;
    for (;;) {
        int kind = fgetc(stdin);
        if (kind == EOF) return ferror(stdin) ? 1 : 0;
        size_t path_len, source_len;
        if ((kind != 'E' && kind != 'P') || fgetc(stdin) != ' ' ||
            !read_size(&path_len, PATH_LIMIT, ' ') || !path_len ||
            !read_size(&source_len, PSCM_EVAL_SOURCE_LIMIT, '\n') ||
            fread(filename, 1, path_len, stdin) != path_len ||
            fread(source, 1, source_len, stdin) != source_len ||
            memchr(filename, 0, path_len) || memchr(source, 0, source_len)) return 1;
        filename[path_len] = 0;
        source[source_len] = 0;

        scm_val value = SCM_VOID;
        pscm_error error = {0};
        pscm_status status = kind == 'E' ? pscm_eval(vm, filename, source, &value, &error)
                                         : pscm_eval_program(vm, filename, source, &value, &error);
        if (status == PSCM_EXIT || status == PSCM_EMERGENCY_EXIT) {
            int ok = error.exit_value == SCM_TRUE || (scm_is_fixnum(error.exit_value) && !scm_to_fixnum(error.exit_value));
            return respond(out, "exit", ok ? "" : "Program exited unsuccessfully") ? 0 : 1;
        }
        if (status == PSCM_OK && kind == 'E') pscm_print_results(out, value);
        const char *label = status == PSCM_OK ? "ok" : status == PSCM_INCOMPLETE ? "incomplete" : "error";
        if (!respond(out, label, status == PSCM_OK ? "" : error.message)) return 1;
        pscm_vm_collect(vm);
    }
}

int pscm_editor(const char *const *argv, unsigned steps) {
#ifdef _WIN32
    _setmode(_fileno(stdin), _O_BINARY);
    _setmode(_fileno(stdout), _O_BINARY);
    FILE *input = fopen("NUL", "rb");
#else
    FILE *input = fopen("/dev/null", "rb");
#endif
    FILE *out = scratch_stream();
    file_resolver_t files = {0};
    pscm_error error = {0};
    int code = 1;
    char *filename = malloc(PATH_LIMIT + 1);
    char *source = malloc(PSCM_EVAL_SOURCE_LIMIT + 1);
    if (out && input && filename && source) {
        pscm_vm *vm = pscm_cli_create_with_ports(argv, &files, input, out, out, &error);
        if (vm) {
            pscm_vm_set_budget(vm, steps);
            pscm_vm_set_interrupt(vm, output_full, out);
            code = serve(vm, out, filename, source);
            pscm_vm_destroy(vm);
        }
    }
    free(files.filename);
    free(filename);
    free(source);
    if (input) fclose(input);
    if (out) fclose(out);
    return code;
}
