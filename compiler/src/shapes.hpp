#pragma once

#include <functional>
#include <memory>
#include <utility>

#include "ir.hpp"

namespace caliper {

// The point at which a distance is being computed, as graph nodes.
struct Coords {
  NodeId x;
  NodeId y;
  NodeId z;
};

struct Coords2 {
  NodeId x;
  NodeId y;
};

// A recipe for a signed distance: given a point, it adds the nodes computing how far
// that point is from a surface and returns the result. Transforms work by handing the
// wrapped recipe a different point, so nothing needs to know how it was placed.
template <typename Point>
using Field = std::shared_ptr<const std::function<NodeId(Graph&, const Point&)>>;

using Shape = Field<Coords>;     // a solid in 3D
using Profile = Field<Coords2>;  // an outline in 2D

template <typename Point, typename Fn>
Field<Point> make_field(Fn&& fn) {
  return std::make_shared<const std::function<NodeId(Graph&, const Point&)>>(
      std::forward<Fn>(fn));
}

// Scalar arguments are graph nodes, so any of them may depend on a `param`.
// Lengths are in millimetres and angles in radians.

// --- Solids -------------------------------------------------------------------
//
// A sphere and a torus are centred on the origin. A box, cylinder and cone are centred
// in x and y and sit on the plane z = 0, the way a part sits on a print bed.
// `round` is the radius of the edges; the overall size does not change.

Shape sphere(NodeId radius);
Shape box(NodeId size_x, NodeId size_y, NodeId size_z, NodeId round);
Shape cylinder(NodeId radius, NodeId height, NodeId round);
Shape cone(NodeId bottom_radius, NodeId top_radius, NodeId height);
Shape torus(NodeId ring_radius, NodeId tube_radius);  // lies flat in the xy plane
Shape empty();                                         // a shape with no points

Shape move(Shape shape, NodeId dx, NodeId dy, NodeId dz);
Shape rotate_x(Shape shape, NodeId angle);
Shape rotate_y(Shape shape, NodeId angle);
Shape rotate_z(Shape shape, NodeId angle);
Shape scale(Shape shape, NodeId factor);

// Makes a shape symmetric by copying its positive side onto its negative side.
Shape mirror_x(Shape shape);
Shape mirror_y(Shape shape);
Shape mirror_z(Shape shape);

// A hollow skin of the given thickness, centred on the original surface.
Shape shell(Shape shape, NodeId thickness);

// --- Outlines -----------------------------------------------------------------

Profile circle(NodeId radius);
Profile rectangle(NodeId size_x, NodeId size_y, NodeId round);
// A regular polygon with one corner on the +x axis. `radius` reaches the corners.
Profile polygon(int sides, NodeId radius);

Profile move(Profile profile, NodeId dx, NodeId dy);
Profile rotate(Profile profile, NodeId angle);

// Pulls an outline up from z = 0 into a solid.
Shape extrude(Profile profile, NodeId height);
// Spins an outline around the z axis. The outline's x is distance from the axis and
// its y is height.
Shape revolve(Profile profile);

// --- Combinations, for solids and outlines alike --------------------------------

namespace detail {
NodeId smooth_min(Graph& graph, NodeId a, NodeId b, NodeId radius);
}  // namespace detail

template <typename Point>
Field<Point> unite(Field<Point> a, Field<Point> b) {
  return make_field<Point>([a = std::move(a), b = std::move(b)](Graph& g, const Point& p) {
    return g.binary(Op::Min, (*a)(g, p), (*b)(g, p));
  });
}

template <typename Point>
Field<Point> subtract(Field<Point> a, Field<Point> b) {
  return make_field<Point>([a = std::move(a), b = std::move(b)](Graph& g, const Point& p) {
    return g.binary(Op::Max, (*a)(g, p), g.unary(Op::Negate, (*b)(g, p)));
  });
}

template <typename Point>
Field<Point> intersect(Field<Point> a, Field<Point> b) {
  return make_field<Point>([a = std::move(a), b = std::move(b)](Graph& g, const Point& p) {
    return g.binary(Op::Max, (*a)(g, p), (*b)(g, p));
  });
}

// A union with a rounded seam of the given radius.
template <typename Point>
Field<Point> blend(Field<Point> a, Field<Point> b, NodeId radius) {
  return make_field<Point>(
      [a = std::move(a), b = std::move(b), radius](Graph& g, const Point& p) {
        return detail::smooth_min(g, (*a)(g, p), (*b)(g, p), radius);
      });
}

// Grows the surface outwards by `distance`, or shrinks it if negative.
template <typename Point>
Field<Point> offset(Field<Point> field, NodeId distance) {
  return make_field<Point>([field = std::move(field), distance](Graph& g, const Point& p) {
    return g.binary(Op::Subtract, (*field)(g, p), distance);
  });
}

}  // namespace caliper
