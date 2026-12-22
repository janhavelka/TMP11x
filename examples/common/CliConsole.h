#pragma once

#include "Tmp11xCli.h"

namespace tmp11x_cli {

// USB Serial/JTAG can silently drop a packet (or its suffix) on overflow.
// As the only reader, count the bytes just drained plus those still queued.
// If another 64-byte packet might not have fit, retire the stream before
// feeding anything from this read. Leave room for a full 256-byte line and CRLF.
inline constexpr std::size_t usbRxCapacity = 512;
inline std::size_t checkedUsbRead(std::size_t drained, std::size_t queued) {
  return drained <= 64 && queued <= usbRxCapacity - 64 - drained ? drained : SIZE_MAX;
}

// Both USB backends retain the unconsumed input suffix across partial writes
// and service the owner even when the host stops receiving.
class CliConsole {
 public:
  /// Zero progress is normal backpressure. A count beyond the offered
  /// packet (including SIZE_MAX on transport failure) retires this stream.
  /// On false, stop servicing this session and retain any pending history.
  template<class Port>
  bool turn(Cli& cli, Port& port) {
    if (failed_) return false;
    if (offset_ == size_ && !cli.pending()) {
      size_ = port.readBytes(input_, sizeof(input_));
      if (size_ > sizeof(input_)) {
        failed_ = true;
        return false;
      }
      offset_ = 0;
    }
    offset_ += cli.feed(input_ + offset_, size_ - offset_);
    cli.service();
    struct Sink { Port& port; bool& failed; } sink{port, failed_};
    cli.drain(&sink, [](void* user, const std::uint8_t* bytes, std::size_t count) {
      auto& out = *static_cast<Sink*>(user);
      const std::size_t n = out.port.writeBytes(reinterpret_cast<const char*>(bytes), count);
      out.failed = n > count;
      return out.failed ? std::size_t{0} : n;
    });
    return !failed_;
  }

 private:
  std::uint8_t input_[64]{};
  std::size_t offset_{}, size_{};
  bool failed_{};
};

inline void formatImageDigest(const std::uint8_t (&digest)[32], char (&imageId)[65]) {
  constexpr char hex[] = "0123456789abcdef";
  for (std::size_t i = 0; i < sizeof(digest); ++i) {
    imageId[i * 2] = hex[digest[i] >> 4];
    imageId[i * 2 + 1] = hex[digest[i] & 15];
  }
  imageId[64] = 0;
}

}  // namespace tmp11x_cli
