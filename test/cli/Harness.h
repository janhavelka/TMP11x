#pragma once

#include "Fixture.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <string_view>
#include <vector>

namespace cli_test {

#define CHECK(condition) do { if (!(condition)) { \
  std::fprintf(stderr, "%s:%d: %s\n", __func__, __LINE__, #condition); std::exit(1); \
} } while (false)

// Independent wire encoder/checker. Tests send only bytes through the CLI.
inline std::string checksum(std::string_view text) {
  std::uint32_t hash = 2166136261u;
  for (unsigned char c : text) hash = (hash ^ c) * 16777619u;
  char result[9];
  std::snprintf(result, sizeof result, "%08x", static_cast<unsigned>(hash));
  return result;
}

inline std::string request(std::uint32_t id, const std::string& command, std::uint64_t session = 37,
                           tmp11x_cli::Protocol protocol = tmp11x_cli::Protocol::V1) {
  const auto body = (protocol == tmp11x_cli::Protocol::V2 ? "Q2 " : "Q1 ") +
                    std::to_string(session) + " " + std::to_string(id) + " " + command;
  return body + " *" + checksum(body) + "\n";
}

inline bool field(const std::string& output, const std::string& name, const std::string& value) {
  return output.find(" " + name + "=" + value + " ") != std::string::npos;
}

struct Recorder {
  std::string data;
  std::size_t writeLimit = 64;
  static std::size_t write(void* ctx, const std::uint8_t* src, std::size_t size) {
    auto& sink = *static_cast<Recorder*>(ctx);
    CHECK(size <= 64 && size != 0);
    size = std::min(size, sink.writeLimit);
    sink.data.append(reinterpret_cast<const char*>(src), size);
    return size;
  }
};

struct Harness {
  explicit Harness(TMP11x::Model model = TMP11x::Model::TMP117)
      : Harness(model, [](cli_test::Fixture& fixture) { return fixture.platform(37); }) {}

  template<class Setup>
  Harness(TMP11x::Model model, Setup setup, std::uint8_t address = 0x48)
      : f(model, false, address), platform(setup(f)), cli(f.device, platform) {
    banner = drain();
    CHECK(field(banner, "type", "session") && field(banner, "id", "null"));
    CHECK(f.bus.trace.empty() && f.counts.dataWrites == 0);
  }

  std::string drain(std::size_t limit = 64) {
    Recorder out{{}, limit};
    while (cli.pending()) CHECK(cli.drain(&out, Recorder::write) != 0);
    // A partial frame, unframed echo, prompt, reordered record or corrupted
    // success fails even if the response still contains the expected fields.
    for (std::size_t start = 0; start < out.data.size();) {
      const auto end = out.data.find('\n', start);
      CHECK(end != std::string::npos && end - start + 1 <= 1024);
      const auto line = out.data.substr(start, end - start);
      const auto trailer = line.rfind(" *");
      CHECK(trailer != std::string::npos && line.substr(trailer + 2) == checksum(line.substr(0, trailer)));
      const auto prefix = platform.protocol == tmp11x_cli::Protocol::V2 ? "R2 session=" : "R1 session=";
      CHECK(line.find(prefix + std::to_string(platform.session) + " ") == 0);
      CHECK(field(line, "seq", std::to_string(++sequence)));
      start = end + 1;
    }
    return out.data;
  }

  std::string send(std::string_view input, std::size_t chunk = 64) {
    std::string out;
    while (!input.empty()) {
      const auto n = cli.feed(reinterpret_cast<const std::uint8_t*>(input.data()), std::min(chunk, input.size()));
      CHECK(n > 0 && n <= std::min<std::size_t>(64, input.size()));
      input.remove_prefix(n);
      out += drain();
    }
    return out;
  }

  std::string run(const std::string& command) {
    const auto id = ++next;
    auto result = send(request(id, command, platform.session, platform.protocol));
    CHECK(field(result, "req", std::to_string(id)) && field(result, "type", "end"));
    return result;
  }

  cli_test::Fixture f;
  const tmp11x_cli::Platform platform;
  tmp11x_cli::Cli cli;
  unsigned sequence = 0;
  unsigned next = 0;
  std::string banner;
};

}  // namespace cli_test
