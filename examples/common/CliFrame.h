#pragma once

#include <charconv>
#include <cstdint>
#include <string_view>

namespace tmp11x_cli {

inline std::uint32_t checksum(std::string_view text) {
  std::uint32_t value = 2166136261u;
  for (unsigned char byte : text) value = (value ^ byte) * 16777619u;
  return value;
}

template<class T>
bool decimal(std::string_view word, T& result) {
  if (word.empty() || (word.size() > 1 && word.front() == '0') ||
      word.substr(0, 2) == "-0") return false;
  const auto end = word.data() + word.size();
  const auto parsed = std::from_chars(word.data(), end, result);
  return parsed.ec == std::errc{} && parsed.ptr == end;
}

}  // namespace tmp11x_cli
