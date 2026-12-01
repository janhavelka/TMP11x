#include "Fixture.h"

#include <charconv>
#include <cstdio>
#include <random>
#include <string_view>
#include <utility>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

namespace {

template<class T>
bool positiveDecimal(std::string_view text, T& value) {
  const auto end = text.data() + text.size();
  const auto result = std::from_chars(text.data(), end, value);
  return result.ec == std::errc{} && result.ptr == end && value != 0;
}

bool selectModel(std::string_view text, TMP11x::Model& model) {
  using TMP11x::Model;
  constexpr std::pair<std::string_view, Model> choices[] = {
    {"TMP116", Model::TMP116}, {"TMP116N", Model::TMP116N}, {"TMP117", Model::TMP117},
    {"TMP117M", Model::TMP117M}, {"TMP117N", Model::TMP117N}, {"TMP119", Model::TMP119}
  };
  for (const auto& choice : choices) {
    if (text == choice.first) {
      model = choice.second;
      return true;
    }
  }
  return false;
}

std::size_t send(void*, const std::uint8_t* data, std::size_t size) {
  return std::fwrite(data, 1, size, stdout);
}

bool flush(tmp11x_cli::Cli& cli) {
  while (cli.pending()) {
    if (cli.drain(nullptr, send) == 0) return false;
  }
  return std::fflush(stdout) == 0;
}
}  // namespace

int main(int argc, char** argv) {
  TMP11x::Model model = TMP11x::Model::TMP117;
  std::uint64_t session = 0;
  std::uint32_t shortAt = 0;
  for (int i = 1; i < argc; i += 2) {
    const std::string_view key = argv[i];
    if (i + 1 >= argc ||
        !((key == "--session" && positiveDecimal(argv[i + 1], session)) ||
          (key == "--short-at" && positiveDecimal(argv[i + 1], shortAt)) ||
          (key == "--model" && selectModel(argv[i + 1], model)))) {
      std::fputs("usage: tmp11x_cli_fixture [--session N] [--model MODEL] [--short-at READ_NUMBER]\n", stderr);
      return 2;
    }
  }
  if (!session) {
    std::random_device random;
    session = (std::uint64_t{random()} << 32) | random();
    if (!session) session = 1;
  }
#ifdef _WIN32
  if (_setmode(_fileno(stdin), _O_BINARY) < 0 || _setmode(_fileno(stdout), _O_BINARY) < 0) return 1;
#endif
  cli_test::Fixture fixture(model);
  fixture.shortAt = shortAt;
  tmp11x_cli::Cli cli(fixture.device, fixture.platform(session));
  if (!flush(cli)) return 1;
  int value;
  while ((value = std::fgetc(stdin)) != EOF) {
    const auto byte = static_cast<std::uint8_t>(value);
    if (cli.feed(&byte, 1) != 1) return 1;
    if (cli.pending() && !flush(cli)) return 1;
    // Keep only per-request trace storage in this long-lived process.
    fixture.bus.trace.clear();
  }
  if (std::ferror(stdin)) return 1;
  cli.endInput();
  return flush(cli) ? 0 : 1;
}
