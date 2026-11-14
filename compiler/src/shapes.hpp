#pragma once

#include <functional>
#include <memory>

#include "ir.hpp"

namespace caliper {

// The point at which a distance is being computed, as graph nodes.
struct Coords {
  NodeId x;
  NodeId y;
  NodeId z;
};

// A shape is a recipe: given a point, it adds the nodes computing the signed distance
// from that point to its surface and returns the result. Transforms work by handing
// the wrapped shape a different point, so no shape needs to know how it was placed.
using DistanceFn = std::function<NodeId(Graph&, const Coords&)>;
using Shape = std::shared_ptr<const DistanceFn>;

// Scalar arguments are graph nodes, so any of them may depend on a `param`.
// Lengths are in millimetres and angles in radians.

// Primitives. A sphere is centred on the origin. A box and a cylinder are centred in
// x and y and sit on the plane z = 0, the way a part sits on a print bed.
Shape sphere(NodeId radius);
Shape box(NodeId size_x, NodeId size_y, NodeId size_z);
Shape cylinder(NodeId radius, NodeId height);
Shape empty();  // a shape with no points

// Combinations
Shape unite(Shape a, Shape b);
Shape subtract(Shape a, Shape b);
Shape intersect(Shape a, Shape b);
Shape blend(Shape a, Shape b, NodeId radius);  // union with a rounded seam

// Transforms
Shape move(Shape shape, NodeId dx, NodeId dy, NodeId dz);
Shape rotate_x(Shape shape, NodeId angle);
Shape rotate_y(Shape shape, NodeId angle);
Shape rotate_z(Shape shape, NodeId angle);
Shape scale(Shape shape, NodeId factor);

}  // namespace caliper
