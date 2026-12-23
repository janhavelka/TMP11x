#include "Harness.h"

namespace {
using namespace cli_test;
using TMP11x::Model;

void checkStatus(Harness& h, const std::string& command, const char* status) {
  const auto reply = h.run(command);
  if (!field(reply, "status", status)) {
    std::fprintf(stderr, "%s expected %s, received %s", command.c_str(), status, reply.c_str());
    std::exit(1);
  }
}

void admissionClock() {
  struct Clock {
    tmp11x_cli::Cli* cli{};
    unsigned calls{};
    std::uint32_t now{};
  } clock;
  Harness h(Model::TMP117, [&](Fixture& f) {
    auto platform = f.platform(37);
    platform.user = &clock;
    platform.counters = nullptr;
    platform.nowUs = [](void* user) {
      auto& c = *static_cast<Clock*>(user);
      if (!c.calls++) CHECK(c.cli && c.cli->pending());
      return c.now;
    };
    return platform;
  });
  clock.cli = &h.cli;
  const auto frame = request(++h.next, "trace-ready 3 1000 5000");
  CHECK(h.cli.feed(reinterpret_cast<const std::uint8_t*>(frame.data()), frame.size()) == frame.size());
  CHECK(clock.calls == 1 && h.f.counts.reads == 0);
  clock.now = 200;
  h.cli.service();
  CHECK(h.f.counts.reads == 1 && h.cli.traceWaitUs() == 800);
  h.drain();
  // A bootstrap can reuse the trace request ID but cannot restart its clock.
  clock.now = 400;
  h.send(request(1, "version", 0));
  CHECK(h.cli.traceWaitUs() == 600);
  clock.now = 5000;
  h.cli.service();
  CHECK(h.f.counts.reads == 1);
  const auto result = h.run("trace-page 1 0");
  CHECK(field(result, "capture_status", "OPERATION_TIMEOUT") && field(result, "start_us", "200"));
}

void completeTrace(Model model) {
  Harness h(model);
  h.f.tick = 0;
  h.f.traceReadUs = 450;
  h.f.periodUs = 15500;
  h.f.chip.words[1] = 0x2000;  // A stale READY before the first timed poll.
  const auto admission = request(++h.next, "trace-ready 651 1000 670000");
  CHECK(h.cli.feed(reinterpret_cast<const std::uint8_t*>(admission.data()), admission.size()) == admission.size());
  CHECK(h.f.counts.reads == 0);
  Recorder stalled{{}, 0};
  for (unsigned poll = 0; poll < 651; ++poll) {
    CHECK(h.cli.drain(&stalled, Recorder::write) == 0);
    CHECK(h.cli.traceWaitUs().has_value());
    h.f.advanceUs(*h.cli.traceWaitUs());
    h.cli.service();
    CHECK(h.f.counts.reads == poll + 1);
  }
  CHECK(!h.cli.traceWaitUs() && field(h.drain(1), "capture_status", "IN_PROGRESS"));
  CHECK(h.f.counts.dataWrites == 0 && h.f.counts.pointerWrites == 651);
  for (const auto& tx : h.f.bus.trace) CHECK(tx.combinedRead && tx.tx.size() == 1 && tx.tx[0] == 1);
  const auto first = h.run("trace-page 1 0");
  CHECK(field(first, "capture_status", "OK") && field(first, "ready", "42"));
  CHECK(field(first, "brackets", "42") && field(first, "window_polls", "32"));
  CHECK(field(first, "max_separation_us", "1450") && field(first, "missed_slots", "0"));
  CHECK(field(first, "data_writes", "0") && field(first, "reads", "651"));
  // Four metadata/last rows, 42 READYs and 32 window reads. For every
  // noninitial READY, check the exact predecessor against the stimulus phase.
  std::string publication = first;
  for (unsigned page = 1; page < 10; ++page) publication += h.run("trace-page 1 " + std::to_string(page));
  for (unsigned n = 1; n <= 41; ++n) {
    const auto onset = n * 15500u;
    const auto slot = (onset + 999u - 450u) / 1000u;
    const auto expected = "kind=ready prev_start_us=" + std::to_string((slot - 1) * 1000u)
                        + " prev_end_us=" + std::to_string((slot - 1) * 1000u + 450u);
    CHECK(publication.find(expected) != std::string::npos);
  }
  // A repeated page is available even after its first publication. A stop
  // parsed after the final poll discards the completed result.
  const auto bootstrap = h.send(request(1, "version", 0));
  CHECK(field(bootstrap, "session", "37") && field(bootstrap, "last_req", std::to_string(h.next)));
  CHECK(field(h.run("trace-page 1 9"), "record", "77"));
  Harness rebooted(model, [](Fixture& f) { return f.platform(99); });
  CHECK(field(rebooted.send(request(h.next + 1, "trace-page 1 9", 37)), "reason", "session"));
  checkStatus(rebooted, "trace-page 1 9", "RESULT_NOT_AVAILABLE");
  CHECK(rebooted.f.bus.trace.empty());
  checkStatus(h, "trace-page 1 10", "INVALID_PARAM");
  CHECK(field(h.run("stop"), "capture_status", "OK"));
  checkStatus(h, "trace-page 1 0", "RESULT_NOT_AVAILABLE");
  CHECK(h.f.counts.reads == 651);
}

void contentionAndStop(Model model) {
  Harness h(model);
  checkStatus(h, "watch 1 10", "OK");
  checkStatus(h, "trace-ready 2 500 3000", "BUSY");
  checkStatus(h, "stop", "OK");
  checkStatus(h, "job start init 100", "OK");
  checkStatus(h, "trace-ready 2 500 3000", "BUSY");
  checkStatus(h, "job cancel", "CANCELLED");
  checkStatus(h, "trace-ready 2 500 3000", "BUSY");
  checkStatus(h, "job result 1", "OK");
  checkStatus(h, "trace-ready 4 500 4000", "OK");
  for (auto cmd : {"config", "read", "watch 1 1", "job auto 1", "end", "trace-ready 1 500 3000"})
    checkStatus(h, cmd, "BUSY");
  checkStatus(h, "trace-release 9", "BUSY");
  checkStatus(h, "trace-page 8 0", "TOKEN_MISMATCH");
  checkStatus(h, "trace-page 9 0", "IN_PROGRESS");
  checkStatus(h, "health", "OK");
  h.f.traceReadUs = 450;
  h.cli.service();
  CHECK(field(h.run("stop"), "retained", "1"));
  checkStatus(h, "unbind", "BUSY");
  const auto cancelled = h.run("trace-page 9 0");
  CHECK(field(cancelled, "capture_status", "CANCELLED") && field(cancelled, "polls", "1"));
  CHECK(h.f.counts.reads == 1 && h.f.counts.dataWrites == 0);
  checkStatus(h, "trace-release 9", "OK");
  checkStatus(h, "unbind", "OK");
  checkStatus(h, "trace-ready 1 500 2000", "NOT_BOUND");
  CHECK(field(h.send(request(h.next + 1, "trace-page 9 0", 99)), "reason", "session"));
  Harness noClock(Model::TMP119, [](Fixture& f) {
    auto platform = f.platform(37);
    platform.nowUs = nullptr;
    return platform;
  });
  checkStatus(noClock, "trace-ready 1 500 2000", "CLOCK_REQUIRED");
}

void faultsAndBounds(Model model) {
  Harness h(model);
  checkStatus(h, "trace-ready 10 500 4500", "INVALID_PARAM");
  // Wrap the 32-bit microsecond clock during the first physical read.
  h.f.tick = UINT32_MAX / 1000u;
  h.f.traceReadUs = 600;
  checkStatus(h, "trace-ready 3 500 4000", "OK");
  h.cli.service();
  h.f.advanceUs(550);
  h.cli.service();
  h.f.shortAt = 3;
  h.f.chip.words[1] = 0xe000;
  h.cli.service();
  const auto failed = h.run("trace-page 2 0");
  CHECK(field(failed, "capture_status", "I2C_SHORT_TRANSFER") && field(failed, "status", "OK"));
  CHECK(field(failed, "read_detail", "1") && field(failed, "raw", "null"));
  CHECK(field(failed, "possible_cleared", "57344"));
  CHECK(field(failed, "missed_slots", "1") && field(failed, "late_starts", "2"));
  CHECK(field(failed, "max_read_us", "600") && field(failed, "max_separation_us", "1750"));
  CHECK(h.f.chip.words[1] == 0 && h.f.counts.reads == 3);
  checkStatus(h, "trace-release 2", "OK");
  h.f.traceReadUs = 2000;
  checkStatus(h, "trace-ready 1 500 2000", "OK");
  h.cli.service();
  const auto expired = h.run("trace-page 5 0");
  CHECK(field(expired, "capture_status", "OPERATION_TIMEOUT") && field(expired, "read_status", "OK"));
  checkStatus(h, "trace-release 5", "OK");
  checkStatus(h, "trace-ready 1 500 2000", "OK");
  h.f.advanceUs(1550);
  h.cli.service();
  CHECK(field(h.run("trace-page 8 0"), "polls", "0"));
  checkStatus(h, "trace-release 8", "OK");
  h.f.traceReadUs = 10;
  checkStatus(h, "trace-ready 100 500 51000", "OK");
  for (int i = 0; i < 97; ++i) {
    h.f.advanceUs(*h.cli.traceWaitUs());
    h.f.chip.words[1] = 0x2000;
    h.cli.service();
  }
  const auto full = h.run("trace-page 11 0");
  CHECK(field(full, "capture_status", "WORK_LIMIT") && field(full, "ready", "97") && field(full, "brackets", "96"));
}

void coincidentSetAndWideFields(Model model) {
  Harness h(model);
  h.f.tick = 0;
  h.f.subtickUs = 250;
  h.f.periodUs = 15500;
  h.f.traceReadUs = 450;
  h.f.loseSet = 3;  // 46,500 us falls in the read at 46,250–46,700 us.
  h.f.chip.words[1] = 0;
  checkStatus(h, "trace-ready 65 1000 66000", "OK");
  while (const auto wait = h.cli.traceWaitUs()) {
    h.f.advanceUs(*wait);
    h.cli.service();
  }
  const auto summary = h.run("trace-page 1 0");
  CHECK(h.f.conversions == 4 && field(summary, "ready", "3") && field(summary, "max_separation_us", "1450"));
  checkStatus(h, "trace-release 1", "OK");
  h.f.periodUs = 0;
  h.f.traceReadUs = 1000001;
  h.next = UINT32_MAX - 45;
  const auto token = std::to_string(h.next + 1);
  checkStatus(h, "trace-ready 43 48000000 2147483647", "OK");
  for (int i = 0; i < 43; ++i) {
    h.f.advanceUs(*h.cli.traceWaitUs());
    h.f.chip.words[1] = 0xffff;
    h.cli.service();
  }
  for (unsigned page = 0; page < 10; ++page) {
    const auto frame = request(++h.next, "trace-page " + token + " " + std::to_string(page));
    CHECK(h.cli.feed(reinterpret_cast<const std::uint8_t*>(frame.data()), frame.size()) == frame.size());
    const auto response = h.drain(1);
    CHECK(field(response, "status", "OK") && field(response, "capture_status", "OK"));
    if (page == 5) CHECK(field(response, "end_us", "2017000001"));
  }
}
}  // namespace

int main() {
  admissionClock();
  for (auto model : {Model::TMP116, Model::TMP116N, Model::TMP117, Model::TMP117M, Model::TMP117N, Model::TMP119}) {
    completeTrace(model);
    contentionAndStop(model);
    faultsAndBounds(model);
    coincidentSetAndWideFields(model);
  }
}
