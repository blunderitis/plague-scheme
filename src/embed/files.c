#include "files.h"
#include "runtime/prims.h"
#include <stdlib.h>
#include <string.h>

source_status pscm_read_source(FILE *stream, char *buffer) {
    size_t size = fread(buffer, 1, SOURCE_LIMIT + 1, stream);
    if (ferror(stream)) return SOURCE_IO_ERROR;
    if (size > SOURCE_LIMIT || memchr(buffer, 0, size)) return SOURCE_INVALID;
    buffer[size] = 0;
    return SOURCE_OK;
}

source_status pscm_read_path(const char *path, char *buffer) {
    FILE *stream = fopen(path, "rb");
    if (!stream) return SOURCE_OPEN_ERROR;
    source_status status = pscm_read_source(stream, buffer);
    if (fclose(stream)) return SOURCE_IO_ERROR;
    return status;
}

int pscm_load_relative(void *context, const char *from, const char *path,
                         const char **filename, const char **source) {
    file_resolver_t *files = context;
    size_t dir = 0;
    for (size_t i = 0; from[i]; i++) {
        if (from[i] == '/'
#ifdef _WIN32
            || from[i] == '\\'
#endif
            ) dir = i + 1;
    }
    if (*path == '/'
#ifdef _WIN32
        || *path == '\\' || (*path && path[1] == ':')
#endif
        ) dir = 0;
    size_t n = strlen(path) + 1;
    if (dir > SIZE_MAX - n) return 0;
    char *full = malloc(dir + n);
    if (!full) return 0;
    memcpy(full, from, dir);
    memcpy(full + dir, path, n);
    if (pscm_read_path(full, files->source) != SOURCE_OK) { free(full); return 0; }
    free(files->filename);
    files->filename = full;
    *filename = full;
    *source = files->source;
    return 1;
}

int pscm_load_library_file(void *context, const char *from, scm_val name,
                             const char **filename, const char **source) {
    // Map each name component to one directory or basename.
    /* pscm_load_relative copies the path before reading into this buffer. */
    file_resolver_t *files = context;
    char *path = files->source;
    size_t used = 0;
    for (; scm_is_pair(name); name = scm_cdr(name)) {
        scm_val part = scm_car(name);
        const char *text;
        char number[32];
        if (scm_is_fixnum(part)) {
            snprintf(number, sizeof(number), "%lld", (long long)scm_to_fixnum(part));
            text = number;
        } else if (scm_is_bigint(part)) {
            scm_string_t *s = scm_to_ptr(scm_number_to_string(part));
            text = s->data;
        } else if (scm_is_symbol(part)) {
            scm_symbol_t *symbol = scm_to_ptr(part);
            if (memchr(symbol->name, 0, symbol->length)) return 0;
            text = symbol->name;
        } else return 0;
        size_t n = strlen(text);
        if (!n || !strcmp(text, ".") || !strcmp(text, "..") || strpbrk(text, "/\\:") ||
            n > SOURCE_LIMIT || used + n + 5 > SOURCE_LIMIT) return 0;
        if (used) path[used++] = '/';
        memcpy(path + used, text, n);
        used += n;
    }
    memcpy(path + used, ".sld", 5);
    return pscm_load_relative(context, from, path, filename, source);
}
