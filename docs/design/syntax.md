# Syntax

Status: accepted design. Implementation is in progress; see the README for what works today.

## A complete program

```caliper
// A cup with six drain holes.
param wall = 2mm in 1mm..5mm
param holes = 6 in 3..12

fn tube(radius: Length, height: Length, wall: Length) -> Shape {
  let outer = cylinder(radius: radius, height: height)
  let inner = cylinder(radius: radius - wall, height: height).move(z: wall)
  outer - inner
}

let hole = cylinder(radius: 1.5mm, height: 10mm).move(x: 12mm)
let drain = union(for i in 0..holes => hole.rotate(z: i * 360deg / holes))

export tube(radius: 20mm, height: 60mm, wall: wall) - drain
```

## Values and types

| Type | Literals | Notes |
|---|---|---|
| `Number` | `3`, `0.5` | Dimensionless |
| `Length` | `20mm`, `2.5cm`, `1in` | Stored as millimetres |
| `Angle` | `45deg`, `0.5rad` | Stored as radians |
| `Bool` | `true`, `false` | |
| `Shape` | from primitives | A 3D solid |
| `Profile` | from 2D primitives | A 2D outline that can be extruded |

Arithmetic follows units: `Length * Length` is an area, `Length / Length` is a `Number`, and
`Length + Angle` is a compile error. `sin`, `cos` and `tan` take an `Angle` and return a `Number`.

## Declarations

- `let name = expr` binds an immutable value. Types are inferred; `let r: Length = 20mm` is allowed.
- `param name = default in low..high` declares a value the playground exposes as a slider.
- `fn name(arg: Type, ...) -> Type { ... }` defines a function. The last expression is the result.
- `export expr` marks the shape the program produces. Exactly one per program.

## Shapes

- Primitives: `sphere`, `box`, `cylinder`, `cone`, `torus`. Arguments are always named.
- Profiles: `circle`, `rect`, `polygon`, turned into shapes with `.extrude(height:)` or `.revolve(angle:)`.
- Combining: `a + b` (union), `a - b` (difference), `a & b` (intersection).
- Smooth combining: `a.blend(b, radius: 2mm)`.
- Transforms are methods: `.move(x:, y:, z:)`, `.rotate(x:, y:, z:)`, `.scale(by:)`, `.mirror(x)`.
- Repetition: `union(for i in a..b => expr)`. The range must be known at compile time.

## Control flow

`if cond { a } else { b }` is an expression. There are no loops with mutable state and no recursion;
both restrictions come from the GPU shader target.

## What an error looks like

```
error[E0201]: cannot add Length and Angle
  --> cup.cal:4:28
   |
 4 |   cylinder(radius: 20mm + 45deg, height: 60mm)
   |                    ----   ^^^^^ this is an Angle
   |                    |
   |                    this is a Length
   = help: lengths can only be added to lengths
```

## Decisions

1. **Shapes combine with operators** (`+ - &`), not `union(a, b)` style calls. A cup minus a hole
   reads as `cup - hole`.
2. **Named arguments are mandatory** for primitives and transforms, so `cylinder(20mm, 60mm)` is an
   error. It costs typing and removes a class of swapped-argument bugs.
3. **Statements end at the newline.** There are no semicolons.
4. **Source files use the `.cal` extension.**
