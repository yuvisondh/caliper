# caliper

[![CI](https://github.com/yuvisondh/caliper/actions/workflows/ci.yml/badge.svg)](https://github.com/yuvisondh/caliper/actions/workflows/ci.yml)

**A small programming language for designing 3D-printable parts, with its compiler written from
scratch in C++20.** Type a program in the browser, see the solid update as you type, and download
it as an STL file.

### [Try it in your browser →](https://yuvisondh.github.io/caliper/)

[![The playground: a gear program on the left, the gear in 3D on the right](docs/images/playground.jpg)](https://yuvisondh.github.io/caliper/)

<sub>The 3D view needs WebGPU: a recent Chrome, Edge or Safari.</sub>

## The language

```caliper
param wall = 2mm in 1mm..5mm          // becomes a slider in the playground

let outer = cylinder(radius: 20mm, height: 60mm)
let inner = cylinder(radius: 20mm - wall, height: 60mm).move(z: wall)

export outer - inner                  // shapes combine with +, - and &
```

Units are part of the type system. A length and an angle are different types, so mixing them up is
a compile error instead of a ruined print:

```
error[E0201]: cannot add Length and Angle
 --> bad.cal:1:25
  |
1 | export cylinder(radius: 20mm + 45deg, height: 60mm)
  |                         ^^^^^^^^^^^^
  = help: both sides must measure the same kind of thing
```

It has functions, parameters, `if` and `for` expressions, smooth blends, shells, mirrors, and 2D
outlines that can be extruded or revolved.

![A gear, a vase and a bracket made with caliper](docs/images/examples.jpg)

<sub>[gear.cal](examples/gear.cal), [vase.cal](examples/vase.cal) and
[bracket.cal](examples/bracket.cal). The full language is described in
[docs/design/syntax.md](docs/design/syntax.md).</sub>

## How it works

```mermaid
flowchart LR
  A[source] --> B[lexer] --> C[parser] --> D["type checker<br/>and evaluator"] --> E[expression graph]
  E --> F["WGSL shader<br/>(live 3D view)"]
  E --> G["mesh<br/>(STL file)"]
  E --> H["interpreter<br/>(reference for tests)"]
```

A shape is compiled to one formula: the distance from any point in space to its surface, negative
inside and positive outside. Everything else is built on that formula.

- **Compiler.** A hand-written lexer and recursive-descent parser that recover after a mistake, so
  one typo gives one error. Diagnostics carry a code, the exact source span and a suggestion.
- **Expression graph.** Repeated subexpressions are stored once, constants are folded, and
  operations that change nothing are dropped.
- **Live view.** The graph becomes a WebGPU shader that ray-marches the shape on the graphics card.
  Most sliders change a shader input directly, with no recompile.
- **STL export.** Dual contouring turns the formula into a closed mesh that keeps sharp edges.
  Interval arithmetic rules out empty space, and shortens the formula in each region to the parts
  of the shape that can matter there.
- **In the browser.** The same C++ is compiled to WebAssembly and runs in a web worker, so the
  editor never freezes.

The 127 tests run under the address and undefined-behaviour sanitizers on Linux and macOS. They
check, for example, that meshes have no holes, that a meshed sphere has a sphere's volume, and that
interval bounds always contain the true value.

## Run it yourself

The compiler needs CMake 3.28+, Ninja and a C++20 compiler.

```sh
cd compiler
cmake --preset native-debug
cmake --build --preset native-debug
ctest --preset native-debug

./build/native-debug/caliper check ../examples/gear.cal
./build/native-debug/caliper export ../examples/gear.cal gear.stl
```

The playground also needs [Emscripten](https://emscripten.org), Node and pnpm.

```sh
cd compiler
emcmake cmake --preset wasm-release
cmake --build --preset wasm-release
cd ..
pnpm install
pnpm --filter web dev
```

## Layout

| Path | Contents |
|---|---|
| `compiler/` | The compiler, command-line tool and tests (C++20) |
| `web/` | The playground (React, TypeScript, WebGPU, CodeMirror) |
| `packages/compiler-wasm/` | The compiler packaged for the browser |
| `examples/` | Sample programs |
| `docs/design/` | Language design notes |

## Limits and next steps

- Details smaller than one mesh cell are lost on export. Use `--cell` to choose a finer mesh.
- Not built yet: partial revolves, outlines from a list of points, twisting and bending.

## License

[MIT](LICENSE)
