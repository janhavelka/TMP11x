#include "Tmp11xCli.h"

#include <TMP11x/CommandTable.h>
#include <algorithm>
#include <iterator>

namespace tmp11x_cli {
using namespace ::TMP11x;

Status Cli::startTrace(std::uint32_t polls, std::uint32_t interval, std::uint32_t deadline) {
  if (!device_.isBound()) return Status::Error(Err::NOT_BOUND, "Sensor is unbound");
  const auto identity = device_.identityInfo();
  if (identity.rawValid && !identity.compatible)
    return Status::Error(Err::IDENTITY_MISMATCH, "Incompatible cached device ID", identity.raw);
  if (!platform_.nowUs || !platform_.resolutionUs) return Status::Error(Err::CLOCK_REQUIRED, "Trace needs clock");
  if (!platform_.busHz) return Status::Error(Err::INVALID_CONFIG, "Unknown bus rate");
  // Address+W, pointer, address+R and two data bytes, including ACK bits.
  const auto wireUs = 1u + 44999999u / platform_.busHz;
  if (interval < platform_.resolutionUs || std::uint64_t{polls - 1} * interval + wireUs >= deadline)
    return Status::Error(Err::INVALID_PARAM, "Trace exceeds deadline or clock resolution");
  trace_ = {};
  trace_.token = request_;
  trace_.target = polls;
  trace_.interval = interval;
  trace_.deadline = deadline;
  trace_.wireUs = wireUs;
  // Four elapsed-time windows, each up to eight adjacent slots. Constrain
  // the stride for short captures so that the windows never overlap.
  trace_.windowStride = std::max<std::uint32_t>(8, 1 + (polls - 1) / 4);
  trace_.outcome = Err::IN_PROGRESS;
  if (platform_.counters) trace_.before = platform_.counters(platform_.user);
  trace_.origin = platform_.nowUs(platform_.user);
  reply_.terminal.number("trace_req", request_);
  reply_.terminal.add("capture_status", errorName(trace_.outcome));
  reply_.terminal.number("route_may_clear", command::dataReady | command::highFlag | command::lowFlag);
  return Status::Ok();
}

std::optional<std::uint32_t> Cli::traceWaitUs() const {
  if (!trace_.token || trace_.outcome != Err::IN_PROGRESS) return {};
  const auto elapsed = platform_.nowUs(platform_.user) - trace_.origin;
  const auto wake = std::min(trace_.due, trace_.deadline - trace_.wireUs);
  return elapsed >= wake ? 0u : wake - elapsed;
}

void Cli::finishTrace(Err outcome) {
  trace_.outcome = outcome;
  if (platform_.counters) trace_.after = platform_.counters(platform_.user);
}

void Cli::serviceTrace() {
  auto& t = trace_;
  if (t.outcome != Err::IN_PROGRESS) return;
  const auto start = platform_.nowUs(platform_.user) - t.origin;
  if (start >= t.deadline - t.wireUs) {
    finishTrace(Err::OPERATION_TIMEOUT);
    return;
  }
  if (start < t.due) return;
  const auto slot = start / t.interval;
  const auto scheduled = slot * t.interval;
  t.missed += (scheduled - t.due) / t.interval;
  if (start > scheduled) ++t.late;
  t.due = scheduled + t.interval;

  RegisterObservation word{};
  const auto status = device_.readRegister(command::config, word);
  const auto end = platform_.nowUs(platform_.user) - t.origin;
  const Poll poll{t.polls, start, end, status.detail, word.raw, word.readClearMask, status.code};
  const auto duration = end - start;
  if (!t.polls || duration < t.minDuration) t.minDuration = duration;
  t.maxDuration = std::max(t.maxDuration, duration);
  if (t.polls) {
    const auto spacing = start - t.last.start;
    if (t.polls == 1 || spacing < t.minSpacing) t.minSpacing = spacing;
    t.maxSpacing = std::max(t.maxSpacing, spacing);
    if (status.ok()) t.maxSeparation = std::max(t.maxSeparation, end - t.last.start);
  }
  if (slot / t.windowStride < 4 && slot % t.windowStride < 8)
    windowPolls_[t.windowPolls++] = poll;  // A slot is serviced at most once.
  const bool ready = status.ok() && (word.raw & command::dataReady);
  if (ready) {
    ++t.ready;
    if (t.brackets < std::size(brackets_)) brackets_[t.brackets++] = {t.last, poll};
  }
  t.last = poll;
  ++t.polls;
  if (!status.ok()) finishTrace(status.code);
  else if (t.ready > t.brackets) finishTrace(Err::WORK_LIMIT);
  else if (end >= t.deadline) finishTrace(Err::OPERATION_TIMEOUT);
  else if (t.polls == t.target) finishTrace(Err::OK);
}

Status Cli::releaseTrace(std::uint32_t token) {
  if (!trace_.token) return Status::Error(Err::RESULT_NOT_AVAILABLE, "No trace");
  if (token != trace_.token) return Status::Error(Err::TOKEN_MISMATCH, "Wrong trace");
  if (trace_.outcome == Err::IN_PROGRESS) return Status::Error(Err::BUSY, "Trace running");
  trace_.token = 0;
  return Status::Ok();
}

Status Cli::tracePage(std::uint32_t token, std::uint32_t page) {
  const auto& t = trace_;
  if (!t.token) return Status::Error(Err::RESULT_NOT_AVAILABLE, "No trace");
  if (token != t.token) return Status::Error(Err::TOKEN_MISMATCH, "Wrong trace");
  reply_.terminal.number("trace_req", token);
  reply_.terminal.add("capture_status", errorName(t.outcome));
  if (t.outcome == Err::IN_PROGRESS) return Status::Error(Err::IN_PROGRESS, "Trace running");
  const auto fixed = 3u + (t.polls ? 1u : 0u);
  const auto total = fixed + t.brackets + t.windowPolls;
  constexpr auto perPage = 8u;
  const auto pages = (total + perPage - 1) / perPage;
  if (page >= pages) return Status::Error(Err::INVALID_PARAM, "Page outside trace");
  reply_.terminal.number("page", page);
  reply_.terminal.number("pages", pages);
  reply_.terminal.number("records", total);
  for (auto i = page * perPage; i < std::min(total, (page + 1) * perPage); ++i) {
    auto& row = reply_.addRow();
    row.number("record", i);
    if (i == 0) {
      row.add("kind", "capture");
      row.number("requested", t.target);
      row.number("polls", t.polls);
      row.number("ready", t.ready);
      row.number("brackets", t.brackets);
      row.number("window_polls", t.windowPolls);
      row.number("window_stride_slots", t.windowStride);
      row.number("interval_us", t.interval);
      row.number("deadline_us", t.deadline);
      row.number("cutoff_us", t.deadline - t.wireUs);
      row.number("clock_us", platform_.resolutionUs);
      row.number("bus_hz", platform_.busHz);
    } else if (i == 1) {
      row.add("kind", "schedule");
      row.number("missed_slots", t.missed);
      row.number("late_starts", t.late);
      row.number("min_spacing_us", t.minSpacing);
      row.number("max_spacing_us", t.maxSpacing);
      row.number("min_read_us", t.minDuration);
      row.number("max_read_us", t.maxDuration);
      row.number("max_separation_us", t.maxSeparation);
    } else if (i == 2) {
      row.add("kind", "transfers");
      const auto delta = [&](const char* key, std::uint32_t before, std::uint32_t after) {
        if (platform_.counters && !t.before.saturated && !t.after.saturated && after >= before)
          row.number(key, after - before);
        else row.add(key, "null");
      };
      delta("reads", t.before.reads, t.after.reads);
      delta("pointer_writes", t.before.pointerWrites, t.after.pointerWrites);
      delta("data_writes", t.before.dataWrites, t.after.dataWrites);
      delta("mux_writes", t.before.muxWrites, t.after.muxWrites);
    } else {
      const Poll* poll = &t.last;
      if (i < fixed) row.add("kind", "last");
      else if (i < fixed + t.brackets) {
        const auto& bracket = brackets_[i - fixed];
        poll = &bracket.ready;
        row.add("kind", "ready");
        if (poll->index) {
          row.number("prev_start_us", bracket.previous.start);
          row.number("prev_end_us", bracket.previous.end);
          row.number("prev_raw", bracket.previous.raw);
        }
      } else {
        poll = &windowPolls_[i - fixed - t.brackets];
        row.add("kind", "window");
        row.number("window", poll->start / t.interval / t.windowStride);
      }
      row.number("poll", poll->index);
      row.number("start_us", poll->start);
      row.number("end_us", poll->end);
      row.add("read_status", errorName(poll->status));
      row.number("read_detail", poll->detail);
      if (poll->status == Err::OK) {
        row.number("raw", poll->raw);
        row.number("cleared", poll->clearMask);
      } else {
        row.add("raw", "null");
        row.number("possible_cleared", command::dataReady | command::highFlag | command::lowFlag);
      }
    }
  }
  return Status::Ok();
}
}  // namespace tmp11x_cli
