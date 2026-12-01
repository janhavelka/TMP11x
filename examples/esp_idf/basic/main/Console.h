#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace tmp11x_idf {

// One nonblocking endpoint call, at most one packet. The caller retains the
// unaccepted suffix. Stage 38 can attach these same hooks to the shared CLI.
template<class Port>
class Console {
 public:
  explicit Console(Port& port) : port_(port) {}
  std::size_t readBytes(std::uint8_t* out, std::size_t capacity) {
    if (!out || !capacity) return 0;
    return progress(port_.read(out, std::min(capacity, packet)));
  }
  std::size_t writeBytes(const char* data, std::size_t size) {
    if (!data || !size) return 0;
    return progress(port_.write(data, std::min(size, packet)));
  }
 private:
  static constexpr std::size_t packet = 64;
  static std::size_t progress(int count) { return count > 0 ? static_cast<std::size_t>(count) : 0; }
  Port& port_;
};

}  // namespace tmp11x_idf
