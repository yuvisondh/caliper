# caliper

A statically typed programming language for 3D shapes. Units of measure are part of the type
system, so adding millimetres to degrees is a compile error.

Status: early scaffold. The compiler does not parse anything yet.

## Layout

| Path | Contents |
|---|---|
| `compiler/` | C++20 compiler core, command-line tool and tests |
| `packages/compiler-wasm/` | WebAssembly build of the compiler for the browser |
| `web/` | Browser playground |

## Building

Requires CMake 3.28+, Ninja and a C++20 compiler. The browser build also requires Emscripten.

```sh
cd compiler

# Native build and tests
cmake --preset native-debug
cmake --build --preset native-debug
ctest --preset native-debug

# WebAssembly build
emcmake cmake --preset wasm-release
cmake --build --preset wasm-release
```

## Playground

```sh
pnpm install
pnpm --filter web dev
```
