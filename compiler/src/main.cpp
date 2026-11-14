#include <iostream>
#include <string_view>

#include "version.hpp"

int main(int argc, char** argv) {
  if (argc == 2 && std::string_view{argv[1]} == "--version") {
    std::cout << "caliper " << caliper::version() << '\n';
    return 0;
  }
  std::cerr << "usage: caliper --version\n";
  return 2;
}
