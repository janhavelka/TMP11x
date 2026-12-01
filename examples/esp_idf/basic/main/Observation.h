#pragma once

#include <TMP11x/CommandTable.h>
#include <TMP11x/TMP11x.h>

namespace tmp11x_idf {

// Each observation starts with a bus-silent bind. Each subsequent owner turn
// issues at most one diagnostic transfer. Keep successful words on later failure.
struct Observation {
  enum class Step { bind, identity, config, temperature };
  TMP11x::TMP11x sensor;
  TMP11x::Status status;
  TMP11x::IdentityInfo identity;
  std::optional<TMP11x::RegisterObservation> config, temperature;
  Step step = Step::bind;
  bool done = false;

  void bind(const TMP11x::Config& binding) {
    step = Step::bind;
    identity = {};
    config.reset();
    temperature.reset();
    status = sensor.bind(binding);
    done = !status.ok();
    if (!done) step = Step::identity;
  }

  void poll() {
    if (done || step == Step::bind) return;
    if (step == Step::identity) {
      status = sensor.readIdentity(identity);
      if (status.ok()) step = Step::config;
    } else {
      TMP11x::RegisterObservation word;
      const bool readConfig = step == Step::config;
      status = sensor.readRegister(readConfig ? TMP11x::command::config : TMP11x::command::temperature, word);
      if (status.ok() && readConfig) {
        config = word;
        step = Step::temperature;
      } else if (status.ok()) {
        temperature = word;
        done = true;
      }
    }
    if (!status.ok()) done = true;
  }
};

}  // namespace tmp11x_idf
