#include "../examples/arduino/Console.h"
#include "../examples/arduino/Observation.h"
#include "support/FakeTmp11xDevice.h"

#include <array>
#include <cstdio>
#include <cstdlib>

void testArduinoWire();

namespace {

#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "line %d: %s\n", __LINE__, #expr); std::abort(); } } while (false)

void fixedObservation() {
  using namespace TMP11x::test;
  FakeTmp11xBus bus;
  FakeTmp11xDevice first(TMP11x::Model::TMP117), second(TMP11x::Model::TMP117);
  first.words[0x0F] = 0xD117;
  first.words[0x01] = 0xA020;
  first.words[0x00] = 0xFF80;
  second.words[0x0F] = 0x3117;
  CHECK(bus.attach(0x48, first) && bus.attach(0x49, second));
  TMP11x::Config binding{};
  binding.i2cWrite = FakeTmp11xBus::write;
  binding.i2cWriteRead = FakeTmp11xBus::writeRead;
  binding.i2cUser = &bus;
  binding.model = TMP11x::Model::TMP117;
  binding.i2cAddress = 0x48;
  TMP11x::TMP11x primary, secondary;
  auto obs = tmp11x_arduino::observe(primary, binding);
  CHECK(obs.status.ok() && obs.identity.raw == 0xD117 && obs.identity.revision == 13);
  CHECK(obs.config && obs.config->raw == 0xA020 && obs.config->readClearMask == 0xE000);
  CHECK(obs.temperature && obs.temperature->signedCounts() == -128 && obs.temperature->readClearMask == 0x2000);
  CHECK(!obs.temperature->startupReady && obs.temperature->trust == TMP11x::ConfigTrust::UNKNOWN);
  CHECK(obs.possibleReadClearMask == 0);
  binding.i2cAddress = 0x49;
  obs = tmp11x_arduino::observe(secondary, binding);
  CHECK(obs.status.ok() && obs.identity.revision == 3 && obs.temperature);
  CHECK(bus.trace.size() == 6);
  constexpr std::array<unsigned, 3> pointers{15, 1, 0};
  for (std::size_t i = 0; i < bus.trace.size(); ++i) {
    const auto& frame = bus.trace[i];
    CHECK(frame.address == (i < 3 ? 0x48 : 0x49) && frame.combinedRead);
    CHECK(frame.tx.size() == 1 && frame.tx[0] == pointers[i % 3] && frame.rxLen == 2);
  }
  CHECK(primary.healthSnapshot().totalSuccess == 0 && secondary.healthSnapshot().totalSuccess == 0);
  second.words[0x0F] = 0x0116;
  obs = tmp11x_arduino::observe(secondary, binding);
  CHECK(obs.status.is(TMP11x::Err::IDENTITY_MISMATCH) && obs.identity.raw == 0x0116);
  CHECK(!obs.config && !obs.temperature && bus.trace.size() == 7);
  CHECK(obs.possibleReadClearMask == 0);
  first.words[0x0F] = 0x1117;
  binding.i2cAddress = 0x48;
  const TransferOutcome shortRead{TMP11x::Status::Error(TMP11x::Err::I2C_SHORT_TRANSFER, "short", 1), 1, true};
  first.words[0x01] = 0xE020;
  bus.script.resize(1);
  bus.script.push_back(shortRead);
  obs = tmp11x_arduino::observe(primary, binding);
  CHECK(obs.status.is(TMP11x::Err::I2C_SHORT_TRANSFER) && obs.identity.raw == 0x1117);
  CHECK(!obs.config && !obs.temperature && obs.possibleReadClearMask == 0xE000);
  CHECK(bus.trace.size() == 9 && bus.trace.back().tx.at(0) == 1 && first.words[0x01] == 0x0020);
  bus.script.resize(2);
  bus.script.push_back(shortRead);
  obs = tmp11x_arduino::observe(primary, binding);
  CHECK(obs.status.is(TMP11x::Err::I2C_SHORT_TRANSFER) && obs.config && !obs.temperature);
  CHECK(obs.config->raw == 0x0020 && obs.possibleReadClearMask == 0x2000);
  CHECK(bus.trace.size() == 12 && bus.trace.back().tx.at(0) == 0);
}

struct Port {
  int remaining = 100;
  int room = 100;
  std::size_t writeLimit = 64;
  bool lost{};
  std::size_t accepted = 0;
  int available() const { return remaining; }
  int read() { return lost ? -1 : --remaining; }
  int availableForWrite() const { return room; }
  std::size_t write(const std::uint8_t*, std::size_t size) {
    const auto count = std::min(size, writeLimit);
    accepted += count;
    return count;
  }
};

void boundedConsole() {
  using namespace tmp11x_arduino;
  Port port;
  std::array<std::uint8_t, 100> bytes{};
  CHECK(readBytes(port, bytes.data(), bytes.size()) == 64 && bytes[0] == 99 && bytes[63] == 36);
  CHECK(readBytes(port, bytes.data(), 3) == 3 && bytes[2] == 33);
  CHECK(readBytes(port, bytes.data(), bytes.size()) == 33);
  // Count this drain as well, even when it makes room for another packet.
  port.remaining = 448;
  CHECK(readBytes(port, bytes.data(), bytes.size()) == 64);
  port.remaining = 449;
  CHECK(readBytes(port, bytes.data(), bytes.size()) == SIZE_MAX);
  CHECK(writeBytes(port, bytes.data(), bytes.size()) == 64);
  port.room = 3;
  CHECK(writeBytes(port, bytes.data(), bytes.size()) == 3);
  port.room = 0;
  CHECK(writeBytes(port, bytes.data(), bytes.size()) == 0 && port.accepted == 67);
  port.room = 64;
  port.writeLimit = 2;
  CHECK(writeBytes(port, bytes.data(), bytes.size()) == 2 && port.accepted == 69);
  port.writeLimit = 0;
  CHECK(writeBytes(port, bytes.data(), bytes.size()) == 0 && port.accepted == 69);
  port.room = port.remaining = -1;
  CHECK(writeBytes(port, bytes.data(), 2) == SIZE_MAX);
  CHECK(readBytes(port, bytes.data(), 2) == SIZE_MAX);
  port.remaining = 1;
  port.lost = true;
  CHECK(readBytes(port, bytes.data(), 2) == SIZE_MAX);
}

}  // namespace

int main() {
  testArduinoWire();
  fixedObservation();
  boundedConsole();
}
