#include "mesh.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <unordered_map>

#include "tape.hpp"

namespace caliper {
namespace {

Point operator+(Point a, Point b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
Point operator-(Point a, Point b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
Point operator*(Point a, double s) { return {a.x * s, a.y * s, a.z * s}; }
double dot(Point a, Point b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
Point cross(Point a, Point b) {
  return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

// The position of a cell, or of its lowest corner, counted in cells.
struct GridIndex {
  std::int64_t x = 0;
  std::int64_t y = 0;
  std::int64_t z = 0;

  GridIndex plus(int dx, int dy, int dz) const { return {x + dx, y + dy, z + dz}; }
  std::uint64_t key() const {
    return static_cast<std::uint64_t>(x) << 42 | static_cast<std::uint64_t>(y) << 21 |
           static_cast<std::uint64_t>(z);
  }
};

struct Grid {
  Point origin;
  double cell = 0.0;

  Point corner(GridIndex i) const {
    return origin + Point{static_cast<double>(i.x), static_cast<double>(i.y),
                          static_cast<double>(i.z)} *
                        cell;
  }
};

// Splits every cell into eight and keeps the ones the surface may pass through.
// Interval arithmetic proves the rest are entirely inside or outside, which is what
// makes it possible to search a huge volume for a small part.
std::vector<GridIndex> refine(Tape& tape, const std::vector<GridIndex>& cells, const Grid& half) {
  std::vector<GridIndex> kept;
  // Rounding could make a bound a hair too tight. The slack keeps such cells.
  const double slack = half.cell * 1e-6;
  for (const GridIndex& cell : cells) {
    for (int part = 0; part < 8; ++part) {
      const GridIndex child{cell.x * 2 + (part & 1), cell.y * 2 + (part >> 1 & 1),
                            cell.z * 2 + (part >> 2 & 1)};
      const Interval range = tape.over(half.corner(child), half.corner(child.plus(1, 1, 1)));
      if (range.low <= slack && range.high >= -slack) kept.push_back(child);
    }
  }
  return kept;
}

Box box_around(const std::vector<GridIndex>& cells, const Grid& grid) {
  Box box{grid.corner(cells.front()), grid.corner(cells.front())};
  for (const GridIndex& cell : cells) {
    const Point low = grid.corner(cell);
    const Point high = grid.corner(cell.plus(1, 1, 1));
    box.low = {std::min(box.low.x, low.x), std::min(box.low.y, low.y), std::min(box.low.z, low.z)};
    box.high = {std::max(box.high.x, high.x), std::max(box.high.y, high.y),
                std::max(box.high.z, high.z)};
  }
  return box;
}

double longest_side(const Box& box) {
  const Point size = box.high - box.low;
  return std::max({size.x, size.y, size.z});
}

// Where the surface crosses one grid edge, and which way it faces there.
struct Crossing {
  GridIndex start;
  int axis = 0;
  bool starts_inside = false;
  Point position;
  Point normal;
};

class Contour {
 public:
  explicit Contour(const Grid& grid) : grid_(grid) {}

  // Places the vertices of some cells. `tape` only has to be right near those cells.
  void add(Tape& tape, const std::vector<GridIndex>& cells) {
    tape_ = &tape;
    for (const GridIndex& cell : cells) place_vertex(cell);
  }

  // Joins the vertices into a surface, once every cell has been added.
  Mesh finish() {
    for (const Crossing& crossing : crossings_) join_cells(crossing);
    return std::move(mesh_);
  }

 private:
  double corner_value(GridIndex corner) {
    const auto [entry, inserted] = corner_values_.try_emplace(corner.key(), 0.0);
    if (inserted) entry->second = tape_->at(grid_.corner(corner));
    return entry->second;
  }

  // Finds the point between a and b where the distance is zero, by the Illinois
  // variant of false position. Distances are close to linear, so it settles quickly.
  Point find_surface(Point a, double at_a, Point b, double at_b) {
    Point middle = a;
    for (int i = 0; i < 24; ++i) {
      middle = a + (b - a) * (at_a / (at_a - at_b));
      const double value = tape_->at(middle);
      if (std::abs(value) < grid_.cell * 1e-7) break;
      if ((value < 0.0) == (at_b < 0.0)) {
        b = middle;
        at_b = value;
        at_a *= 0.5;
      } else {
        a = middle;
        at_a = value;
        at_b *= 0.5;
      }
    }
    return middle;
  }

  Point normal_at(Point p) {
    const double e = grid_.cell * 1e-4;
    const auto slope = [&](Point step) { return tape_->at(p + step) - tape_->at(p - step); };
    const Point gradient{slope({e, 0, 0}), slope({0, e, 0}), slope({0, 0, e})};
    const double length = std::sqrt(dot(gradient, gradient));
    return length > 0.0 ? gradient * (1.0 / length) : Point{};
  }

  // The crossing on an edge whose ends are on different sides of the surface. Up to
  // four cells share an edge, so each one is computed once and remembered.
  const Crossing& crossing_on(GridIndex start, int axis, double at_start, double at_end) {
    const auto [entry, inserted] =
        crossing_ids_[axis].try_emplace(start.key(), crossings_.size());
    if (inserted) {
      const GridIndex end = start.plus(axis == 0, axis == 1, axis == 2);
      const Point position =
          find_surface(grid_.corner(start), at_start, grid_.corner(end), at_end);
      crossings_.push_back({start, axis, at_start < 0.0, position, normal_at(position)});
    }
    return crossings_[entry->second];
  }

  // Gives a cell the surface passes through one vertex, at the point that fits the
  // surface's position and direction on all of the cell's crossed edges. Where two or
  // three flat faces meet, that point is on the edge or corner itself.
  void place_vertex(GridIndex cell) {
    std::array<double, 8> values{};
    for (int i = 0; i < 8; ++i) values[i] = corner_value(cell.plus(i & 1, i >> 1 & 1, i >> 2 & 1));

    std::array<Crossing, 12> found;
    int count = 0;
    Point centre;
    for (int axis = 0; axis < 3; ++axis) {
      const int step = 1 << axis;
      for (int i = 0; i < 8; ++i) {
        if (i & step || (values[i] < 0.0) == (values[i | step] < 0.0)) continue;
        found[count] = crossing_on(cell.plus(i & 1, i >> 1 & 1, i >> 2 & 1), axis, values[i],
                                   values[i | step]);
        centre = centre + found[count].position;
        ++count;
      }
    }
    if (count == 0) return;
    centre = centre * (1.0 / count);

    // Least squares: find the offset d from the centre that minimises the distance to
    // every tangent plane. The small term on the diagonal keeps d short in directions
    // the planes do not pin down, such as along a flat face.
    Point row_x{0.01, 0, 0}, row_y{0, 0.01, 0}, row_z{0, 0, 0.01}, target;
    for (int i = 0; i < count; ++i) {
      const Point n = found[i].normal;
      row_x = row_x + n * n.x;
      row_y = row_y + n * n.y;
      row_z = row_z + n * n.z;
      target = target + n * dot(n, found[i].position - centre);
    }
    const Point yz = cross(row_y, row_z);
    const Point zx = cross(row_z, row_x);
    const Point xy = cross(row_x, row_y);
    const Point offset =
        (yz * target.x + zx * target.y + xy * target.z) * (1.0 / dot(row_x, yz));

    // Keep the vertex in its own cell so neighbouring triangles cannot fold over.
    const Point low = grid_.corner(cell);
    const Point high = grid_.corner(cell.plus(1, 1, 1));
    const Point fitted = centre + offset;
    vertex_ids_.emplace(cell.key(), static_cast<std::uint32_t>(mesh_.vertices.size()));
    mesh_.vertices.push_back({std::clamp(fitted.x, low.x, high.x),
                              std::clamp(fitted.y, low.y, high.y),
                              std::clamp(fitted.z, low.z, high.z)});
  }

  // Joins the vertices of the four cells around a crossed edge with two triangles.
  void join_cells(const Crossing& crossing) {
    const int u = (crossing.axis + 1) % 3;
    const int v = (crossing.axis + 2) % 3;
    const auto vertex = [&](int back_u, int back_v) {
      std::array<int, 3> back{};
      back[u] = -back_u;
      back[v] = -back_v;
      return vertex_ids_.at(crossing.start.plus(back[0], back[1], back[2]).key());
    };
    // Anticlockwise when looking back along the edge.
    std::array<std::uint32_t, 4> quad{vertex(1, 1), vertex(0, 1), vertex(0, 0), vertex(1, 0)};
    if (!crossing.starts_inside) std::swap(quad[1], quad[3]);

    // Split along the shorter diagonal, which avoids long thin triangles.
    const auto gap = [&](int i, int j) {
      const Point d = mesh_.vertices[quad[i]] - mesh_.vertices[quad[j]];
      return dot(d, d);
    };
    if (gap(0, 2) <= gap(1, 3)) {
      mesh_.triangles.push_back({quad[0], quad[1], quad[2]});
      mesh_.triangles.push_back({quad[0], quad[2], quad[3]});
    } else {
      mesh_.triangles.push_back({quad[1], quad[2], quad[3]});
      mesh_.triangles.push_back({quad[1], quad[3], quad[0]});
    }
  }

  Tape* tape_ = nullptr;
  Grid grid_;
  Mesh mesh_;
  std::vector<Crossing> crossings_;
  std::unordered_map<std::uint64_t, double> corner_values_;
  std::array<std::unordered_map<std::uint64_t, std::size_t>, 3> crossing_ids_;
  std::unordered_map<std::uint64_t, std::uint32_t> vertex_ids_;
};

void append_word(std::string& out, std::uint32_t word) {
  for (int shift = 0; shift < 32; shift += 8) out.push_back(static_cast<char>(word >> shift & 0xff));
}

void append_point(std::string& out, Point p) {
  for (const double value : {p.x, p.y, p.z}) {
    append_word(out, std::bit_cast<std::uint32_t>(static_cast<float>(value)));
  }
}

}  // namespace

std::optional<Box> find_bounds(const Graph& graph, NodeId root,
                               std::span<const double> parameters) {
  Tape tape{graph, root, parameters};
  Grid grid{{-kMeshReach, -kMeshReach, -kMeshReach}, 2.0 * kMeshReach};
  std::vector<GridIndex> cells{GridIndex{}};
  // Halve the cells until they are small next to the box they fill.
  for (int level = 0; level < 20; ++level) {
    grid.cell *= 0.5;
    cells = refine(tape, cells, grid);
    if (cells.empty()) return std::nullopt;
    const Box box = box_around(cells, grid);
    if (grid.cell * 32.0 <= longest_side(box)) return box;
  }
  return box_around(cells, grid);
}

double default_cell(const Box& bounds) { return longest_side(bounds) / 100.0; }

Mesh triangulate(const Graph& graph, NodeId root, std::span<const double> parameters,
                 double cell) {
  Tape tape{graph, root, parameters};

  int levels = 0;
  while (std::ldexp(cell, levels) < 2.0 * kMeshReach) ++levels;
  const double side = std::ldexp(cell, levels);
  // Parts usually have faces at round coordinates such as z = 0. Shifting the grid by
  // an odd fraction of a cell keeps its corners off them, so signs are never in doubt.
  const Point origin = Point{-0.5, -0.5, -0.5} * side + Point{0.382, 0.417, 0.451} * cell;

  // Find the blocks of cells the surface passes through, then finish each one with a
  // tape cut down to the parts of the shape near it.
  constexpr int kBlockLevel = 3;  // blocks are 2^3 cells wide
  std::vector<GridIndex> blocks{GridIndex{}};
  for (int level = levels; level-- > kBlockLevel;) {
    blocks = refine(tape, blocks, Grid{origin, std::ldexp(cell, level)});
  }

  Contour contour{Grid{origin, cell}};
  const Grid block_grid{origin, std::ldexp(cell, kBlockLevel)};
  const Point margin = Point{1.0, 1.0, 1.0} * cell;  // slopes are measured just outside a cell
  for (const GridIndex& block : blocks) {
    tape.over(block_grid.corner(block) - margin, block_grid.corner(block.plus(1, 1, 1)) + margin);
    Tape local = tape.simplified();
    std::vector<GridIndex> cells{block};
    for (int level = kBlockLevel; level-- > 0;) {
      cells = refine(local, cells, Grid{origin, std::ldexp(cell, level)});
    }
    contour.add(local, cells);
  }
  return contour.finish();
}

std::string to_stl(const Mesh& mesh) {
  constexpr std::size_t kHeaderSize = 80;
  constexpr std::size_t kTriangleSize = 50;

  std::string out = "caliper, units: millimetres";
  out.reserve(kHeaderSize + 4 + mesh.triangles.size() * kTriangleSize);
  out.resize(kHeaderSize, ' ');
  append_word(out, static_cast<std::uint32_t>(mesh.triangles.size()));
  for (const auto& [i, j, k] : mesh.triangles) {
    const Point a = mesh.vertices[i];
    const Point b = mesh.vertices[j];
    const Point c = mesh.vertices[k];
    const Point normal = cross(b - a, c - a);
    const double length = std::sqrt(dot(normal, normal));
    append_point(out, length > 0.0 ? normal * (1.0 / length) : Point{});
    append_point(out, a);
    append_point(out, b);
    append_point(out, c);
    out.append(2, '\0');  // unused attribute field
  }
  return out;
}

}  // namespace caliper
