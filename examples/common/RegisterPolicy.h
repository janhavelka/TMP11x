#pragma once

#include <TMP11x/CommandTable.h>

namespace tmp11x_example {

// Keep the policy in the binding's function pointers. Two bindings on the
// same controller can have different maps, even at the same muxed address.
template<class Adapter, TMP11x::Model model, std::uint8_t bound, bool scratch>
TMP11x::Status writeAt(std::uint8_t address, const std::uint8_t* tx, std::size_t len,
                       std::uint32_t ms, void* user) {
  if (address != bound)
    return TMP11x::Status::Error(TMP11x::Err::INVALID_PARAM, "Address differs from write binding");
  if constexpr (scratch) return Adapter::template write<model, true>(address, tx, len, ms, user);
  return Adapter::template write<model>(address, tx, len, ms, user);
}

template<class Adapter, TMP11x::Model model, bool scratch>
TMP11x::I2cWriteFn boundWrite(std::uint8_t address) {
  switch (address) {
    case 0x48: return writeAt<Adapter, model, 0x48, scratch>;
    case 0x49: return writeAt<Adapter, model, 0x49, scratch>;
    case 0x4A: return writeAt<Adapter, model, 0x4A, scratch>;
    case 0x4B: return writeAt<Adapter, model, 0x4B, scratch>;
    default: return nullptr;
  }
}

template<class Adapter, TMP11x::Model model, bool scratch>
void setRegisters(TMP11x::Config& binding) {
  binding.i2cWrite = boundWrite<Adapter, model, false>(binding.i2cAddress);
  if constexpr (scratch) binding.i2cScratchWrite = boundWrite<Adapter, model, true>(binding.i2cAddress);
  binding.i2cWriteRead = Adapter::template writeRead<model>;
}

template<class Adapter, bool scratch = false>
void bindRegisters(TMP11x::Config& binding) {
  using TMP11x::Model;
  binding.i2cScratchWrite = nullptr;
  switch (binding.model) {
    case Model::TMP116: return setRegisters<Adapter, Model::TMP116, scratch>(binding);
    case Model::TMP116N: return setRegisters<Adapter, Model::TMP116N, scratch>(binding);
    case Model::TMP117: return setRegisters<Adapter, Model::TMP117, scratch>(binding);
    case Model::TMP117M: return setRegisters<Adapter, Model::TMP117M, scratch>(binding);
    case Model::TMP117N: return setRegisters<Adapter, Model::TMP117N, scratch>(binding);
    case Model::TMP119: return setRegisters<Adapter, Model::TMP119, scratch>(binding);
    default:
      binding.i2cWrite = nullptr;
      binding.i2cWriteRead = nullptr;
  }
}

// Called only for a complete word frame. The device API separately enforces
// startup, lock, profile and operation-specific guards.
template<TMP11x::Model model, bool scratch = false>
bool writable(const std::uint8_t* tx) {
  using namespace TMP11x::command;
  const auto access = accessFor(model, tx[0]);
  if constexpr (scratch) return tx[0] != eepromUnlock && access == Access::PROTECTED_WORD;
  if (access == Access::STABLE_CONFIG) {
    TMP11x::Capabilities caps{};
    return TMP11x::getCapabilities(model, caps).ok() && !(tx[2] & configReserved(caps.hasAddressedReset));
  }
  return access == Access::GUARDED_LIMIT || access == Access::GUARDED_OFFSET;
}

template<TMP11x::Model model>
bool readable(std::uint8_t pointer) {
  return TMP11x::command::accessFor(model, pointer) != TMP11x::command::Access::INVALID;
}

}  // namespace tmp11x_example
