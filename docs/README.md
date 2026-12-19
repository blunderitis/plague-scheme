# Plague Scheme documentation

For a first session, build the tools, run the counter example and try calling its compiled procedure from the REPL. [Project quick start](../README.md#build-and-run)

| I want to… | Read |
| --- | --- |
| Embed the evaluator in C or C++, register callbacks, handle errors or control collection | [Embedding guide](EMBEDDING.md) · [Public C API](../src/embed/eval.h) |
| Supply the native entry point for a compiled Scheme program | [Compiled host setup](EMBEDDING.md#register-native-procedures-in-a-compiled-application) · [Working host fixture](../tests/embed/test_compiled_host.c) |
| Use matrices from a script, REPL or compiled application | [Linear algebra build and API guide](LINALG.md) |
| Check exact number limits, floating-point behavior or Unicode support | [Data and numeric profile](DATA-NUMERIC-PROFILE.md) |
| Try the experimental bytecode evaluator or reproduce its measurements | [Bytecode prototype](BYTECODE-PROTOTYPE.md) |
| See which R7RS-small behaviors have been tested on each engine | [Windows qualification](R7RS-WINDOWS.md) · [Linux qualification](R7RS-LINUX.md) · [Roadmap and acceptance criteria](R7RS-ROADMAP.md) |
| Build a graphical application or benchmark a compiler change | [Examples catalog](https://github.com/blunderitis/plague-scheme-examples) · [Scheme and Rust drag replay](https://github.com/blunderitis/plague-scheme-examples/tree/main/linalg-lab-rust#reproduce-the-comparison-on-linux) |
