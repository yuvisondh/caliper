#include "types.hpp"

#include <numbers>

namespace caliper {
namespace {

void append_power(std::string& out, std::string_view base, int exponent) {
  if (exponent == 0) return;
  if (!out.empty()) out += '*';
  out += base;
  if (exponent != 1) out += "^" + std::to_string(exponent);
}

std::string name(Dimension dimension) {
  if (dimension == kNumber) return "Number";
  if (dimension == kLength) return "Length";
  if (dimension == kAngle) return "Angle";
  if (dimension == Dimension{2, 0}) return "Area";
  if (dimension == Dimension{3, 0}) return "Volume";

  std::string out;
  append_power(out, "Length", dimension.length);
  append_power(out, "Angle", dimension.angle);
  return out;
}

}  // namespace

std::string name(const Type& type) {
  switch (type.kind) {
    case Type::Kind::Bool:
      return "Bool";
    case Type::Kind::Shape:
      return "Shape";
    case Type::Kind::Profile:
      return "Profile";
    case Type::Kind::Scalar:
      return name(type.dimension);
  }
  return "?";
}

std::optional<Type> type_named(std::string_view name) {
  if (name == "Number") return kNumberType;
  if (name == "Length") return kLengthType;
  if (name == "Angle") return kAngleType;
  if (name == "Area") return Type{Type::Kind::Scalar, Dimension{2, 0}};
  if (name == "Volume") return Type{Type::Kind::Scalar, Dimension{3, 0}};
  if (name == "Bool") return kBoolType;
  if (name == "Shape") return kShapeType;
  if (name == "Profile") return kProfileType;
  return std::nullopt;
}

Dimension dimension_of(Unit unit) {
  switch (unit) {
    case Unit::None:
      return kNumber;
    case Unit::Millimetre:
    case Unit::Centimetre:
    case Unit::Metre:
    case Unit::Inch:
      return kLength;
    case Unit::Degree:
    case Unit::Radian:
      return kAngle;
  }
  return kNumber;
}

double to_canonical(double value, Unit unit) {
  switch (unit) {
    case Unit::None:
    case Unit::Millimetre:
    case Unit::Radian:
      return value;
    case Unit::Centimetre:
      return value * 10.0;
    case Unit::Metre:
      return value * 1000.0;
    case Unit::Inch:
      return value * 25.4;
    case Unit::Degree:
      return value * std::numbers::pi / 180.0;
  }
  return value;
}

}  // namespace caliper
