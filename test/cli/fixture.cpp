#include "Fixture.h"
#if TMP11X_CLI_DIRECT_PROGRAM
#include "S3ProgramExchange.h"
#include "esp/PartitionDouble.h"
#endif

#include <algorithm>
#include <iterator>
#include <charconv>
#include <cstdio>
#include <random>
#include <string_view>
#include <thread>
#include <utility>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <fcntl.h>
#include <io.h>
#else
#include <cerrno>
#include <fcntl.h>
#include <poll.h>
#include <unistd.h>
#endif

namespace {

int usage() {
#if TMP11X_CLI_PROGRAM_RESET
  constexpr auto options = "--protocol 2 --clock fixed --program-mask MASK --segment-action general-call-reset "
                           "--participants 75 --exclusive 1 [--first-use 1] [--reset-pair 1]";
#elif TMP11X_CLI_DIRECT_PROGRAM
  constexpr auto options = "--protocol 2 --clock fixed --program-mask MASK [--first-use 1] [--bench 1]";
#elif TMP11X_CLI_PROGRAM
  constexpr auto options = "--protocol 2 --program-mask MASK [--program-pair 1] [--session N]";
#elif TMP11X_CLI_SEGMENT
  constexpr auto options = "--protocol 2 --segment-action general-call-reset|alert-response [--session N]";
#elif TMP11X_CLI_SCRATCH
  constexpr auto options = "--protocol 2 --scratch-word N [--session N]";
#else
  constexpr auto options = "[--session N] [--protocol 1|2] [--boot-default 1] [--retained-temp 1] "
                           "[--short-at READ_NUMBER] [--clock fixed] [--stimulus continuous|shutdown] "
                           "[--stimulus-period-us US] [--profile closure --image-revision SHA --image-elf SHA256] "
                           "[--reset-image defaults] [--absent 1]";
#endif
  std::fprintf(stderr, "Fixture options: %s [--model MODEL]\n", options);
  return 2;
}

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

bool openOutput() {
#ifdef _WIN32
  const auto handle = GetStdHandle(STD_OUTPUT_HANDLE);
  DWORD mode = PIPE_NOWAIT;
  return GetFileType(handle) != FILE_TYPE_PIPE || SetNamedPipeHandleState(handle, &mode, nullptr, nullptr);
#else
  const int flags = fcntl(STDOUT_FILENO, F_GETFL);
  return flags >= 0 && fcntl(STDOUT_FILENO, F_SETFL, flags | O_NONBLOCK) == 0;
#endif
}

std::size_t send(void* user, const std::uint8_t* data, std::size_t size) {
#ifdef _WIN32
  DWORD sent{};
  if (WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), data, static_cast<DWORD>(size), &sent, nullptr)) return sent;
#else
  const auto sent = ::write(STDOUT_FILENO, data, size);
  if (sent >= 0) return static_cast<std::size_t>(sent);
  if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR) return 0;
#endif
  *static_cast<bool*>(user) = true;
  return 0;
}

// Timed input drives console campaigns in milliseconds. Once admitted, a
// capture has its own owner turns, even with no incoming request or TX space.
void service(tmp11x_cli::Cli& cli, cli_test::Fixture& fixture) {
  const auto wait = cli.traceWaitUs();
  if (wait && !fixture.liveClock) {
    fixture.advanceUs(*wait);
    fixture.traceReadUs = (45000000u + fixture.busHz - 1) / fixture.busHz;
  }
  cli.service();
  fixture.traceReadUs = 0;
}

bool flush(tmp11x_cli::Cli& cli, cli_test::Fixture& fixture) {
  bool failed = false;
  while (cli.pending()) {
    if (cli.drain(&failed, send) == 0) {
      if (failed) return false;
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
      service(cli, fixture);
    }
  }
  return true;
}

// Keep stdin open between requests. A bounded idle turn services the driver
// even when the pipe client is waiting for watch output or a job deadline.
int receive(std::uint8_t* bytes, unsigned capacity, bool& eof, bool waitForInput) {
#ifdef _WIN32
  const auto handle = GetStdHandle(STD_INPUT_HANDLE);
  if (GetFileType(handle) == FILE_TYPE_PIPE) {
    DWORD available{};
    if (!PeekNamedPipe(handle, nullptr, 0, nullptr, &available, nullptr)) {
      eof = GetLastError() == ERROR_BROKEN_PIPE;
      return eof ? 0 : -1;
    }
    if (!available) {
      if (waitForInput) std::this_thread::sleep_for(std::chrono::milliseconds(1));
      return 0;
    }
    if (available < capacity) capacity = static_cast<unsigned>(available);
  }
  const auto n = _read(_fileno(stdin), bytes, capacity);
#else
  pollfd input{STDIN_FILENO, POLLIN, 0};
  const auto ready = poll(&input, 1, waitForInput ? 1 : 0);
  if (ready == 0 || (ready < 0 && errno == EINTR)) return 0;
  if (ready < 0) return -1;
  const auto n = ::read(STDIN_FILENO, bytes, capacity);
  if (n < 0 && errno == EINTR) return 0;
#endif
  eof = n == 0;
  return static_cast<int>(n);
}

#if TMP11X_CLI_DIRECT_PROGRAM
struct BootPipe {
  std::size_t writeBytes(const char* bytes, std::size_t size) {
    bool failed = false;
    const auto n = send(&failed, reinterpret_cast<const std::uint8_t*>(bytes), size);
    return failed ? SIZE_MAX : n;
  }
  std::size_t readBytes(std::uint8_t* bytes, std::size_t size) {
    bool eof = false;
    const int n = receive(bytes, static_cast<unsigned>(size), eof, false);
    return eof || n < 0 ? SIZE_MAX : static_cast<std::size_t>(n);
  }
};

bool admit(std::optional<tmp11x_cli::S3ProgramExchange>& owner, tmp11x_cli::Platform& platform,
           bool firstUse) {
  using Boot = tmp11x_cli::S3ProgramExchange;
  const auto now = [] {
    const auto elapsed = std::chrono::steady_clock::now().time_since_epoch();
    return static_cast<std::uint32_t>(std::chrono::duration_cast<std::chrono::milliseconds>(elapsed).count());
  };
  BootPipe pipe;
  std::random_device random;
  const auto nonce = (std::uint64_t{random()} << 32) | random();
  owner.emplace(now(), nonce, cli_test::ProgramMedium::unit, platform.discoveryBinding->model,
                firstUse ? Boot::Enrollment::VERIFIED_CLEAN_FIRST_USE : Boot::Enrollment::UNKNOWN);
  while (owner->turn(pipe, now) == Boot::State::WAITING) {
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
  if (!owner->session() || owner->session() == platform.session) return false;
  platform.session = owner->session();
  platform.programStorage = owner->storage();
  return true;
}
#endif
}  // namespace

int main(int argc, char** argv) {
  TMP11x::Model model = TMP11x::Model::TMP117;
  std::string_view protocol;
  std::uint64_t session = 0;
  std::uint32_t shortAt = 0;
  bool live = true;
  std::string_view stimulus;
  std::uint32_t periodUs = 250000;
  bool retainedTemp = false;
  bool defaultsOnReset = false;
  bool bootDefault = false;
  bool closureProfile = false;
  const char* imageRevision = "host-fixture";
  const char* imageElf = "scripted";
  unsigned absent = 0;
#if TMP11X_CLI_PROGRAM
  std::uint16_t programMask = 0;
  bool pair = false;
#if TMP11X_CLI_DIRECT_PROGRAM
  bool firstUse = false, bench = false;
#if TMP11X_CLI_PROGRAM_RESET
  bool reset = false, listed = false, exclusive = false;
#endif
#endif
#elif TMP11X_CLI_SEGMENT
  std::string_view segmentAction;
#elif TMP11X_CLI_SCRATCH
  unsigned scratchWord = 0;
#endif
  for (int i = 1; i < argc; i += 2) {
    if (i + 1 >= argc) return usage();
    const std::string_view key = argv[i], value = argv[i + 1];
#if TMP11X_CLI_PROGRAM
    if (key == "--program-mask" && !programMask && positiveDecimal(value, programMask)) continue;
#if TMP11X_CLI_DIRECT_PROGRAM
#if TMP11X_CLI_PROGRAM_RESET
    if (key == "--segment-action" && !reset && value == "general-call-reset") { reset = true; continue; }
    if (key == "--participants" && !listed && value == tmp11x_cli::participants) { listed = true; continue; }
    if (key == "--exclusive" && !exclusive && value == "1") { exclusive = true; continue; }
    if (key == "--reset-pair" && !pair && value == "1") { pair = true; continue; }
#endif
    if (value == "1") {
      if (key == "--first-use" && !firstUse) { firstUse = true; continue; }
      if (key == "--bench" && !bench) { bench = true; continue; }
    }
#endif
    if (TMP11X_CLI_PROGRAM_FIXTURE && key == "--program-pair" && !pair && value == "1") {
      pair = true;
      continue;
    }
#elif TMP11X_CLI_SEGMENT
    if (key == "--segment-action" && segmentAction.empty()) {
      segmentAction = value;
      if (segmentAction != "general-call-reset" && segmentAction != "alert-response") return usage();
      continue;
    }
#elif TMP11X_CLI_SCRATCH
    if (key == "--scratch-word" && !scratchWord && positiveDecimal(value, scratchWord)) continue;
#endif
    if (key == "--protocol" && protocol.empty()) {
      protocol = value;
      if (protocol == "1" || protocol == "2") continue;
    }
    if (key == "--boot-default" && !bootDefault && value == "1") {
      bootDefault = true;
      continue;
    }
    if (key == "--image-revision" || key == "--image-elf") {
      if (key == "--image-revision") imageRevision = argv[i + 1];
      else imageElf = argv[i + 1];
      continue;
    }
    if (key == "--clock" && value == "fixed") {
      live = false;
      continue;
    }
    if (key == "--stimulus" && (value == "continuous" || value == "shutdown")) {
      stimulus = value;
      continue;
    }
    if (key == "--session" && positiveDecimal(value, session)) continue;
    if (key == "--short-at" && positiveDecimal(value, shortAt)) continue;
    if (key == "--absent" && positiveDecimal(value, absent)) continue;
    if (key == "--stimulus-period-us" && positiveDecimal(value, periodUs)) continue;
    if (key == "--model" && selectModel(value, model)) continue;
    if (key == "--retained-temp" && value == "1") retainedTemp = true;
    else if (key == "--profile" && value == "closure") closureProfile = true;
    else if (key == "--reset-image" && value == "defaults") defaultsOnReset = true;
    else return usage();
  }
  if (retainedTemp && protocol != "2") return usage();
  if (bootDefault && (protocol != "2" || TMP11X_CLI_PROGRAM || TMP11X_CLI_HAS_SEGMENT)) return usage();
#if TMP11X_CLI_PROGRAM
  if (protocol != "2" || retainedTemp || closureProfile || !programMask || !stimulus.empty() || defaultsOnReset) return usage();
#elif TMP11X_CLI_SEGMENT
  if (protocol != "2" || segmentAction.empty() || retainedTemp || closureProfile || !stimulus.empty() ||
      defaultsOnReset || absent || shortAt) return usage();
#elif TMP11X_CLI_SCRATCH
  if (protocol != "2" || retainedTemp || closureProfile || !scratchWord) return usage();
#endif
#if TMP11X_CLI_DIRECT_PROGRAM
  if (session || live || absent) return usage();
#if TMP11X_CLI_PROGRAM_RESET
  if (bench || !reset || !listed || !exclusive) return usage();
#endif
#ifdef _WIN32
  // Only the pipe branch of receive() can avoid a blocking CRT console read.
  if (GetFileType(GetStdHandle(STD_INPUT_HANDLE)) != FILE_TYPE_PIPE ||
      GetFileType(GetStdHandle(STD_OUTPUT_HANDLE)) != FILE_TYPE_PIPE) return 1;
#endif
#else
  if (!session) {
    std::random_device random;
    session = (std::uint64_t{random()} << 32) | random();
    if (!session) session = 1;
  }
#endif
#ifdef _WIN32
  if (_setmode(_fileno(stdin), _O_BINARY) < 0 || _setmode(_fileno(stdout), _O_BINARY) < 0) return 1;
#endif
  if (!openOutput()) return 1;
  const bool timedInput = closureProfile || stimulus == "continuous";
  cli_test::Fixture fixture(model, live && !timedInput, closureProfile || TMP11X_CLI_DIRECT_PROGRAM ? 0x4B : 0x48);
  if (retainedTemp) fixture.enableRetainedTemperature();
  fixture.shortAt = shortAt;
  fixture.absent = absent != 0;
  fixture.shotCounts = -128;
  // The host supplies a virtual millisecond clock before each input frame in
  // this fixture-only mode. One conversion completes per stimulus period
  // (default 250 ms), and CONFIG starts at AVG=1 with the matching CONV code
  // (CONV 2 when no code matches). Averaging blocks span several periods.
  constexpr std::uint32_t nominalUs[] = {15500, 125000, 250000, 500000, 1000000, 4000000, 8000000, 16000000};
  const auto match = std::find(std::begin(nominalUs), std::end(nominalUs), periodUs);
  const auto conv = match == std::end(nominalUs) ? 2u : static_cast<unsigned>(match - std::begin(nominalUs));
  std::uint32_t timestamp = 0;
  unsigned clockBytes = 0;
  if (timedInput) {
    fixture.chip.words[1] = static_cast<std::uint16_t>(conv << 7);
    fixture.chip.words[7] = 0;
    fixture.periodUs = periodUs;
    fixture.advanceClock = true;
  } else if (stimulus == "shutdown") {
    fixture.chip.applyConfigWord(1u << 10);
    // Allow FIRST_ACK to elapse in deterministic v2 adoption transcripts.
    fixture.advanceClock = protocol == "2" && !live;
  }
  if (defaultsOnReset) {
    // An addressed reset reloads the factory profile: continuous 1 s cycle, AVG 8, default limits, zero offset.
    auto image = fixture.chip.words;
    image[1] = 0x0220;
    image[2] = 0x6000;
    image[3] = 0x8000;
    image[7] = 0;
    fixture.resetImage = image;
    // V2 can witness a reload before the first observation or volatile write.
    if (protocol == "2") {
      fixture.chip.loadResetImage(image);
      // Exercise the normal room-temperature soak window on the timed fixture.
      if (stimulus == "continuous") fixture.shotCounts = fixture.stimulusCounts = 3200;
    }
  }
  if (closureProfile) {
    fixture.busHz = 400000;
    fixture.profileCadence = true;
    fixture.periodUs = 15500;
    fixture.chip.words[1] = 0x0220;
    fixture.chip.words[2] = 0x6000;
    fixture.chip.words[3] = 0x8000;
  }
#if TMP11X_CLI_PROGRAM
  // Both the requested and restored stored CONFIG must start in shutdown.
  fixture.chip.words[1] |= 0x0400;
#if TMP11X_CLI_PROGRAM_RESET
  fixture.enableReset(fixture.config);
#endif
  if (!fixture.enableProgram(programMask)) return 2;
#if TMP11X_CLI_PROGRAM_RESET
  // Match S3 startup invalidation for the paired port replay only.
  if (pair && !fixture.device.invalidateDeviceState().ok()) return 2;
#endif
#if TMP11X_CLI_PROGRAM_FIXTURE || TMP11X_CLI_PROGRAM_RESET
  fixture.armRestoration = pair;
#endif
  fixture.advanceClock = true;
#elif TMP11X_CLI_SEGMENT
  if (!fixture.enableSegment(segmentAction)) return 2;
  fixture.advanceClock = true;
#elif TMP11X_CLI_SCRATCH
  if (!fixture.enableScratch(scratchWord)) return 2;
  fixture.advanceClock = true;
#endif
  if (bootDefault) {
    // Both board entry points bind TMP117 before a caller selects the BOM.
    // Leave the emulated part and its identity unchanged.
    auto initial = fixture.config;
    initial.model = TMP11x::Model::TMP117;
    if (!fixture.device.bind(initial).ok()) return 2;
  }
  auto platform = fixture.platform(session);
  if (protocol == "2") platform.protocol = tmp11x_cli::Protocol::V2;
  if (closureProfile) {
    // The test transport emulates the selected image's boot announcement.
    platform.firmware = imageRevision;
    platform.build = imageElf;
    platform.target = "esp32s3";
  }
#if TMP11X_CLI_DIRECT_PROGRAM
  // Blank partition at process creation only. A controller reset below keeps
  // the same powered sensor and partition and cannot authorize enrollment.
  resetS3Flash(cli_test::ProgramMedium::unit, model);
  std::optional<tmp11x_cli::S3ProgramExchange> owner;
  if (!admit(owner, platform, firstUse)) return 1;
  unsigned cycles = 0;
  bool boundary = true;
#endif
  std::optional<tmp11x_cli::Cli> console;
  console.emplace(fixture.device, platform);
  if (!flush(*console, fixture)) return 1;
  std::uint8_t input[64];
  std::size_t next = 0, count = 0;
  bool eof = false;
  while (!eof) {
    if (next == count) {
      int n;
#if defined(_WIN32) && TMP11X_CLI_PROGRAM
      // Only a host request advances a manual PROGRAM job. Waiting on
      // its pipe avoids paying a Windows timer tick for every poll and
      // counter request. Boot, watches and automatic jobs still need turns.
      const auto& device = fixture.successor ? *fixture.successor : fixture.device;
      if (!fixture.liveClock && device.operationActive() &&
          device.getOperationSnapshot().kind == TMP11x::OperationKind::PROGRAM &&
          GetFileType(GetStdHandle(STD_INPUT_HANDLE)) == FILE_TYPE_PIPE) {
        n = _read(_fileno(stdin), input, sizeof(input));
        eof = n == 0;
      } else
#endif
      {
        // A fixed-clock capture already has a scheduled owner turn to service.
        n = receive(input, sizeof(input), eof, fixture.liveClock || !console->traceWaitUs());
      }
      if (n < 0) return 1;
      next = 0;
      count = static_cast<std::size_t>(n);
    }
#if TMP11X_CLI_DIRECT_PROGRAM
    // Out-of-band events on the explicitly selected native bench only.
    // The test driver waits for acknowledgement before sending another byte.
    if (bench && boundary && next < count && input[next] < 3) {
      if (count != next + 1 || !input[next]) return 1;
      const auto event = input[next++];
      if (event == 1) {
        console.reset();
        if (!fixture.replaceController() || !admit(owner, platform, false)) return 1;
        console.emplace(*fixture.successor, platform);
        if (!flush(*console, fixture)) return 1;
      } else {
        if (!fixture.successor || cycles >= 2 || (fixture.chip.words[4] & 0xC000) != 0x8000) return 1;
        fixture.chip.powerOn();
        if (++cycles == 1) {
          fixture.chip.armSession(programMask);
          fixture.shutdownArmed = true;
        }
        bool failed = false;
        if (send(&failed, &event, 1) != 1) return 1;
      }
      continue;
    }
#endif
    auto& cli = *console;
    while (timedInput && next < count && clockBytes < 4) {
      timestamp |= std::uint32_t{input[next++]} << (8 * clockBytes++);
      if (clockBytes == 4) {
        // Device time is host time plus the time blocking operations spent
        // reading the clock, so it stays monotonic and never absorbs host sleeps.
        // While a firmware trace owns the device, only its independent
        // microsecond clock drives the stimulus. A page request cannot
        // advance a poll or manufacture a missed slot.
        if (!cli.traceWaitUs()) {
          fixture.tick = timestamp + fixture.advanced;
          fixture.stimulate();
        }
      }
    }
    if (next < count) {
      auto end = input + count;
      if (timedInput) {
        const auto lf = std::find(input + next, end, '\n');
        if (lf != end) end = lf + 1;
      }
      const auto used = cli.feed(input + next, static_cast<std::size_t>(end - (input + next)));
      next += used;
#if TMP11X_CLI_DIRECT_PROGRAM
      if (used) boundary = input[next - 1] == '\n';
#endif
      if (timedInput && used && input[next - 1] == '\n') {
        clockBytes = timestamp = 0;
      }
    }
    if (!eof) service(cli, fixture);
    // An idle turn sleeps about one host timer tick, while each service advances
    // the virtual clock by about 1 ms. Run extra owner turns when idle in that
    // mode, as a firmware loop would, so jobs and watches keep progressing.
    for (unsigned turn = 0; timedInput && next == count && turn < 15 && !eof && !cli.pending(); ++turn) {
      service(cli, fixture);
    }
    if (!flush(cli, fixture)) return 1;
#if TMP11X_CLI_PROGRAM_FIXTURE
    if (fixture.restart.request && !fixture.successor) {
      // The fixture process is the continuity witness. Neither a new
      // executable nor a matching device ID can attach to this handoff.
      console.reset();
      if (!fixture.replaceController()) return 1;
      platform.session = session == UINT64_MAX ? 1 : session + 1;
      console.emplace(*fixture.successor, platform);
      if (!flush(*console, fixture)) return 1;
    }
#endif
    fixture.bus.trace.clear();
  }
  console->endInput();
  return flush(*console, fixture) ? 0 : 1;
}
