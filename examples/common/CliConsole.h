#pragma once

#include "Tmp11xCli.h"

namespace tmp11x_cli {

// Both USB backends retain the unconsumed input suffix across partial writes
// and service the owner even when the host stops receiving.
class CliConsole {
 public:
  template<class Port>
  void turn(Cli& cli, Port& port) {
    if (offset_ == size_ && !cli.pending()) {
      size_ = port.readBytes(input_, sizeof(input_));
      offset_ = 0;
    }
    offset_ += cli.feed(input_ + offset_, size_ - offset_);
    cli.service();
    cli.drain(&port, [](void* user, const std::uint8_t* bytes, std::size_t count) {
      return static_cast<Port*>(user)->writeBytes(reinterpret_cast<const char*>(bytes), count);
    });
  }

 private:
  std::uint8_t input_[64]{};
  std::size_t offset_{}, size_{};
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
