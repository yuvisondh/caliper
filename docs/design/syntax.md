# Syntax

Everything here works today unless it is marked as planned.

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

let hole = cylinder(radius: 1.5mm, height: 10mm).move(x: 12mm, z: -1mm)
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
| `Profile` | from outlines | A flat outline that can be extruded or revolved |

Arithmetic follows units: `Length * Length` is an area, `Length / Length` is a `Number`, and
`Length + Angle` is a compile error. `sin`, `cos` and `tan` take an `Angle` and return a `Number`.

## Declarations

- `let name = expr` binds an immutable value. Types are inferred; `let r: Length = 20mm` is allowed.
- `param name = default in low..high` declares a value the playground exposes as a slider.
- `fn name(arg: Type, ...) -> Type { ... }` defines a function. The last expression is the result.
- `export expr` marks the shape the program produces. Exactly one per program.

## Shapes

Arguments are always named. `round` is optional and rounds the edges without changing the
overall size.

| Solid | Placement |
|---|---|
| `sphere(radius:)` | Centred on the origin |
| `box(x:, y:, z:, round:)` | Centred in x and y, sitting on z = 0 |
| `cylinder(radius:, height:, round:)` | Standing on z = 0 along the z axis |
| `cone(radius:, height:, top:)` | Standing on z = 0; `top` gives it a flat top of that radius |
| `torus(ring:, tube:)` | Lying flat, centred on the origin |

Solids sit on z = 0 the way a part sits on a print bed.

- Combining: `a + b` (union), `a - b` (difference), `a & b` (intersection), `union(a, b, c)`.
- Cutting a hole: make the cutter stick out past the face it cuts, as in the cup above. If the two
  faces line up exactly, a skin with no thickness is left over the hole.
- Smooth combining: `a.blend(b, radius: 2mm)`. Where two faces line up, the blend adds up to a
  quarter of its radius to them.
- Placing: `.move(x:, y:, z:)`, `.rotate(x:, y:, z:)`, `.scale(by:)`. Rotations given together
  apply in x, y, z order.
- Reshaping: `.offset(by:)` grows or shrinks a shape; `.shell(thickness:)` hollows it into a skin.
- Symmetry: `.mirror_x()`, `.mirror_y()`, `.mirror_z()` copy the positive side of a shape onto
  the negative side.
- Repetition: `union(for i in a..b => expr)`. The range uses whole numbers. If it depends on a
  `param`, changing that param recompiles the program.

## Outlines

A `Profile` is a flat outline. It becomes a solid when given depth.

- `circle(radius:)`, `rect(x:, y:, round:)`, `polygon(sides:, radius:)`. All are centred on the
  origin; a polygon has one corner on the +x axis.
- Outlines combine with `+`, `-`, `&` and `.blend`, and support `.move(x:, y:)`, `.rotate(by:)`
  and `.offset(by:)`.
- `.extrude(height:)` pulls an outline up from z = 0.
- `.revolve()` spins an outline around the z axis. The outline's x is distance from the axis and
  its y is height.

## Math

`sin` and `cos` take an `Angle` and return a `Number`. `sqrt` halves the dimension, so the square
root of an `Area` is a `Length`. `abs`, `min` and `max` keep the dimension of their arguments.

Planned, not yet implemented: partial revolves, arbitrary polygons from points, twisting and
bending.

## Control flow

`if cond { a } else { b }` is an expression. The condition is decided while compiling, so it may
depend on a `param` but not on a position in space. There are no loops with mutable state and no
recursion; both restrictions come from the GPU shader target.

## What an error looks like

```
error[E0201]: cannot add Length and Angle
 --> cup.cal:4:20
  |
4 |   cylinder(radius: 20mm + 45deg, height: 60mm)
  |                    ^^^^^^^^^^^^
  = help: both sides must measure the same kind of thing
```

## Decisions

1. **Shapes combine with operators** (`+ - &`), not `union(a, b)` style calls. A cup minus a hole
   reads as `cup - hole`.
2. **Named arguments are mandatory** for primitives and transforms, so `cylinder(20mm, 60mm)` is an
   error. It costs typing and removes a class of swapped-argument bugs.
3. **Statements end at the newline.** There are no semicolons.
4. **Source files use the `.cal` extension.**
