#include "linalg.h"
#include "runtime/prims.h"
#include "runtime/session.h"
#include <cblas.h>
#include <lapacke.h>
#include <limits.h>
#include <string.h>

/* One traced Scheme value owns only scalar data. Native kernels use it directly. */
typedef struct {
    scm_header_t header;
    int rows, cols;
    double data[];
} matrix_t;

static int is_matrix(scm_val v) {
    return scm_is_ptr(v) && scm_ptr_type(v) == SCM_TYPE_MATRIX;
}

static matrix_t *as_matrix(scm_val v) {
    if (!is_matrix(v)) scm_runtime_error("expected a matrix");
    return scm_to_ptr(v);
}

static int dimension(scm_val v) {
    if (!scm_is_fixnum(v) || scm_to_fixnum(v) < 0 || scm_to_fixnum(v) > INT_MAX)
        scm_runtime_error("matrix: expected a nonnegative dimension in the BLAS integer range");
    return (int)scm_to_fixnum(v);
}

static matrix_t *new_matrix(int rows, int cols) {
    size_t max_elements = (UINT32_MAX - sizeof(matrix_t)) / sizeof(double);
    if (rows && (size_t)cols > max_elements / (size_t)rows)
        scm_runtime_error("matrix too large");
    size_t bytes = sizeof(matrix_t) + (size_t)rows * cols * sizeof(double);
    matrix_t *m = scm_session_alloc(bytes);
    m->header = (scm_header_t){.type = SCM_TYPE_MATRIX, .size = (uint32_t)bytes};
    m->rows = rows;
    m->cols = cols;
    return m;
}

static size_t index_of(const matrix_t *m, int row, int col) {
    return (size_t)col * m->rows + row;
}

static scm_val make(void *ctx, size_t argc, const scm_val *argv) {
    (void)ctx; (void)argc;
    int rows = dimension(argv[0]), cols = dimension(argv[1]);
    if (!scm_is_vector(argv[2])) scm_runtime_error("matrix: expected a vector of row-order entries");
    scm_vector_t *v = scm_to_ptr(argv[2]);
    if ((uint64_t)rows * cols != v->length)
        scm_runtime_error("matrix: entry count differs from rows times columns");
    matrix_t *m = new_matrix(rows, cols);
    for (size_t i = 0; i < v->length; i++)
        m->data[index_of(m, i / cols, i % cols)] = scm_real_to_double(v->elements[i]);
    return scm_from_ptr(m);
}

static scm_val predicate(void *ctx, size_t argc, const scm_val *argv) {
    (void)ctx; (void)argc;
    return is_matrix(argv[0]) ? SCM_TRUE : SCM_FALSE;
}

static scm_val rows(void *ctx, size_t argc, const scm_val *argv) {
    (void)ctx; (void)argc;
    return scm_from_fixnum(as_matrix(argv[0])->rows);
}

static scm_val cols(void *ctx, size_t argc, const scm_val *argv) {
    (void)ctx; (void)argc;
    return scm_from_fixnum(as_matrix(argv[0])->cols);
}

static scm_val ref(void *ctx, size_t argc, const scm_val *argv) {
    (void)ctx; (void)argc;
    matrix_t *m = as_matrix(argv[0]);
    int row = dimension(argv[1]), col = dimension(argv[2]);
    if (row >= m->rows || col >= m->cols) scm_runtime_error("matrix-ref: index out of bounds");
    return scm_make_flonum(m->data[index_of(m, row, col)]);
}

static scm_val to_vector(void *ctx, size_t argc, const scm_val *argv) {
    (void)ctx; (void)argc;
    matrix_t *m = as_matrix(argv[0]);
    scm_val value = scm_make_vector((size_t)m->rows * m->cols, SCM_VOID);
    scm_vector_t *v = scm_to_ptr(value);
    for (size_t i = 0; i < v->length; i++)
        v->elements[i] = scm_make_flonum(m->data[index_of(m, i / m->cols, i % m->cols)]);
    return value;
}

static scm_val multiply(void *ctx, size_t argc, const scm_val *argv) {
    (void)ctx; (void)argc;
    matrix_t *a = as_matrix(argv[0]), *b = as_matrix(argv[1]);
    if (a->cols != b->rows) scm_runtime_error("matrix*: incompatible dimensions");
    matrix_t *c = new_matrix(a->rows, b->cols);
    /* New managed storage is zeroed, including products with zero inner dimension. */
    if (c->rows && c->cols && a->cols)
        cblas_dgemm(CblasColMajor, CblasNoTrans, CblasNoTrans, c->rows, c->cols, a->cols,
                    1.0, a->data, a->rows, b->data, b->rows, 0.0, c->data, c->rows);
    return scm_from_ptr(c);
}

static scm_val solve(void *ctx, size_t argc, const scm_val *argv) {
    (void)ctx; (void)argc;
    matrix_t *a = as_matrix(argv[0]), *b = as_matrix(argv[1]);
    if (a->rows != a->cols) scm_runtime_error("matrix-solve: coefficient matrix must be square");
    if (b->rows != a->rows) scm_runtime_error("matrix-solve: right-hand side has incompatible rows");
    matrix_t *x = new_matrix(b->rows, b->cols);
    int n = a->rows;
    if (!n) return scm_from_ptr(x);
    size_t factor_bytes = (size_t)n * n * sizeof(double);
    /* Both work arrays share one allocation. The factors end on a double boundary. */
    double *factor = scm_session_alloc(factor_bytes + (size_t)n * sizeof(lapack_int));
    lapack_int *pivot = (lapack_int *)(factor + (size_t)n * n);
    memcpy(factor, a->data, factor_bytes);
    memcpy(x->data, b->data, (size_t)n * b->cols * sizeof(double));
    lapack_int info = LAPACKE_dgesv(LAPACK_COL_MAJOR, n, b->cols, factor, n, pivot, x->data, n);
    scm_session_free(factor);
    if (info > 0) scm_runtime_error("matrix-solve: singular coefficient matrix");
    if (info < 0) scm_runtime_error("matrix-solve: LAPACKE_dgesv returned %lld", (long long)info);
    return scm_from_ptr(x);
}

int pscm_linalg_register(pscm_vm *vm, pscm_error *error) {
    static const struct { const char *name; size_t arity; pscm_native_fn fn; } bindings[] = {
        {"%linalg-matrix", 3, make}, {"%linalg-matrix?", 1, predicate},
        {"%linalg-rows", 1, rows}, {"%linalg-cols", 1, cols}, {"%linalg-ref", 3, ref},
        {"%linalg-vector", 1, to_vector}, {"%linalg-multiply", 2, multiply}, {"%linalg-solve", 2, solve}
    };
    for (size_t i = 0; i < sizeof(bindings) / sizeof(*bindings); i++)
        if (!pscm_register(vm, bindings[i].name, bindings[i].arity, bindings[i].arity,
                           bindings[i].fn, NULL, error)) return 0;
    static const char declaration[] =
#include "linalg-declaration.inc"
        ;
    return pscm_eval(vm, "<plague linalg>", declaration, NULL, error) == PSCM_OK;
}
