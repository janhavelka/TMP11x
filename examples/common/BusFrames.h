#pragma once

#include "RegisterPolicy.h"

namespace tmp11x_example {

// Each permission belongs to the owner of the physical segment.
struct BusFrames {
  bool generalCallReset{};
  bool alertResponse{};
  bool retainedTemperature{};
  bool scratchWrite{};
  bool sessionWrite{};

  constexpr bool matchesProgram(bool reset) const {
    return sessionWrite && !scratchWrite && !retainedTemperature && generalCallReset == reset && !alertResponse;
  }

  constexpr bool sessionOnly() const { return matchesProgram(false); }

  bool allowsWrite(WriteClass kind) const {
    return kind == WriteClass::ORDINARY || (kind == WriteClass::SCRATCH && scratchWrite) ||
           (kind == WriteClass::SESSION && sessionWrite);
  }

  bool allowsReceive(std::uint8_t address, std::size_t length) const {
    if (address == 0x0C) return alertResponse && length == 1;
    return retainedTemperature && TMP11x::isValidAddress(address) && length == 2;
  }
};

// A direct bus can serve several devices. Never apply a retained pointer
// callback to another sensor on the controller.
template<class Adapter, std::uint8_t bound>
TMP11x::Status receiveAt(std::uint8_t address, std::uint8_t* rx, std::size_t len,
                         std::size_t& received, std::uint32_t ms, void* user) {
  received = 0;
  if (address != bound && address != 0x0C) {
    return TMP11x::Status::Error(TMP11x::Err::INVALID_PARAM, "Address differs from binding");
  }
  return Adapter::receive(address, rx, len, received, ms, user);
}

template<class Adapter>
void bindFrames(TMP11x::Config& c, BusFrames enabled) {
  if ((enabled.scratchWrite || enabled.sessionWrite) && c.i2cUser) {
    bindRegisters<Adapter, true>(c);
    if (!enabled.scratchWrite) c.i2cScratchWrite = nullptr;
    if (!enabled.sessionWrite) c.i2cSessionWrite = nullptr;
  } else {
    bindRegisters<Adapter>(c);
  }
  c.i2cGeneralCall = nullptr;
  c.i2cReceive = nullptr;
  c.receiveScope = TMP11x::ReceiveScope::BOTH;
  if (!c.i2cUser || !c.i2cWrite || !c.i2cWriteRead || !TMP11x::isValidAddress(c.i2cAddress)) return;
  if (enabled.generalCallReset) c.i2cGeneralCall = Adapter::generalCall;
  if (!enabled.alertResponse && !enabled.retainedTemperature) return;
  if (!enabled.alertResponse) c.receiveScope = TMP11x::ReceiveScope::RETAINED_TEMP_ONLY;
  if (!enabled.retainedTemperature) c.receiveScope = TMP11x::ReceiveScope::ALERT_RESPONSE_ONLY;
  switch (c.i2cAddress) {
    case 0x48: c.i2cReceive = receiveAt<Adapter, 0x48>; break;
    case 0x49: c.i2cReceive = receiveAt<Adapter, 0x49>; break;
    case 0x4A: c.i2cReceive = receiveAt<Adapter, 0x4A>; break;
    case 0x4B: c.i2cReceive = receiveAt<Adapter, 0x4B>; break;
  }
}

// Neither pinned SDK identifies the NACK phase of a failed receive.
// Only an alert scan can encounter an expected but indistinguishable empty bus.
inline bool retireAfterTransfer(bool alert, TMP11x::Status result) {
  using TMP11x::Err;
  if (result.ok()) return false;
  return !alert || result.is(Err::I2C_TIMEOUT) || result.is(Err::I2C_BUS) || result.is(Err::BUSY);
}

}  // namespace tmp11x_example
