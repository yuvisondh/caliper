#include "shapes.hpp"

#include <limits>
#include <utility>

namespace caliper {
namespace {

template <typename Fn>
Shape make_shape(Fn&& fn) {
  return std::make_shared<const DistanceFn>(std::forward<Fn>(fn));
}

NodeId add(Graph& g, NodeId a, NodeId b) { return g.binary(Op::Add, a, b); }
NodeId sub(Graph& g, NodeId a, NodeId b) { return g.binary(Op::Subtract, a, b); }
NodeId mul(Graph& g, NodeId a, NodeId b) { return g.binary(Op::Multiply, a, b); }
NodeId div(Graph& g, NodeId a, NodeId b) { return g.binary(Op::Divide, a, b); }
NodeId min(Graph& g, NodeId a, NodeId b) { return g.binary(Op::Min, a, b); }
NodeId max(Graph& g, NodeId a, NodeId b) { return g.binary(Op::Max, a, b); }
NodeId neg(Graph& g, NodeId a) { return g.unary(Op::Negate, a); }
NodeId abs(Graph& g, NodeId a) { return g.unary(Op::Abs, a); }

NodeId length(Graph& g, NodeId a, NodeId b) {
  return g.unary(Op::Sqrt, add(g, mul(g, a, a), mul(g, b, b)));
}

NodeId length(Graph& g, NodeId a, NodeId b, NodeId c) {
  return g.unary(Op::Sqrt, add(g, add(g, mul(g, a, a), mul(g, b, b)), mul(g, c, c)));
}

// Rotates the point (u, v) by -angle in its plane. Turning the point backwards is
// what turns the shape forwards.
std::pair<NodeId, NodeId> unrotate(Graph& g, NodeId u, NodeId v, NodeId angle) {
  const NodeId c = g.unary(Op::Cos, angle);
  const NodeId s = g.unary(Op::Sin, angle);
  return {add(g, mul(g, u, c), mul(g, v, s)), sub(g, mul(g, v, c), mul(g, u, s))};
}

}  // namespace

Shape sphere(NodeId radius) {
  return make_shape(
      [=](Graph& g, const Coords& p) { return sub(g, length(g, p.x, p.y, p.z), radius); });
}

Shape box(NodeId size_x, NodeId size_y, NodeId size_z) {
  return make_shape([=](Graph& g, const Coords& p) {
    const NodeId zero = g.constant(0.0);
    const NodeId half = g.constant(0.5);
    const NodeId half_x = mul(g, size_x, half);
    const NodeId half_y = mul(g, size_y, half);
    const NodeId half_z = mul(g, size_z, half);

    // How far the point is beyond each pair of faces; negative when between them.
    const NodeId qx = sub(g, abs(g, p.x), half_x);
    const NodeId qy = sub(g, abs(g, p.y), half_y);
    const NodeId qz = sub(g, abs(g, sub(g, p.z, half_z)), half_z);

    const NodeId outside = length(g, max(g, qx, zero), max(g, qy, zero), max(g, qz, zero));
    const NodeId inside = min(g, max(g, qx, max(g, qy, qz)), zero);
    return add(g, outside, inside);
  });
}

Shape cylinder(NodeId radius, NodeId height) {
  return make_shape([=](Graph& g, const Coords& p) {
    const NodeId zero = g.constant(0.0);
    const NodeId half_height = mul(g, height, g.constant(0.5));

    const NodeId radial = sub(g, length(g, p.x, p.y), radius);
    const NodeId axial = sub(g, abs(g, sub(g, p.z, half_height)), half_height);

    const NodeId outside = length(g, max(g, radial, zero), max(g, axial, zero));
    const NodeId inside = min(g, max(g, radial, axial), zero);
    return add(g, outside, inside);
  });
}

Shape empty() {
  return make_shape([](Graph& g, const Coords&) {
    return g.constant(std::numeric_limits<double>::infinity());
  });
}

Shape unite(Shape a, Shape b) {
  return make_shape([a = std::move(a), b = std::move(b)](Graph& g, const Coords& p) {
    return min(g, (*a)(g, p), (*b)(g, p));
  });
}

Shape subtract(Shape a, Shape b) {
  return make_shape([a = std::move(a), b = std::move(b)](Graph& g, const Coords& p) {
    return max(g, (*a)(g, p), neg(g, (*b)(g, p)));
  });
}

Shape intersect(Shape a, Shape b) {
  return make_shape([a = std::move(a), b = std::move(b)](Graph& g, const Coords& p) {
    return max(g, (*a)(g, p), (*b)(g, p));
  });
}

Shape blend(Shape a, Shape b, NodeId radius) {
  return make_shape([a = std::move(a), b = std::move(b), radius](Graph& g, const Coords& p) {
    const NodeId da = (*a)(g, p);
    const NodeId db = (*b)(g, p);

    // Polynomial smooth minimum. Within `radius` of the seam the two distances are
    // mixed, which rounds it. The floor on the divisor makes a radius of zero an
    // ordinary union instead of a division by zero.
    const NodeId overlap = max(g, sub(g, radius, abs(g, sub(g, da, db))), g.constant(0.0));
    const NodeId divisor = mul(g, g.constant(4.0), max(g, radius, g.constant(1e-9)));
    return sub(g, min(g, da, db), div(g, mul(g, overlap, overlap), divisor));
  });
}

Shape move(Shape shape, NodeId dx, NodeId dy, NodeId dz) {
  return make_shape([shape = std::move(shape), dx, dy, dz](Graph& g, const Coords& p) {
    return (*shape)(g, Coords{sub(g, p.x, dx), sub(g, p.y, dy), sub(g, p.z, dz)});
  });
}

Shape rotate_x(Shape shape, NodeId angle) {
  return make_shape([shape = std::move(shape), angle](Graph& g, const Coords& p) {
    const auto [y, z] = unrotate(g, p.y, p.z, angle);
    return (*shape)(g, Coords{p.x, y, z});
  });
}

Shape rotate_y(Shape shape, NodeId angle) {
  return make_shape([shape = std::move(shape), angle](Graph& g, const Coords& p) {
    const auto [z, x] = unrotate(g, p.z, p.x, angle);
    return (*shape)(g, Coords{x, p.y, z});
  });
}

Shape rotate_z(Shape shape, NodeId angle) {
  return make_shape([shape = std::move(shape), angle](Graph& g, const Coords& p) {
    const auto [x, y] = unrotate(g, p.x, p.y, angle);
    return (*shape)(g, Coords{x, y, p.z});
  });
}

Shape scale(Shape shape, NodeId factor) {
  return make_shape([shape = std::move(shape), factor](Graph& g, const Coords& p) {
    const Coords scaled{div(g, p.x, factor), div(g, p.y, factor), div(g, p.z, factor)};
    return mul(g, (*shape)(g, scaled), factor);
  });
}

}  // namespace caliper
