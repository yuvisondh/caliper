# caliper

A statically typed programming language for 3D shapes. Units of measure are part of the type
system, so adding millimetres to degrees is a compile error.

Status: in development. The compiler checks programs and evaluates them to a signed distance
function; the shader backend, mesh export and playground are not built yet.

```caliper
param wall = 2mm in 1mm..5mm

let outer = cylinder(radius: 20mm, height: 60mm)
let inner = cylinder(radius: 20mm - wall, height: 60mm).move(z: wall)

export outer - inner
```

See [docs/design/syntax.md](docs/design/syntax.md) for the language and `examples/` for programs.

## Layout

| Path | Contents |
|---|---|
| `compiler/` | C++20 compiler core, command-line tool and tests |
| `packages/compiler-wasm/` | WebAssembly build of the compiler for the browser |
| `web/` | Browser playground |
| `examples/` | Sample programs |
| `docs/` | Design notes |

## Building

Requires CMake 3.28+, Ninja and a C++20 compiler. The browser build also requires Emscripten.

```sh
cd compiler

# Native build and tests
cmake --preset native-debug
cmake --build --preset native-debug
ctest --preset native-debug

# Check a program
./build/native-debug/caliper check ../examples/cup.cal

# WebAssembly build
emcmake cmake --preset wasm-release
cmake --build --preset wasm-release
```

## Playground

```sh
pnpm install
pnpm --filter web dev
```
