# Plague Scheme

Plague Scheme is an embeddable Scheme evaluator and a Scheme-to-C compiler targeting R7RS-small. A C or C++ application can keep a Scheme VM alive across callbacks, or compile its Scheme code ahead of time and register native procedures at startup. Both engines use the same runtime values and numeric operations. [Documentation index](docs/README.md)

## Build and run

On Linux, build from the repository root with CMake 3.20 or newer, Ninja, Clang and Clang++. Install Python 3 to run the conformance suite. The platform guides describe the Windows toolchain and the extra tools used for qualification. [Windows](docs/R7RS-WINDOWS.md#reproduce-the-results) · [Linux](docs/R7RS-LINUX.md#reproduce-the-checks)

```sh
cmake -S . -B build/native -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++
cmake --build build/native
```

The included counter keeps its state in a closure. Running the file prints `3`. With `--repl`, you can call the same counter again in the session that loaded it. [Counter source](examples/counter.scm)

```sh
./build/native/pscm-eval examples/counter.scm
./build/native/pscm-eval --repl examples/counter.scm
```

At the prompt, `(count 4)` returns `7`. Run `./build/native/pscm-repl` for a fresh interactive VM. EOF exits the prompt.

## Evaluate code from an editor

The [RevPad editor](https://mandala-dev.github.io/revpad/) highlights Scheme scripts and libraries. Its upcoming console uses the optional Plague Scheme tools to evaluate a selection or an entire buffer, preserve definitions between requests and navigate to errors. The [editor protocol](docs/EMBEDDING.md#editor-protocol) is available to other editors too.

## Compile the same program

`pscm` writes C source. Link it with the runtime archive from the same build. The resulting executable prints `3`.

```sh
./build/native/pscm examples/counter.scm -o build/native/counter.c
clang build/native/counter.c build/native/libplague_scheme_embed.a -Isrc -lm -o build/native/counter
./build/native/counter
```

To explore compiled bindings interactively, add `--repl` to the **compiler** command and relink. The executable runs its top-level forms once and opens an evaluator prompt in the same VM. At that prompt, `(count 4)` again returns `7`. Compiled procedures and the prompt share the program's top-level variable locations.

Use `-L <dir>` to add a Scheme library search path. With `--host`, the generated file exports `pscm_compiled_main` for an application that supplies its own C entry point. Run `./build/native/pscm -h` for the full option list. [Compiled host setup](docs/EMBEDDING.md#register-native-procedures-in-a-compiled-application)

## Embed Scheme in an application

Link the CMake target `plague_scheme_embed` and include `embed/eval.h`. Create one VM with `pscm_vm_create`, register C procedures with `pscm_register`, and submit source with `pscm_eval`. Later submissions see the definitions and mutations from earlier ones. To keep a Scheme callback in C across collections, retain it with `pscm_retain`, invoke it with `pscm_call`, and release the handle when the host drops the callback. [Runnable C example](docs/EMBEDDING.md#complete-embedding-example) · [Public C API](src/embed/eval.h)

A host controls when its VM collects. It can call `pscm_vm_collect` between evaluations or set an allocation interval for collection during long Scheme calls. The file runner and REPL use a 1 MiB interval. [Execution limits and collection](docs/EMBEDDING.md#execution-limits-and-collection)

## Language and libraries

- The evaluator and compiler support hygienic `syntax-rules`, proper tail calls, multiple values, `call/cc`, `dynamic-wind`, and R7RS-small libraries. Their platform reports track evidence separately, including 173 portable programs, probes for 557 standard bindings and 1,240 assertions from the pinned Chibi fixture. [Windows qualification](docs/R7RS-WINDOWS.md) · [Linux qualification](docs/R7RS-LINUX.md)
- Exact integers extend through 2,048 bits of magnitude. The runtime also supports exact rationals, binary64 inexact reals, rectangular complex numbers and Unicode strings. [Data and numeric profile](docs/DATA-NUMERIC-PROFILE.md)
- The `(scheme hash-table)` and `(scheme comparator)` extensions support maps with string keys and custom comparators. [Hash-table example](docs/EMBEDDING.md#hash-tables)
- The optional `(plague linalg)` library exposes dense matrix multiplication and linear solves through CBLAS and LAPACKE. Enable `PSCM_ENABLE_LINALG` to use it from the evaluator, REPL or compiled application. [Build instructions and matrix API](docs/LINALG.md)
- The evaluator has an opt-in bytecode prototype for small procedure bodies. Its guide records the supported expressions, fallback behavior and benchmark results. [Bytecode prototype](docs/BYTECODE-PROTOTYPE.md)

## Examples and benchmarks

Clone `plague-scheme-examples` beside `plague-scheme` to build the applications against this checkout. SDL Breakout, Cavern and Arthur embed the evaluator for game logic. Macro Arcade exercises hygienic macros through four interactive demos. [Examples repository](https://github.com/mandala-dev/plague-scheme-examples) · [Macro Arcade](https://github.com/mandala-dev/plague-scheme-examples/tree/main/macro-arcade)

Linalg Lab uses the matrix library to model a truss, project a four-pin poster, deform a map and fit a racetrack. Its independent Rust counterpart runs the same drag replay and compares framebuffer captures. On the recorded Linux software-rendered run, the compiler's continuation and closure changes reduced the poster's median frame time from 86.30 ms to 26.63 ms. [Scheme demos](https://github.com/mandala-dev/plague-scheme-examples/tree/main/linalg-lab) · [Rust benchmark and reproduction steps](https://github.com/mandala-dev/plague-scheme-examples/tree/main/linalg-lab-rust#measured-drag-performance)

## Testing

```sh
ctest --test-dir build/native --output-on-failure
```

The suite includes public C API fixtures, evaluator and compiler regressions, library and macro tests, and retained-value checks during garbage collection. [Host tests](tests/embed) · [Conformance tests](tests/conformance) · [Compatibility roadmap](docs/R7RS-ROADMAP.md)

## License

Plague Scheme uses the MIT License. Bundled Unicode data and Chibi test fixtures carry their own notices. [MIT license](LICENSE) · [Unicode license](src/runtime/UNICODE-LICENSE.txt) · [Chibi license](tests/conformance/chibi/COPYING)
