# Dense linear algebra

Enable `PSCM_ENABLE_LINALG` to build the optional `(plague linalg)` library. It uses
CBLAS for double-precision matrix multiplication and LAPACKE for LU factorization
with partial pivoting and solution of square systems. Install matching development
headers and libraries for both C interfaces. Netlib CBLAS and LAPACKE work together.
An OpenBLAS build providing both interfaces also supplies the required symbols.
Pass `-DCMAKE_PREFIX_PATH=/path/to/prefix` for a non-system installation.

```sh
cmake -S . -B build/linalg -DPSCM_ENABLE_LINALG=ON
cmake --build build/linalg
ctest --test-dir build/linalg -R linalg --output-on-failure
./build/linalg/pscm-repl
```

With a multi-configuration generator, select the same configuration for the
build, tests and executable.

```scheme
(import (scheme base) (plague linalg))
(define a (matrix 2 2 '#(0 2   1 3)))
(define b (matrix 2 1 '#(4 7)))
(define x (matrix-solve a b))
(matrix->vector x)              ; #(1.0 2.0)
(matrix->vector (matrix* a x))  ; #(4.0 7.0)
```

| Procedure | Result |
| --- | --- |
| `(matrix rows cols entries)` | A new matrix from a flat vector of real numbers in row order. The constructor copies and converts the entries to doubles. |
| `(matrix? value)` | Whether the value is a matrix. |
| `(matrix-rows m)`, `(matrix-cols m)` | The dimensions as exact integers. |
| `(matrix-ref m row col)` | The inexact real at the zero-based indices. |
| `(matrix->vector m)` | A fresh flat vector in row order. |
| `(matrix* a b)` | A fresh matrix containing the product. The inner dimensions must match. |
| `(matrix-solve a b)` | A fresh solution X to AX = B. A must be square. Each column of B is one right-hand side. A singular A raises an error. |

Matrices are immutable. Internally each matrix owns a contiguous column-major
array in the VM heap. Multiplication reads the two arrays directly. Solving
copies the coefficients and right-hand sides before LAPACK overwrites them.
Dimensions admit zero, must fit a nonnegative C `int`, and the storage must fit
the VM heap. A product with zero inner dimension contains zeros.

## Embedding and compiling

For an embedded evaluator, link `plague_scheme_linalg`, include
`linalg/linalg.h`, and call `pscm_linalg_register(vm, &error)` once after creating
the VM. A zero return signals a setup error. Registration provides the library
declaration in memory, including for hosts that supply their own file resolver.
The enabled `pscm-eval` and `pscm-repl` drivers register it at startup.

For a compiled executable, use the CMake helper in the consuming project. This
example assumes a sibling plague-scheme checkout and a local `solve.scm` file.

```cmake
cmake_minimum_required(VERSION 3.20)
project(Solve LANGUAGES C)
set(PSCM_ENABLE_LINALG ON)
set(PSCM_BUILD_COMPILER ON)
add_subdirectory(../plague-scheme plague-scheme)
add_plague_linalg_program(solve solve.scm)
```

The helper compiles the program with `pscm --host -L <plague-scheme>/lib`
and links a host entry point and the numerical binding. Pass any additional
imported Scheme source files after the program path as build dependencies.
To supply your own host,
use the same compiler flags and call `pscm_linalg_register` from your
`pscm_compiled_main` initialization callback. Both paths use the same matrix type
and numerical routines.

## Graphical examples

Linalg Lab uses `matrix-solve` for truss forces, a four-point image projection,
a thin-plate spline map and a periodic spline racetrack. Clone the examples
repository beside Plague Scheme to build the four scenes. The Rust counterpart
uses the same numerical libraries and has a replay for comparing compiler builds
or comparing Scheme with Rust. [Scheme models and controls](https://github.com/blunderitis/plague-scheme-examples/tree/main/linalg-lab) · [Rust benchmark](https://github.com/blunderitis/plague-scheme-examples/tree/main/linalg-lab-rust#measured-drag-performance)
