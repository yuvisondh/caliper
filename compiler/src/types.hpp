#pragma once

#include <optional>
#include <string>
#include <string_view>

#include "token.hpp"

namespace caliper {

// The physical dimension of a number, as exponents of the two base dimensions.
// A length is {1, 0}, an area {2, 0}, an angle {0, 1} and a plain number {0, 0}.
// Angle is its own dimension so that adding a length to an angle is an error.
struct Dimension {
  int length = 0;
  int angle = 0;

  friend bool operator==(const Dimension&, const Dimension&) = default;
};

inline constexpr Dimension kNumber{0, 0};
inline constexpr Dimension kLength{1, 0};
inline constexpr Dimension kAngle{0, 1};

struct Type {
  enum class Kind { Scalar, Bool, Shape, Profile };

  Kind kind = Kind::Scalar;
  Dimension dimension;  // Scalar only

  friend bool operator==(const Type&, const Type&) = default;
};

inline constexpr Type kNumberType{Type::Kind::Scalar, kNumber};
inline constexpr Type kLengthType{Type::Kind::Scalar, kLength};
inline constexpr Type kAngleType{Type::Kind::Scalar, kAngle};
inline constexpr Type kBoolType{Type::Kind::Bool, {}};
inline constexpr Type kShapeType{Type::Kind::Shape, {}};
inline constexpr Type kProfileType{Type::Kind::Profile, {}};

// The name used in source code and error messages, e.g. "Length" or "Shape".
std::string name(const Type& type);

// The type a name in source code refers to, if there is one.
std::optional<Type> type_named(std::string_view name);

Dimension dimension_of(Unit unit);

// Converts a literal to the units used internally: millimetres and radians.
double to_canonical(double value, Unit unit);

}  // namespace caliper
