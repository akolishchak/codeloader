# codeloader

codeloader is a process injection tool for macOS on Apple silicon (arm64). It
loads a dynamic library into another process and calls one of the library’s
exported functions.

The loader modifies the other process’s memory and starts a thread in it.

## Repository layout

| File | Purpose |
| --- | --- |
| [src/main.cpp](src/main.cpp) | Command-line loader |
| [src/boot_payload.cpp](src/boot_payload.cpp) | Library loading and function lookup |
| [src/context.h](src/context.h) | Data structures shared by the loader and bootstrap code |
| [src/target.cpp](src/target.cpp) | Sample process that prints a greeting and waits |
| [src/payload.cpp](src/payload.cpp) | Sample library with a function that prints a message |
| [Makefile](Makefile) | Debug and release build definitions |
Why C?
