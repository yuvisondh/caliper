#include <catch2/catch_test_macros.hpp>

#include "version.hpp"

TEST_CASE("version is reported") {
  REQUIRE_FALSE(caliper::version().empty());
}
