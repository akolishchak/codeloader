# codeloader

codeloader is a process injection tool for macOS on `arm64` and `arm64e`, including
arm64e pointer authentication (PAC).
It loads a dynamic library and calls one of the library’s exported functions.

## How it works

- The bootstrapper is small and clean, written in plain C++ with no
  hand-written assembly or address translation of its own. It shares the
  loader’s struct definitions, so there’s no need to keep field offsets in sync.

- Its code and data context are mapped into the target process
  via `mach_vm_remap()`. This keeps the loader simple since there’s no need
  to call `mach_vm_allocate`, `mach_vm_write` or `mach_vm_protect`.

- The Mach thread runs `boot_loader()`, which initializes and spawns
  `boot_loader_pthread()` to load the payload.

- The loader detects the target process subtype (`arm64`/`arm64e`) and handles pointer authentication
  accordingly.

## Repository layout

| File | Purpose |
| --- | --- |
| [src/main.cpp](src/main.cpp) | Starts the loader and waits for the Mach thread to exit |
| [src/boot_payload.cpp](src/boot_payload.cpp) | Loads the library, looks up the function and calls it |
| [src/context.h](src/context.h) | Data structures shared by the loader and bootstrap code |
| [src/payload.cpp](src/payload.cpp) | Sample library that exports `test()` |
