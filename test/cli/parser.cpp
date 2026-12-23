#include "Harness.h"
#include "CliConsole.h"
#include "../../examples/arduino/Console.h"
#include "../../examples/esp_idf/basic/main/Console.h"

namespace {
using namespace cli_test;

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

void boundedConsoleOutput() {
  struct Port {
    std::string input, output;
    std::size_t room = 64, calls = 0;
    std::size_t readBytes(std::uint8_t* bytes, std::size_t count) {
      count = input.copy(reinterpret_cast<char*>(bytes), count);
      input.erase(0, count);
      return count;
    }
    std::size_t writeBytes(const char* bytes, std::size_t count) {
      CHECK(count <= 64);
      ++calls;
      if (room > 64) return SIZE_MAX;
      const auto n = std::min(room, count);
      output.append(bytes, n);
      return n;
    }
  } port;
  Harness h, reference;
  tmp11x_cli::CliConsole console;
  port.input = request(1, "config");
  CHECK(console.turn<4>(h.cli, port));
  CHECK(port.calls == 4 && port.output.size() == 256 && h.cli.pending());
  port.room = 0;
  CHECK(console.turn<4>(h.cli, port) && port.calls == 5 && port.output.size() == 256);
  port.room = 7;
  CHECK(console.turn<4>(h.cli, port) && port.calls == 6 && port.output.size() == 263);
  port.room = 64;
  CHECK(console.turn<4>(h.cli, port) && !h.cli.pending());
  CHECK(port.output == reference.run("config") && h.f.counts.reads == 1);

  // Keep the first trace poll and a single packet on the admission turn.
  port.input = request(2, "trace-ready 5 1000 8000");
  port.calls = 0;
  CHECK(console.turn<4>(h.cli, port) && port.calls == 1 && h.f.counts.reads == 2);
  port.room = SIZE_MAX;
  CHECK(!console.turn<4>(h.cli, port) && !console.turn<4>(h.cli, port));
  CHECK(port.calls == 2 && h.f.counts.dataWrites == 0);
}

void stalledConsoleKeepsMalformedSuffix() {
  Harness h;
  const auto help = request(1, "help");
  CHECK(h.cli.feed(reinterpret_cast<const std::uint8_t*>(help.data()), help.size()) == help.size());
  auto prefix = request(2, "begin");
  prefix.pop_back();
  // Place its valid checksum exactly at the old 256-byte CDC queue boundary.
  const std::string stream = std::string(256 - prefix.size(), '\n') + prefix + "!\n" + request(3, "xfer");
  struct Port {
    std::string fifo, output;
    std::size_t txRoom{};
    std::size_t readBytes(std::uint8_t* bytes, std::size_t count) {
      count = fifo.copy(reinterpret_cast<char*>(bytes), count);
      fifo.erase(0, count);
      return count;
    }
    std::size_t writeBytes(const char* bytes, std::size_t count) {
      count = std::min(txRoom, count);
      output.append(bytes, count);
      return count;
    }
  } port;
  tmp11x_cli::CliConsole console;
  std::size_t offered = 0;
  for (unsigned turn = 0; turn < 500; ++turn) {
    // The OUT endpoint accepts another packet only when its FIFO has room.
    const auto packet = std::min<std::size_t>(64, stream.size() - offered);
    if (port.fifo.size() + packet <= 256) {
      port.fifo.append(stream, offered, packet);
      offered += packet;
    }
    if (turn == 8) {
      CHECK(offered == 256 && port.fifo.size() == 256 && port.output.empty());
      port.txRoom = 17;
    }
    console.turn(h.cli, port);
  }
  CHECK(offered == stream.size() && port.fifo.empty() && !h.cli.pending());
  CHECK(field(port.output, "type", "error") && field(port.output, "cmd", "xfer"));
  CHECK(field(port.output, "data_writes", "0") && h.f.bus.trace.empty());
}

void saturatedUsbQueueRetiresStream() {
  using tmp11x_cli::Protocol;
  for (bool idf : {false, true}) {
    Harness h(TMP11x::Model::TMP117, [](Fixture& f) {
      auto p = f.platform(37);
      p.protocol = Protocol::V2;
      return p;
    });
    h.f.advanceClock = true;
    const auto help = request(1, "help", 37, Protocol::V2);
    CHECK(h.cli.feed(reinterpret_cast<const std::uint8_t*>(help.data()), help.size()) == help.size());
    struct Port {
      bool idf{}, stalled = true;
      std::string queue;
      bool receive(char byte) {
        if (queue.size() == tmp11x_cli::usbRxCapacity) return false;
        queue += byte;
        return true;
      }
      int available() const { return static_cast<int>(queue.size()); }
      int read() {
        const auto byte = queue.front();
        queue.erase(0, 1);
        return byte;
      }
      int read(std::uint8_t* out, std::size_t n) {
        n = queue.copy(reinterpret_cast<char*>(out), n);
        queue.erase(0, n);
        return static_cast<int>(n);
      }
      std::size_t readBytes(std::uint8_t* out, std::size_t n) {
        if (idf) return tmp11x_idf::Console<Port, true>(*this).readBytes(out, n);
        return tmp11x_arduino::readBytes(*this, out, n);
      }
      std::size_t writeBytes(const char*, std::size_t n) const { return stalled ? 0 : n; }
    } port;
    port.idf = idf;
    tmp11x_cli::CliConsole console;
    auto prefix = request(2, "begin", 37, Protocol::V2);
    prefix.pop_back();
    // Both SDKs silently discard the one-byte "!" packet after a full queue.
    // A later LF must never complete this damaged request.
    port.queue = std::string(tmp11x_cli::usbRxCapacity - prefix.size(), '\n') + prefix;
    CHECK(console.turn(h.cli, port) && !port.receive('!'));
    port.stalled = false;
    for (unsigned i = 0; i < 500 && h.cli.pending(); ++i) CHECK(console.turn(h.cli, port));
    CHECK(!h.cli.pending());
    CHECK(!console.turn(h.cli, port));
    CHECK(port.receive('\n'));
    CHECK(!console.turn(h.cli, port) && h.f.bus.trace.empty());
  }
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

void checkShadowReads(const Harness& h, std::size_t start, bool four) {
  const std::vector<std::uint8_t> expected = four ? std::vector<std::uint8_t>{15, 4, 5, 6, 7, 8}
                                                 : std::vector<std::uint8_t>{15, 4, 5, 6, 8};
  CHECK(h.f.bus.trace.size() == start + expected.size());
  for (std::size_t i = 0; i < expected.size(); ++i) {
    const auto& trace = h.f.bus.trace[start + i];
    CHECK(trace.combinedRead && trace.address == 0x48 && trace.tx == std::vector<std::uint8_t>{expected[i]});
  }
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
    checkShadowReads(h, start, four);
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

void uniqueIdObservations() {
  using TMP11x::Model;
  const auto v2 = [](Fixture& f) {
    auto platform = f.platform(37);
    platform.protocol = tmp11x_cli::Protocol::V2;
    return platform;
  };
  Harness legacy;
  CHECK(legacy.run("help").find("unique-id") == std::string::npos);
  const auto unknown = legacy.run("unique-id");
  CHECK(field(unknown, "cmd", "null") && field(unknown, "status", "INVALID_PARAM"));
  CHECK(legacy.f.bus.trace.empty());

  for (auto model : {Model::TMP116, Model::TMP116N, Model::TMP117, Model::TMP117M, Model::TMP117N, Model::TMP119}) {
    Harness h(model, v2);
    const auto help = h.run("help");
    CHECK(field(help, "status", "OK") && field(help, "rows", "1"));
    CHECK(help.find("unique-id") != std::string::npos && help.find(",eeprom,") != std::string::npos);
    CHECK(field(h.run("unique-id 1"), "status", "INVALID_PARAM") && h.f.bus.trace.empty());
    h.f.chip.words[5] = 0;
    h.f.chip.words[6] = 0xff81;
    const auto result = h.run("unique-id");
    CHECK(field(result, "status", "OK") && field(result, "provenance", "UNKNOWN"));
    CHECK(result.find(" shadow=1 ptr=5 raw=0 ") != std::string::npos);
    CHECK(result.find(" shadow=2 ptr=6 raw=65409 ") != std::string::npos);
    checkShadowReads(h, 0, model == Model::TMP116 || model == Model::TMP116N);
    CHECK(h.f.counts.dataWrites == 0);
    CHECK(h.f.chip.words[1] == 0xe000 && !h.f.device.isInitialized());
  }

  Harness h(Model::TMP117, v2);
  CHECK(field(h.run("watch 2 10"), "status", "OK"));
  CHECK(field(h.run("unique-id"), "status", "BUSY"));
  CHECK(field(h.run("stop"), "status", "OK"));
  CHECK(field(h.run("job start init 100"), "status", "OK"));
  CHECK(field(h.run("unique-id"), "status", "BUSY"));
  CHECK(field(h.run("job cancel"), "status", "CANCELLED"));
  CHECK(field(h.run("unique-id"), "status", "BUSY"));
  CHECK(field(h.run("job result 1"), "status", "OK"));
  CHECK(field(h.run("trace-ready 2 500 3000"), "status", "OK"));
  CHECK(field(h.run("unique-id"), "status", "BUSY"));
  CHECK(field(h.run("stop"), "retained", "1"));
  CHECK(field(h.run("unique-id"), "status", "BUSY"));
  CHECK(field(h.run("stop"), "retained", "0"));
  CHECK(h.f.bus.trace.empty());
  h.f.chip.words[15] = 0x1116;
  const auto mismatch = h.run("unique-id");
  CHECK(field(mismatch, "status", "IDENTITY_MISMATCH") && field(mismatch, "rows", "1"));
  CHECK(field(mismatch, "failed_ptr", "15") && field(mismatch, "shadows", "0"));
  CHECK(h.f.bus.trace.size() == 1 && h.f.bus.trace[0].tx[0] == 15);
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

void invalidGrammar() {
  Harness h;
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
  boundedConsoleOutput();
  stalledConsoleKeepsMalformedSuffix();
  saturatedUsbQueueRetiresStream();
  exactCapacity();
  maximumWidthOutput();
  localRefusalsAndCache();
  shadowMapsAndEffects();
  uniqueIdObservations();
  discoveryModels();
  passiveJobsAtExpiry();
  retainedReplyIdentity();
  invalidGrammar();
  sessionBootstrap();
}
