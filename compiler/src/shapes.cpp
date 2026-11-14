#include "shapes.hpp"

#include <cmath>
#include <limits>
#include <numbers>

namespace caliper {
namespace {

NodeId add(Graph& g, NodeId a, NodeId b) { return g.binary(Op::Add, a, b); }
NodeId sub(Graph& g, NodeId a, NodeId b) { return g.binary(Op::Subtract, a, b); }
NodeId mul(Graph& g, NodeId a, NodeId b) { return g.binary(Op::Multiply, a, b); }
NodeId div(Graph& g, NodeId a, NodeId b) { return g.binary(Op::Divide, a, b); }
NodeId min(Graph& g, NodeId a, NodeId b) { return g.binary(Op::Min, a, b); }
NodeId max(Graph& g, NodeId a, NodeId b) { return g.binary(Op::Max, a, b); }
NodeId abs(Graph& g, NodeId a) { return g.unary(Op::Abs, a); }
NodeId half(Graph& g, NodeId a) { return mul(g, a, g.constant(0.5)); }

NodeId length(Graph& g, NodeId a, NodeId b) {
  return g.unary(Op::Sqrt, add(g, mul(g, a, a), mul(g, b, b)));
}

NodeId length(Graph& g, NodeId a, NodeId b, NodeId c) {
  return g.unary(Op::Sqrt, add(g, add(g, mul(g, a, a), mul(g, b, b)), mul(g, c, c)));
}

// Distance to the region where both a and b are negative, given how far the point is
// past each of two perpendicular boundaries. This is the corner formula shared by
// every shape built from flat faces meeting at right angles.
NodeId corner(Graph& g, NodeId a, NodeId b) {
  const NodeId zero = g.constant(0.0);
  return add(g, length(g, max(g, a, zero), max(g, b, zero)), min(g, max(g, a, b), zero));
}

NodeId corner(Graph& g, NodeId a, NodeId b, NodeId c) {
  const NodeId zero = g.constant(0.0);
  return add(g, length(g, max(g, a, zero), max(g, b, zero), max(g, c, zero)),
             min(g, max(g, a, max(g, b, c)), zero));
}

// Rotates the point (u, v) by -angle in its plane. Turning the point backwards is
// what turns the shape forwards.
std::pair<NodeId, NodeId> unrotate(Graph& g, NodeId u, NodeId v, NodeId angle) {
  const NodeId c = g.unary(Op::Cos, angle);
  const NodeId s = g.unary(Op::Sin, angle);
  return {add(g, mul(g, u, c), mul(g, v, s)), sub(g, mul(g, v, c), mul(g, u, s))};
}

template <typename Fn>
Shape solid(Fn&& fn) {
  return make_field<Coords>(std::forward<Fn>(fn));
}

template <typename Fn>
Profile outline(Fn&& fn) {
  return make_field<Coords2>(std::forward<Fn>(fn));
}

}  // namespace

NodeId detail::smooth_min(Graph& g, NodeId a, NodeId b, NodeId radius) {
  // Polynomial smooth minimum. Within `radius` of the seam the two distances are
  // mixed, which rounds it. The floor on the divisor makes a radius of zero an
  // ordinary minimum instead of a division by zero.
  const NodeId overlap = max(g, sub(g, radius, abs(g, sub(g, a, b))), g.constant(0.0));
  const NodeId divisor = mul(g, g.constant(4.0), max(g, radius, g.constant(1e-9)));
  return sub(g, min(g, a, b), div(g, mul(g, overlap, overlap), divisor));
}

// --- Solids -------------------------------------------------------------------

Shape sphere(NodeId radius) {
  return solid([=](Graph& g, const Coords& p) { return sub(g, length(g, p.x, p.y, p.z), radius); });
}

Shape box(NodeId size_x, NodeId size_y, NodeId size_z, NodeId round) {
  return solid([=](Graph& g, const Coords& p) {
    // Rounding: measure to a box smaller by `round` on every side, then grow it back.
    const NodeId half_z = half(g, size_z);
    const NodeId qx = sub(g, abs(g, p.x), sub(g, half(g, size_x), round));
    const NodeId qy = sub(g, abs(g, p.y), sub(g, half(g, size_y), round));
    const NodeId qz = sub(g, abs(g, sub(g, p.z, half_z)), sub(g, half_z, round));
    return sub(g, corner(g, qx, qy, qz), round);
  });
}

Shape cylinder(NodeId radius, NodeId height, NodeId round) {
  return solid([=](Graph& g, const Coords& p) {
    const NodeId half_height = half(g, height);
    const NodeId radial = sub(g, length(g, p.x, p.y), sub(g, radius, round));
    const NodeId axial = sub(g, abs(g, sub(g, p.z, half_height)), sub(g, half_height, round));
    return sub(g, corner(g, radial, axial), round);
  });
}

Shape cone(NodeId bottom_radius, NodeId top_radius, NodeId height) {
  return solid([=](Graph& g, const Coords& p) {
    // The slanted side is the line from (bottom_radius, 0) to (top_radius, height) in
    // the plane of (distance from axis, z). The result is the larger of the distance
    // to that side and to the two flat ends. It is exact inside and never more than
    // the true distance outside, which is all ray marching needs.
    const NodeId taper = sub(g, bottom_radius, top_radius);
    const NodeId from_axis = length(g, p.x, p.y);
    const NodeId along_side =
        add(g, mul(g, sub(g, from_axis, bottom_radius), height), mul(g, p.z, taper));
    const NodeId side = div(g, along_side, length(g, height, taper));
    const NodeId ends = sub(g, abs(g, sub(g, p.z, half(g, height))), half(g, height));
    return max(g, side, ends);
  });
}

Shape torus(NodeId ring_radius, NodeId tube_radius) {
  return solid([=](Graph& g, const Coords& p) {
    const NodeId from_ring = sub(g, length(g, p.x, p.y), ring_radius);
    return sub(g, length(g, from_ring, p.z), tube_radius);
  });
}

Shape empty() {
  return solid([](Graph& g, const Coords&) {
    return g.constant(std::numeric_limits<double>::infinity());
  });
}

Shape move(Shape shape, NodeId dx, NodeId dy, NodeId dz) {
  return solid([shape = std::move(shape), dx, dy, dz](Graph& g, const Coords& p) {
    return (*shape)(g, Coords{sub(g, p.x, dx), sub(g, p.y, dy), sub(g, p.z, dz)});
  });
}

Shape rotate_x(Shape shape, NodeId angle) {
  return solid([shape = std::move(shape), angle](Graph& g, const Coords& p) {
    const auto [y, z] = unrotate(g, p.y, p.z, angle);
    return (*shape)(g, Coords{p.x, y, z});
  });
}

Shape rotate_y(Shape shape, NodeId angle) {
  return solid([shape = std::move(shape), angle](Graph& g, const Coords& p) {
    const auto [z, x] = unrotate(g, p.z, p.x, angle);
    return (*shape)(g, Coords{x, p.y, z});
  });
}

Shape rotate_z(Shape shape, NodeId angle) {
  return solid([shape = std::move(shape), angle](Graph& g, const Coords& p) {
    const auto [x, y] = unrotate(g, p.x, p.y, angle);
    return (*shape)(g, Coords{x, y, p.z});
  });
}

Shape scale(Shape shape, NodeId factor) {
  return solid([shape = std::move(shape), factor](Graph& g, const Coords& p) {
    const Coords scaled{div(g, p.x, factor), div(g, p.y, factor), div(g, p.z, factor)};
    return mul(g, (*shape)(g, scaled), factor);
  });
}

Shape mirror_x(Shape shape) {
  return solid([shape = std::move(shape)](Graph& g, const Coords& p) {
    return (*shape)(g, Coords{abs(g, p.x), p.y, p.z});
  });
}

Shape mirror_y(Shape shape) {
  return solid([shape = std::move(shape)](Graph& g, const Coords& p) {
    return (*shape)(g, Coords{p.x, abs(g, p.y), p.z});
  });
}

Shape mirror_z(Shape shape) {
  return solid([shape = std::move(shape)](Graph& g, const Coords& p) {
    return (*shape)(g, Coords{p.x, p.y, abs(g, p.z)});
  });
}

Shape shell(Shape shape, NodeId thickness) {
  return solid([shape = std::move(shape), thickness](Graph& g, const Coords& p) {
    return sub(g, abs(g, (*shape)(g, p)), half(g, thickness));
  });
}

// --- Outlines -----------------------------------------------------------------

Profile circle(NodeId radius) {
  return outline([=](Graph& g, const Coords2& p) { return sub(g, length(g, p.x, p.y), radius); });
}

Profile rectangle(NodeId size_x, NodeId size_y, NodeId round) {
  return outline([=](Graph& g, const Coords2& p) {
    const NodeId qx = sub(g, abs(g, p.x), sub(g, half(g, size_x), round));
    const NodeId qy = sub(g, abs(g, p.y), sub(g, half(g, size_y), round));
    return sub(g, corner(g, qx, qy), round);
  });
}

Profile polygon(int sides, NodeId radius) {
  return outline([=](Graph& g, const Coords2& p) {
    // A regular polygon is where all of its edges' half-planes overlap. The distance
    // to the farthest edge is exact inside and never too large outside.
    const double step = 2.0 * std::numbers::pi / sides;
    const NodeId to_edge = mul(g, radius, g.constant(std::cos(step / 2.0)));

    NodeId farthest = 0;
    for (int i = 0; i < sides; ++i) {
      const double facing = (i + 0.5) * step;  // direction the edge faces
      const NodeId along = add(g, mul(g, p.x, g.constant(std::cos(facing))),
                               mul(g, p.y, g.constant(std::sin(facing))));
      farthest = i == 0 ? along : max(g, farthest, along);
    }
    return sub(g, farthest, to_edge);
  });
}

Profile move(Profile profile, NodeId dx, NodeId dy) {
  return outline([profile = std::move(profile), dx, dy](Graph& g, const Coords2& p) {
    return (*profile)(g, Coords2{sub(g, p.x, dx), sub(g, p.y, dy)});
  });
}

Profile rotate(Profile profile, NodeId angle) {
  return outline([profile = std::move(profile), angle](Graph& g, const Coords2& p) {
    const auto [x, y] = unrotate(g, p.x, p.y, angle);
    return (*profile)(g, Coords2{x, y});
  });
}

Shape extrude(Profile profile, NodeId height) {
  return solid([profile = std::move(profile), height](Graph& g, const Coords& p) {
    const NodeId sideways = (*profile)(g, Coords2{p.x, p.y});
    const NodeId axial = sub(g, abs(g, sub(g, p.z, half(g, height))), half(g, height));
    return corner(g, sideways, axial);
  });
}

Shape revolve(Profile profile) {
  return solid([profile = std::move(profile)](Graph& g, const Coords& p) {
    return (*profile)(g, Coords2{length(g, p.x, p.y), p.z});
  });
}

}  // namespace caliper
