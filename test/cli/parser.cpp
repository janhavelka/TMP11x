#include "Fixture.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <string_view>
#include <vector>

namespace {

#define CHECK(condition) do { if (!(condition)) { \
  std::fprintf(stderr, "%s:%d: %s\n", __func__, __LINE__, #condition); std::exit(1); \
} } while (false)

// Independent wire encoder/checker. Tests send only bytes through the CLI.
std::string checksum(std::string_view text) {
  std::uint32_t hash = 2166136261u;
  for (unsigned char c : text) hash = (hash ^ c) * 16777619u;
  char result[9];
  std::snprintf(result, sizeof result, "%08x", static_cast<unsigned>(hash));
  return result;
}

std::string request(std::uint32_t id, const std::string& command, std::uint64_t session = 37) {
  const auto body = "Q1 " + std::to_string(session) + " " + std::to_string(id) + " " + command;
  return body + " *" + checksum(body) + "\n";
}

bool field(const std::string& output, const std::string& name, const std::string& value) {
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
  Harness(TMP11x::Model model, Setup setup)
      : f(model), platform(setup(f)), cli(f.device, platform) {
    const auto banner = drain();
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
      CHECK(line.find("R1 session=" + std::to_string(platform.session) + " ") == 0);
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
    auto result = send(request(id, command, platform.session));
    CHECK(field(result, "req", std::to_string(id)) && field(result, "type", "end"));
    return result;
  }

  cli_test::Fixture f;
  const tmp11x_cli::Platform platform;
  tmp11x_cli::Cli cli;
  unsigned sequence = 0;
  unsigned next = 0;
};

void fragmentationAndBackpressure() {
  const auto input = request(1, "identity");
  for (std::size_t split = 0; split < input.size(); ++split) {
    Harness h;
    CHECK(h.send(input.substr(0, split)).empty());
    CHECK(h.f.bus.trace.empty());
    CHECK(field(h.send(input.substr(split), 1), "status", "OK"));
    CHECK(h.f.bus.trace.size() == 1 && h.f.bus.trace[0].tx[0] == 15);
  }
  Harness h;
  auto burst = request(1, "identity") + request(2, "read");
  const auto* bytes = reinterpret_cast<const std::uint8_t*>(burst.data());
  const auto used = h.cli.feed(bytes, burst.size());
  CHECK(used == input.size() && h.f.counts.reads == 1);
  Recorder stalled{{}, 0};
  CHECK(h.cli.drain(&stalled, Recorder::write) == 0 && h.cli.pending());
  CHECK(h.cli.feed(bytes + used, burst.size() - used) == 0 && h.f.counts.reads == 1);
  CHECK(field(h.drain(1), "req", "1"));
  CHECK(field(h.send(burst.substr(used)), "req", "2") && h.f.counts.reads == 2);

  burst.clear();
  for (unsigned id = 3; id <= 130; ++id) burst += request(id, "read");
  const auto out = h.send(burst, burst.size());
  CHECK(std::count(out.begin(), out.end(), '\n') == 128 && h.f.counts.reads == 130);
}

void framingFailures() {
  Harness h;
  auto good = request(1, "identity");
  for (auto bad : {good.substr(0, 6) + std::string(1, '\0') + good.substr(6),
                   good.substr(0, 5) + good.substr(6),
                   good.substr(0, good.size() - 3) + "zz\n"}) {
    CHECK(field(h.send(bad), "type", "error"));
  }
  // The valid-looking suffix is never a separate command without a delimiter.
  std::uint32_t seed = 7943;
  for (unsigned i = 0; i < 160; ++i) {
    seed = seed * 1664525u + 1013904223u;
    const std::size_t length = i < 7 ? 253 + i : 257 + seed % 1731;
    const auto bad = std::string(length - good.size() + 1, 'X') + good;
    CHECK(field(h.send(bad, 1 + seed % 97), "type", "error"));
  }
  CHECK(h.send("Q1 37 ").empty());
  h.cli.inputLost();
  CHECK(field(h.send(good), "type", "error"));
  CHECK(field(h.send(request(1, "identity", 38)), "type", "error"));
  CHECK(h.f.bus.trace.empty());
  good.back() = '\r';
  CHECK(field(h.send(good + "\n"), "status", "OK"));
  CHECK(h.f.counts.reads == 1);
  CHECK(field(h.send(good), "type", "error") && h.f.counts.reads == 1);
  auto partial = request(2, "read");
  partial.pop_back();
  CHECK(h.send(partial).empty());
  h.cli.endInput();
  CHECK(field(h.drain(), "type", "error") && h.f.counts.reads == 1);
}

void exactCapacity() {
  for (std::size_t length : {255u, 256u, 257u}) {
    Harness h;
    const auto overhead = request(1, "read ").size() - 1;
    const auto input = request(1, "read " + std::string(length - overhead, 'a'));
    CHECK(input.size() == length + 1);
    const auto output = h.send(input);
    if (length <= 256) {
      CHECK(field(output, "type", "end") && field(output, "status", "INVALID_PARAM"));
    } else {
      CHECK(field(output, "type", "error"));
    }
    CHECK(h.f.bus.trace.empty() && field(h.send(request(2, "read")), "status", "OK"));
  }
}

void localRefusalsAndCache() {
  Harness h;
  for (auto cmd : {"help", "version", "model", "addr", "caps", "health", "settings", "jobs", "bus", "xfer"}) {
    const auto result = h.run(cmd);
    CHECK(field(result, "status", "OK") && field(result, "id", "null"));
  }
  for (auto cmd : {"begin --startup 0", "recover --startup 100", "invalidate 1", "bind TMP118 0x48",
                   "mode oneshot", "avg 3", "read --force", "model TMP116", "temp", "fresh"}) {
    CHECK(field(h.run(cmd), "status", "INVALID_PARAM"));
  }
  CHECK(field(h.run("read --fresh"), "status", "NOT_INITIALIZED"));
  CHECK(field(h.run("latest"), "status", "MEASUREMENT_NOT_READY"));
  CHECK(h.f.bus.trace.empty());
  // An owner initializes explicitly, then a managed read publishes a sample.
  h.f.advanceClock = true;
  CHECK(h.f.device.begin().ok());
  h.f.advanceClock = false;
  const auto observed = h.run("read");
  CHECK(field(observed, "counts", "-128") && field(observed, "status", "OK"));
  const auto size = h.f.bus.trace.size();
  h.f.chip.words[0] = 123;
  h.f.tick += 1000;
  const auto cached = h.run("latest");
  CHECK(field(cached, "counts", "-128") && field(cached, "fresh", "0") && h.f.bus.trace.size() == size);
  CHECK(field(h.run("read --fresh"), "status", "MEASUREMENT_NOT_READY"));
  h.f.chip.words[1] |= 0x2000;
  const auto writes = h.f.counts.dataWrites;
  const auto fresh = h.run("read --fresh");
  CHECK(field(fresh, "status", "OK") && field(fresh, "source", "CONTINUOUS_FRESH"));
  CHECK(field(fresh, "fresh", "1") && field(fresh, "counts", "123") && h.f.counts.dataWrites == writes);
  const auto reads = h.f.counts.reads;
  CHECK(field(h.run("latest"), "source", "CONTINUOUS_FRESH") && h.f.counts.reads == reads);

  const auto sampleTime = h.f.tick;
  const auto generation = h.f.device.getSettingsSnapshot().verifiedGeneration;
  h.f.tick += 25;
  h.f.shortAt = reads + 1;
  const auto failed = h.run("read");
  CHECK(field(failed, "status", "I2C_SHORT_TRANSFER") && field(failed, "raw", "null") &&
        field(failed, "at", "null") && field(failed, "possible_cleared", "8192"));
  const auto history = h.run("latest");
  CHECK(field(history, "raw", "123") && field(history, "counts", "123") && field(history, "fresh", "1"));
  CHECK(field(history, "at", std::to_string(sampleTime)) && field(history, "age_ms", "25"));
  CHECK(field(history, "trust", "VERIFIED") && field(history, "generation", std::to_string(generation)));
  CHECK(field(history, "source", "CONTINUOUS_FRESH") && field(history, "cleared", "0"));
  h.f.config.i2cAddress = 0x49;
  CHECK(h.f.device.bind(h.f.config).ok());
  const auto rebound = h.run("latest");
  CHECK(field(rebound, "status", "MEASUREMENT_NOT_READY") && field(rebound, "id", "null") &&
        field(rebound, "addr", "73") && field(rebound, "raw", "null"));
  CHECK(h.f.counts.reads == reads + 1 && h.f.counts.dataWrites == writes);
}

void shadowMapsAndEffects() {
  using TMP11x::Model;
  for (auto model : {Model::TMP116, Model::TMP116N, Model::TMP117, Model::TMP117M, Model::TMP117N, Model::TMP119}) {
    Harness h(model);
    const bool four = model == Model::TMP116 || model == Model::TMP116N;
    CHECK(field(h.run("caps"), "eeprom_words", four ? "4" : "3"));
    const auto word = h.run("read");
    CHECK(field(word, "raw", "65408") && field(word, "counts", "-128") && field(word, "cleared", "8192"));
    CHECK(h.f.chip.words[1] == 0xc000 && field(h.run("latest"), "status", "MEASUREMENT_NOT_READY"));
    const auto config = h.run("status");
    CHECK(field(config, "raw", "49152") && field(config, "cleared", "57344") && h.f.chip.words[1] == 0);
    const auto start = h.f.bus.trace.size();
    CHECK(field(h.run("eeprom"), "status", "OK"));
    const std::vector<std::uint8_t> expected = four ? std::vector<std::uint8_t>{15, 4, 5, 6, 7, 8}
                                                   : std::vector<std::uint8_t>{15, 4, 5, 6, 8};
    CHECK(h.f.bus.trace.size() == start + expected.size());
    for (std::size_t i = 0; i < expected.size(); ++i) {
      const auto& trace = h.f.bus.trace[start + i];
      CHECK(trace.combinedRead && trace.address == 0x48 && trace.tx == std::vector<std::uint8_t>{expected[i]});
    }
    const auto beforeDiscover = h.f.bus.trace.size();
    CHECK(field(h.run("discover"), "status", "OK"));
    CHECK(h.f.bus.trace.size() == beforeDiscover + 1 && h.f.bus.trace.back().tx[0] == 15 &&
          h.f.bus.trace.back().address == 0x48);
    CHECK(h.f.counts.dataWrites == 0 && h.f.counts.reads == h.f.bus.trace.size());
  }
  for (auto cmd : {"dump", "eeprom"}) {
    Harness mismatch;
    mismatch.f.chip.words[15] = 0xffff;
    CHECK(field(mismatch.run(cmd), "status", "IDENTITY_MISMATCH"));
    CHECK(mismatch.f.bus.trace.size() == 1 && mismatch.f.bus.trace[0].tx[0] == 15);
    Harness partial;
    partial.f.shortAt = 3;
    const auto result = partial.run(cmd);
    CHECK(field(result, "status", "I2C_SHORT_TRANSFER") && field(result, "type", "row"));
    CHECK(partial.f.bus.trace.size() == 3 && partial.f.counts.dataWrites == 0);
    CHECK(field(partial.run("xfer"), "pointer_writes", "3") && field(partial.run("xfer"), "reads", "3"));
  }
}

void passiveJobsAtExpiry() {
  Harness h;
  TMP11x::OperationToken token;
  CHECK(h.f.device.startInitialize(0, 10, token).inProgress());
  h.f.tick += 10;
  for (int i = 0; i < 2; ++i) {
    const auto record = h.run("jobs");
    CHECK(field(record, "state", "ACTIVE") && field(record, "token", std::to_string(token.serial)));
    CHECK(field(record, "kind", "INITIALIZE") && field(record, "op_status", "null"));
  }
  CHECK(field(h.run("discover"), "status", "BUSY"));
  CHECK(h.f.device.cancel().is(TMP11x::Err::CANCELLED));
  const auto terminal = h.run("jobs");
  CHECK(field(terminal, "state", "RESULT_PENDING") && field(terminal, "op_status", "CANCELLED"));
  CHECK(field(terminal, "token", std::to_string(token.serial)));
  TMP11x::OperationResult result;
  CHECK(h.f.device.takeResult(token, result).ok() && result.status.is(TMP11x::Err::CANCELLED));
  CHECK(h.f.device.takeResult(token, result).is(TMP11x::Err::RESULT_NOT_AVAILABLE));
  CHECK(field(h.run("jobs"), "state", "FREE") && h.f.bus.trace.empty());
}

void discoveryModels() {
  using TMP11x::Model;
  Harness h(Model::TMP117, [](cli_test::Fixture& fixture) {
    auto platform = fixture.platform(37);
    platform.discoverMask = 5;  // 0x48 and 0x4A only.
    fixture.config.model = Model::TMP116;  // Template for candidates other than the owner.
    return platform;
  });
  TMP11x::test::FakeTmp11xDevice peer(Model::TMP116);
  peer.words[15] = 0x1116;
  CHECK(h.f.bus.attach(0x4a, peer));
  const auto result = h.run("discover");
  CHECK(result.find(" candidate_addr=72 candidate_model=TMP117 candidate_status=OK raw=279 ") != std::string::npos);
  CHECK(result.find(" candidate_addr=74 candidate_model=TMP116 candidate_status=OK raw=4374 ") != std::string::npos);
  CHECK(field(result, "rows", "2") && field(result, "status", "OK"));
  CHECK(h.f.bus.trace.size() == 2 && h.f.bus.trace[0].address == 0x48 && h.f.bus.trace[1].address == 0x4a);
  for (const auto& entry : h.f.bus.trace) CHECK(entry.combinedRead && entry.tx == std::vector<std::uint8_t>{15});
  h.f.shortAt = h.f.counts.reads + 1;
  const auto failed = h.run("identity");
  CHECK(field(failed, "status", "I2C_SHORT_TRANSFER") && field(failed, "id", "279"));
  CHECK(field(failed, "raw", "null") && field(failed, "at", "null") && h.f.counts.dataWrites == 0);
}

void maximumWidthOutput() {
  const std::string firmware(96, 'f'), build(96, 'b'), target(64, 't');
  Harness h(TMP11x::Model::TMP117N, [&](cli_test::Fixture& fixture) {
    auto platform = fixture.platform(UINT64_MAX);
    platform.firmware = firmware.c_str();
    platform.build = build.c_str();
    platform.target = target.c_str();
    return platform;
  });
  h.f.counts = {UINT32_MAX, UINT32_MAX - 1, UINT32_MAX - 2, UINT32_MAX - 3, true};
  const auto counters = h.run("xfer");
  CHECK(field(counters, "pointer_writes", "4294967295") && field(counters, "data_writes", "4294967294"));
  CHECK(field(counters, "reads", "4294967293") && field(counters, "mux_writes", "4294967292"));
  CHECK(field(counters, "saturated", "1"));
  const auto version = h.send(request(UINT32_MAX, "version", UINT64_MAX));
  CHECK(field(version, "type", "end") && field(version, "status", "OK"));
  CHECK(field(version, "last_req", "4294967295") && field(version, "req", "4294967295"));
  CHECK(field(version, "firmware", firmware) && field(version, "build", build) && field(version, "target", target));
  CHECK(h.f.bus.trace.empty());
}

void retainedReplyIdentity() {
  Harness h;
  const auto input = request(1, "dump");
  CHECK(h.cli.feed(reinterpret_cast<const std::uint8_t*>(input.data()), input.size()) == input.size());
  CHECK(h.cli.pending() && h.f.bus.trace.size() == 10);
  CHECK(h.f.device.unbind().ok());
  const auto output = h.drain(1);
  // Every queued row and the terminal refer to the target at dispatch.
  std::size_t records = 0;
  for (std::size_t start = 0; start < output.size();) {
    const auto end = output.find('\n', start);
    CHECK(end != std::string::npos);
    const auto record = output.substr(start, end - start);
    CHECK(field(record, "model", "TMP117") && field(record, "addr", "72") && field(record, "id", "279"));
    start = end + 1;
    ++records;
  }
  CHECK(records == 11);
  CHECK(field(h.send(request(2, "model")), "model", "null"));
}

void reservedGrammar() {
  Harness h;
  for (const char* command : {
      "bind TMP116N 0x4B", "bind TMP117M 72", "unbind", "end", "begin", "invalidate",
      "mode shutdown", "mode continuous", "cycle 7", "avg 64", "limits -32768 32767",
      "alert therm high ready", "offset unmanaged", "offset 0", "shutdown", "oneshot 12",
      "recover", "reset", "job start init 1", "job start recover 5", "job start read 5",
      "job start tryfresh 5", "job start oneshot 2147483647",
      "job start configure 99 shutdown 0 1 -12 45 alert low threshold unmanaged",
      "job step", "job cancel", "job result 4294967295", "job auto", "job auto 0",
      "watch 65535 1", "watch 1 50 --oneshot 200", "stop"}) {
    CHECK(field(h.run(command), "status", "UNSUPPORTED"));
  }
  for (const char* command : {
      "bind TMP117", "bind TMP117 0x4C", "cycle 8", "avg 08", "limits -32769 0",
      "offset 32768", "alert alert low drdy", "job start read 0", "job start init 2147483648",
      "job start configure 99", "job result 4294967296", "job auto 2", "watch 0 1",
      "watch 1 10 --oneshot", "oneshot -1", "reset --startup 0"}) {
    CHECK(field(h.run(command), "status", "INVALID_PARAM"));
  }
  CHECK(h.f.bus.trace.empty() && h.f.device.getOperationSnapshot().state == TMP11x::OperationState::FREE);
}

void sessionBootstrap() {
  Harness h;
  CHECK(field(h.send(request(11, "version")), "last_req", "11"));
  const auto boot = h.send(request(3, "version", 0));
  CHECK(field(boot, "session", "37") && field(boot, "req", "3") && field(boot, "last_req", "11"));
  CHECK(field(h.send(request(12, "read", 0)), "reason", "session"));
  CHECK(field(h.send(request(10, "read")), "reason", "request_order"));
  CHECK(field(h.send(request(UINT32_MAX, "version")), "last_req", "4294967295"));
  CHECK(field(h.send(request(1, "read")), "reason", "request_order"));
  CHECK(h.f.bus.trace.empty());
}

}  // namespace

int main() {
  fragmentationAndBackpressure();
  framingFailures();
  exactCapacity();
  maximumWidthOutput();
  localRefusalsAndCache();
  shadowMapsAndEffects();
  discoveryModels();
  passiveJobsAtExpiry();
  retainedReplyIdentity();
  reservedGrammar();
  sessionBootstrap();
}
