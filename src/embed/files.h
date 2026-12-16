#ifndef PSCM_FILES_H
#define PSCM_FILES_H
#include "eval.h"
#include "compiler/read.h"

typedef enum { SOURCE_OK, SOURCE_OPEN_ERROR, SOURCE_IO_ERROR, SOURCE_INVALID } source_status;

typedef struct {
    char *filename;
    char source[SOURCE_LIMIT + 1];
} file_resolver_t;

/* The buffer must have room for SOURCE_LIMIT bytes and a terminator. */
source_status pscm_read_source(FILE *stream, char *buffer);
source_status pscm_read_path(const char *path, char *buffer);
int pscm_load_relative(void *context, const char *from, const char *path,
                       const char **filename, const char **source);
int pscm_load_library_file(void *context, const char *from, scm_val name,
                           const char **filename, const char **source);
#endif
