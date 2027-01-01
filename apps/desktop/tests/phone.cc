// Does what a phone does to connect to a computer, for the tests.
// Usage: mandua_phone <code> <folder>. Writes the number to type there.
#include <exception>
#include <iostream>

#include "mandua/sync/joiner.h"
#include "mandua/sync/pairing.h"

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  try {
    mandua::sync::PairingVisit visit(mandua::sync::ReadPairingCode(argv[1]));
    std::cout << visit.Ask("Pixel 9") << std::endl;
    const auto joiner = visit.Enter(argv[2]);
    return joiner ? 0 : 1;
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
