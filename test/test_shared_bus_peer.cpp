#include "../examples/shared_bus/Consumer.h"
#include "../examples/shared_bus/HostChannels.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {
using namespace tmp11x_shared;

#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "%s:%d: %s\n", __func__, __LINE__, #expr); std::abort(); } } while (false)

void cancelTmp102(bool afterTrigger) {
  HostChannels hw;
  SharedBus<HostChannels> bus(hw, 0x70, 1);
  Consumer<HostChannels> app(bus, {0x48, 0}, {0x48, 1});
  CHECK(app.bind() && app.start());
  const auto turn = [&] { app.poll(); hw.clockUs += 1000; };
  // Stop after its first CONFIG read, or after the one-shot CONFIG write.
  for (unsigned i = 0; i < 1000 && (hw.mask != 2 || hw.channels[1].shots != unsigned(afterTrigger)); ++i)
    turn();
  CHECK(hw.mask == 2 && hw.channels[1].shots == unsigned(afterTrigger));
  const auto before = bus.snapshot();
  if (!afterTrigger) CHECK(before.dataWrites == 0);
  app.cancel(1);
  const auto after = bus.snapshot();
  CHECK(before.muxWrites == after.muxWrites && before.dataWrites == after.dataWrites &&
        before.reads == after.reads && before.pointerWrites == after.pointerWrites && hw.mask == 2);
  for (unsigned i = 0; i < 1000 && !app.done(); ++i) turn();
  const auto& peer = app.receipt(1);
  CHECK(app.done() && !app.ok() && std::strcmp(peer.status, "CANCELLED") == 0);
  CHECK(peer.writePossible == afterTrigger && !peer.hasSample && !peer.freshConversion && !peer.timestampValid);
  CHECK(app.receipt(0).hasSample && app.receipt(0).timestampValid && app.receipt(0).freshConversion);
  CHECK(app.receipt(0).celsius == 25.0 && bus.snapshot().muxWrites == after.muxWrites + 1);
}

void peerFaultRetiresPrimary() {
  struct Fault : HostChannels {
    Status selectMask(const std::uint8_t*, int) {
      return Status::Error(TMP11x::Err::I2C_ERROR, "Selector failed", 259);
    }
  } hw;
  SharedBus<Fault> bus(hw, 0x70, 1);
  auto a = bus.binding({0x48, 0});
  auto b = bus.binding({0x48, 1});
  const auto primary = a.tmp117Config();
  const auto peer = b.tmp102Config();
  std::uint8_t rx[]{0xAA, 0x55};
  const auto readPeer = [&](std::uint8_t address, std::uint8_t ptr) {
    return peer.i2cWriteRead(address, &ptr, 1, rx, 2, 1000, peer.i2cUser);
  };
  CHECK(readPeer(0x49, 0).is(TMP1x2::Err::INVALID_CONFIG));
  CHECK(readPeer(0x48, 15).is(TMP1x2::Err::INVALID_PARAM));
  const std::uint8_t tempFrame[]{0, 0, 0};
  CHECK(peer.i2cWrite(0x48, tempFrame, 3, 1000, peer.i2cUser).is(TMP1x2::Err::INVALID_PARAM));
  CHECK(bus.snapshot().muxWrites == 0);
  const auto failed = readPeer(0x48, 0);
  CHECK(failed.is(TMP1x2::Err::I2C_ERROR) && failed.detail == 259);
  const std::uint8_t id = 15;
  CHECK(primary.i2cWriteRead(0x48, &id, 1, rx, 2, 1000, primary.i2cUser).is(TMP11x::Err::I2C_BUS));
  const auto counts = bus.snapshot();
  CHECK(counts.muxWrites == 1 && counts.dataWrites == 0 && counts.reads == 0);
  CHECK(rx[0] == 0xAA && rx[1] == 0x55);
}
}  // namespace

int main() {
  cancelTmp102(false);
  cancelTmp102(true);
  peerFaultRetiresPrimary();
}
