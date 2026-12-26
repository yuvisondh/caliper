#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "ir.hpp"

namespace caliper {

// The surface of a shape as triangles. Corners are listed anticlockwise when seen from
// outside, so every triangle faces outwards.
struct Mesh {
  std::vector<Point> vertices;
  std::vector<std::array<std::uint32_t, 3>> triangles;
};

struct Box {
  Point low;
  Point high;
};

// Shapes are searched for within this distance of the origin along each axis, in mm.
inline constexpr double kMeshReach = 4096.0;

// The finest mesh allowed, in cells along the longest side of the shape.
inline constexpr double kMaxMeshCells = 1024.0;

// A box that contains the shape, a little larger than it needs to be. Absent if the
// shape is empty.
std::optional<Box> find_bounds(const Graph& graph, NodeId root,
                               std::span<const double> parameters);

// A cell size that suits a shape of this size: fine enough to look smooth, coarse
// enough that the file stays a few megabytes.
double default_cell(const Box& bounds);

// Turns the surface where the distance is zero into triangles, using dual contouring on
// a grid of cubes `cell` millimetres wide. Flat faces and sharp edges are reproduced
// exactly; details smaller than a cell may be lost.
//
// The result is closed: it has no holes or open edges.
Mesh triangulate(const Graph& graph, NodeId root, std::span<const double> parameters, double cell);

// The mesh as a binary STL file, the format 3D printing software reads.
std::string to_stl(const Mesh& mesh);

}  // namespace caliper
