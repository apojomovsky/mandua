// Does what a computer does to connect a phone, for the tests on one.
// Usage: mandua_computer <folder>. Writes the link of its code, reads the
// number that the phone shows, and serves the notes until its input ends.
#include <chrono>
#include <iostream>
#include <string>
#include <thread>

#include "mandua/places.h"
#include "mandua/sync/phone_connection.h"

namespace {

using mandua::sync::PhoneStep;

bool Reaches(const mandua::sync::PhoneConnection& connection, PhoneStep step) {
  for (int i = 0; i < 1200; ++i) {
    const auto state = connection.State();
    if (!state.busy && !state.error.empty()) break;
    if (state.step == step && !state.busy) return true;
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
  }
  std::cerr << "It stays at: " << TextOf(connection.State()).title << ' '
            << connection.State().error << '\n';
  return false;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 2) return 2;
  mandua::SetPlaces(mandua::PlacesOfUser());
  const std::string passphrase = "correct horse battery";
  mandua::sync::PhoneConnection connection(argv[1]);
  connection.Create(passphrase, passphrase);
  if (!Reaches(connection, PhoneStep::kRecovery)) return 1;
  connection.ConfirmSaved();
  if (!Reaches(connection, PhoneStep::kCode)) return 1;
  // One that lasts as long as the phone needs.
  connection.Renew(/*typing=*/true);
  if (!Reaches(connection, PhoneStep::kCode)) return 1;
  std::cout << connection.State().link << std::endl;
  if (!Reaches(connection, PhoneStep::kNumber)) return 1;
  std::string number;
  std::getline(std::cin, number);
  connection.Enter(number);
  if (!Reaches(connection, PhoneStep::kDone)) return 1;
  std::cout << "connected" << std::endl;
  while (std::getline(std::cin, number)) {
  }
  return 0;
}
