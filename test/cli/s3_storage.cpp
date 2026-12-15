#include "esp/PartitionDouble.h"
#include "Harness.h"
#include "S3ProgramStorage.h"
#include "S3ProgramBoot.h"

namespace {
using namespace tmp11x_cli;
using State = ProgramJournal::State;
constexpr auto model = TMP11x::Model::TMP117;
constexpr auto firstUse = S3ProgramStorage::Enrollment::VERIFIED_CLEAN_FIRST_USE;
constexpr auto unit = cli_test::ProgramMedium::unit;
using namespace partition_double;

bool opens(std::uint64_t generation, std::string_view label = unit, TMP11x::Model selected = model) {
  S3ProgramStorage owner;
  return owner.open(label, selected, generation).read != nullptr;
}

void localAssignment() {
  for (int fault = 0; fault < 16; ++fault) {
    resetS3Flash();
    switch (fault) {
      case 0: table[2].readonly = false; break;
      case 1: table[3].readonly = true; break;
      case 2: table[2].subtype = 0; break;
      case 3: table[3].address += 4096; break;
      case 4: table[0] = unitPartition; break;
      case 5: table[0].address = firstPartition.address; break;
      case 6: assignment.fill(0xff); break;
      case 7: permit.fill(0xff); break;
      case 8: assignment.back() = 0; break;
      case 9: permit.back() = 0; break;
      case 10: permit[0] = 'U'; break;
      case 11: resetS3Flash(".bad"); break;
      case 12: resetS3Flash(std::string(65, 'x')); break;
      case 13: resetS3Flash(unit, TMP11x::Model::UNSELECTED); break;
      case 14: resetS3Flash(std::string_view("a\0b", 3)); break;
      case 15: {
        const auto previous = permit;
        resetS3Flash(unit, TMP11x::Model::TMP117M);
        permit = previous;
        break;
      }
    }
    CHECK(!S3ProgramStorage::assignment().unit[0]);
    CHECK(!S3ProgramStorage::provision(unit, model, firstUse) && !writes && !permitWrites);
  }
  resetS3Flash(std::string(64, 'x'), TMP11x::Model::TMP116N);
  const auto local = S3ProgramStorage::assignment();
  CHECK(local.unit == std::string(64, 'x') && local.model == TMP11x::Model::TMP116N && local.permission == firstUse);
  for (auto* sector : {&assignment, &permit}) {
    for (unsigned i = 0; i < 256; ++i) {
      (*sector)[i] ^= 1;
      CHECK(!S3ProgramStorage::assignment().unit[0]);
      (*sector)[i] ^= 1;
    }
  }
  for (unsigned cut = 0; cut <= 256; ++cut) {
    resetS3Flash();
    permitCut = cut;
    CHECK(!S3ProgramStorage::provision(unit, model, firstUse) && !writes && permitWrites == 1);
    CHECK(!opens(1));
    const auto read = S3ProgramStorage::assignment();
    CHECK(bool(read.unit[0]) == (!cut || cut == 256));
    CHECK((read.permission == firstUse) == !cut);
  }
  resetS3Flash();
  failPermitReadback = true;
  CHECK(!S3ProgramStorage::provision(unit, model, firstUse) && !writes && permitWrites == 1);
  failPermitReadback = false;
  CHECK(!opens(1) && !S3ProgramStorage::provision(unit, model, firstUse));
  resetS3Flash();
  CHECK(!S3ProgramStorage::provision("other", model, firstUse));
  CHECK(!S3ProgramStorage::provision(unit, TMP11x::Model::TMP117N, firstUse) && !permitWrites);
  CHECK(S3ProgramStorage::provision(unit, model, firstUse) && permitWrites == 1 && opens(1));
  flash.fill(0xff);
  CHECK(!opens(1) && !S3ProgramStorage::provision(unit, model, firstUse) && permitWrites == 1);
}

void enrollment() {
  for (int fault = 0; fault < 12; ++fault) {
    resetS3Flash();
    auto& p = table[1];
    switch (fault) {
      case 0: absent = true; break;
      case 1: p.type = 1; break;
      case 2: p.subtype = 1; break;
      case 3: p.flash_chip = &foreign; break;
      case 4: p.address += 4096; break;
      case 5: p.size -= 4096; break;
      case 6: p.label = "nvs"; break;
      case 7: p.encrypted = true; break;
      case 8: p.readonly = true; break;
      case 9: p.erase_size = 512; break;
      case 10: table[0] = p; break;
      case 11: table[0].size = p.address - app.address + 1; break;
    }
    CHECK(!S3ProgramStorage::provision(unit, model, firstUse) && !writes);
  }
  resetS3Flash();
  CHECK(!opens(1) && !opens(0) && !opens(UINT64_MAX));
  CHECK(!S3ProgramStorage::provision(unit, model, S3ProgramStorage::Enrollment::UNKNOWN));
  CHECK(!S3ProgramStorage::provision(".bad", model, firstUse));
  CHECK(!S3ProgramStorage::provision(unit, static_cast<TMP11x::Model>(0), firstUse));
  failReadAfter = 0;
  CHECK(!S3ProgramStorage::provision(unit, model, firstUse));
  failReadAfter = SIZE_MAX;
  flash.back() = 0xfe;
  CHECK(!S3ProgramStorage::provision(unit, model, firstUse) && !writes);
  flash.back() = 0xff;
  CHECK(S3ProgramStorage::provision(unit, model, firstUse) && writes == 2);
  CHECK(!opens(2) && !opens(1, "other") && !opens(1, unit, TMP11x::Model::TMP117M));
  CHECK(!S3ProgramStorage::provision(unit, model, firstUse));
  flash.back() = 0xfe;
  CHECK(!opens(1));
  flash.back() = 0xff;
  S3ProgramStorage owner;
  std::string label(unit);
  auto storage = owner.open(label, model, 1);
  label[0] = 'X';
  CHECK(storage.unit == unit && !opens(1) && !owner.open(unit, model, 1).read);
  CHECK(!S3ProgramStorage::provision(unit, model, firstUse));
  ProgramBytes out{};
  std::uint64_t latest{};
  CHECK(storage.read(storage.context, out, latest) == 208 && latest == 1);
  CHECK(out == ProgramJournal::initial(unit, model));
  cli_test::ProgramMedium other;
  other.bytes = out;
  other.generation = 1;
  ProgramJournal journal;
  TMP11x::ProgramPlan plan{};
  std::uint32_t result{};
  CHECK(journal.open(other.storage(), model, 37, plan, result) == State::CLEAN && journal.confirm(1, 4));
  CHECK(!storage.replace(storage.context, 0, other.bytes) && writes == 2);
  CHECK(storage.read(storage.context, out, latest) == 0);
}

void start(ProgramJournal& journal, S3ProgramStorage& owner) {
  TMP11x::ProgramPlan plan{};
  std::uint32_t result{};
  CHECK(journal.open(owner.open(unit, model, 1), model, 37, plan, result) == State::CLEAN);
}

void cuts() {
  // Every prefix of either SDK write, including a complete write with a lost ACK.
  for (std::size_t length = 0; length <= 256; ++length) {
    resetS3Flash();
    failWrite = length <= 208 ? 1 : 2;
    prefix = length <= 208 ? length : length - 208;
    CHECK(!S3ProgramStorage::provision(unit, model, firstUse));
    CHECK(writes == failWrite && opens(1) == (length == 256));
    CHECK(!S3ProgramStorage::provision(unit, model, firstUse) && permitWrites == 1);
    resetS3Flash();
    CHECK(S3ProgramStorage::provision(unit, model, firstUse));
    {
      S3ProgramStorage owner;
      ProgramJournal journal;
      start(journal, owner);
      failWrite = length <= 208 ? 3 : 4;
      prefix = length <= 208 ? length : length - 208;
      CHECK(!journal.confirm(1, 4) && !journal.current() && writes == failWrite);
    }
    CHECK(opens(1) == (length == 0));
    CHECK(!opens(2) && !S3ProgramStorage::provision(unit, model, firstUse));
  }
  for (int fault = 0; fault < 6; ++fault) {
    resetS3Flash();
    CHECK(S3ProgramStorage::provision(unit, model, firstUse));
    S3ProgramStorage owner;
    ProgramJournal journal;
    start(journal, owner);
    if (fault == 0) flash[255] = 0xff;
    if (fault == 1) flash[20] ^= 1;
    if (fault == 2) flash[511] = 0;
    if (fault == 3) corruptWrite = true;
    if (fault >= 4) failReadAfter = fault - 1;
    CHECK(!journal.confirm(1, 4) && !journal.current());
    CHECK(writes == (fault < 3 ? 2u : fault == 5 ? 4u : 3u));
  }
}

void correlation(const TMP11x::ProgramPlan& plan) {
  for (int changed = 0; changed < 3; ++changed) {
    // Same physical unit, model, plan and generation, different dispatch.
    cli_test::ProgramMedium other;
    other.bytes = ProgramJournal::initial(unit, model);
    other.generation = 1;
    ProgramJournal previous;
    TMP11x::ProgramPlan unused{};
    std::uint32_t result{};
    CHECK(previous.open(other.storage(), model, changed == 0 ? 99 : 37, unused, result) == State::CLEAN);
    const unsigned token = changed == 1 ? 2 : 1;
    CHECK(previous.confirm(token, changed == 2 ? 5 : 4));
    CHECK(previous.retrieved(token, 35, plan));
    resetS3Flash();
    CHECK(S3ProgramStorage::provision(unit, model, firstUse));
    {
      S3ProgramStorage owner;
      auto storage = owner.open(unit, model, 1);
      ProgramJournal journal;
      CHECK(journal.open(storage, model, 37, unused, result) == State::CLEAN && journal.confirm(1, 4));
      CHECK(!storage.replace(storage.context, 2, other.bytes) && writes == 4);
    }
    std::copy(other.bytes.begin(), other.bytes.end(), flash.begin() + 512);
    std::fill(flash.begin() + 720, flash.begin() + 768, 0);
    CHECK(!opens(3));
  }
}

void bootExchange(const TMP11x::ProgramPlan& plan) {
  auto line = [](const std::string& tail) {
    const auto body = "A2 42 native-unit.1 TMP117 75 100000 " + tail;
    return body + " *" + cli_test::checksum(body) + "\n";
  };
  resetS3Flash();
  std::uint64_t session{};
  const auto enroll = line("37 provision 1 CLEAN");
  CHECK(S3ProgramBoot(0, unit, model, firstUse).challenge().empty());
  CHECK(S3ProgramBoot(42, "?", model, firstUse).challenge().empty());
  CHECK(!S3ProgramBoot(42, unit, model).accept(enroll, session).read);
  CHECK(!S3ProgramBoot(42, unit, model, firstUse).accept(line("37 open 1 CLEAN"), session).read);
  CHECK(!S3ProgramBoot(43, unit, model, firstUse).accept(enroll, session).read);
  CHECK(!S3ProgramBoot(42, "other", model, firstUse).accept(enroll, session).read);
  CHECK(!S3ProgramBoot(42, unit, TMP11x::Model::TMP117M, firstUse).accept(enroll, session).read);
  for (std::size_t n = 0; n < enroll.size(); ++n) {
    S3ProgramBoot boot(42, unit, model, firstUse);
    CHECK(!boot.accept(enroll.substr(0, n), session).read);
    CHECK(!boot.accept(enroll, session).read && !session && !writes);
  }
  for (auto bad : {"0 provision 1 CLEAN", "037 provision 1 CLEAN", "37 provision 2 CLEAN",
                   "37 provision 1 PENDING 1 1 2 3", "37 provision 1 CLEAN ", "37 provision 01 CLEAN",
                   "18446744073709551616 provision 1 CLEAN", "37 provision 1 CLEAN extra"}) {
    CHECK(!S3ProgramBoot(42, unit, model, firstUse).accept(line(bad), session).read && !session && !writes);
  }
  {
    std::string label(unit);
    S3ProgramBoot boot(42, label, model, firstUse);
    label.back() = '2';
    const auto header = std::string("B2 42 native-unit.1 TMP117 75 100000");
    CHECK(boot.challenge() == header + " *" + cli_test::checksum(header) + "\n");
    CHECK(boot.accept(enroll, session).unit == unit && session == 37 && writes == 2);
    CHECK(!S3ProgramBoot(42, unit, model).accept(line("38 open 1 CLEAN"), session).read);
  }
  {
    S3ProgramBoot boot(42, unit, model);
    auto storage = boot.accept(line("37 open 1 CLEAN"), session);
    CHECK(storage.read && session == 37 && writes == 2);
    ProgramJournal journal;
    TMP11x::ProgramPlan unused{};
    std::uint32_t result{};
    CHECK(journal.open(storage, model, session, unused, result) == State::CLEAN);
    CHECK(journal.confirm(1, 4) && journal.retrieved(1, 35, plan));
  }
  for (auto bad : {"38 open 1 CLEAN", "38 open 3 CLEAN", "37 open 3 PENDING 37 1 4 35",
                   "38 open 3 PENDING 39 1 4 35", "38 open 3 PENDING 37 2 4 35",
                   "38 open 3 PENDING 37 1 5 35", "38 open 3 PENDING 37 1 4 36"}) {
    CHECK(!S3ProgramBoot(42, unit, model).accept(line(bad), session).read && !session && writes == 6);
  }
  CHECK(!S3ProgramBoot(42, unit, model, firstUse).accept(enroll, session).read && !session && writes == 6);
  CHECK(!S3ProgramBoot(42, unit, model, firstUse).accept(line("38 open 3 PENDING 37 1 4 35"), session).read);
  S3ProgramBoot boot(42, unit, model);
  CHECK(boot.accept(line("38 open 3 PENDING 37 1 4 35"), session).read && session == 38 && writes == 6);
}

void terminalCuts(const TMP11x::ProgramPlan& plan) {
  for (bool release : {false, true}) {
    for (std::size_t length = 0; length <= 256; ++length) {
      resetS3Flash();
      CHECK(S3ProgramStorage::provision(unit, model, firstUse));
      {
        S3ProgramStorage owner;
        ProgramJournal journal;
        start(journal, owner);
        CHECK(journal.confirm(1, 4));
        if (release) CHECK(journal.retrieved(1, 35, plan));
        failWrite = writes + (length <= 208 ? 1 : 2);
        prefix = length <= 208 ? length : length - 208;
        CHECK(!(release ? journal.verified() : journal.retrieved(1, 35, plan)));
        CHECK(!journal.current() && writes == failWrite);
      }
      CHECK(!opens(1) && !opens(2));
      CHECK(opens(3) == (length == (release ? 0u : 256u)));
      CHECK(opens(4) == (release && length == 256));
      CHECK(!S3ProgramStorage::provision(unit, model, firstUse));
    }
  }
}

void capacity(const TMP11x::ProgramPlan& plan) {
  const auto fill = [&](bool pending) {
    resetS3Flash();
    CHECK(S3ProgramStorage::provision(unit, model, firstUse));
    S3ProgramStorage owner;
    ProgramJournal journal;
    start(journal, owner);
    // A cancelled poll with no unlock takes two pages. Leave three pages.
    for (unsigned i = 0; i < 2046; ++i) {
      CHECK(journal.confirm(i + 1, 2 * i + 1));
      CHECK(journal.retrieved(i + 1, 2 * i + 2, {}));
    }
    CHECK(journal.confirm(2047, 4093));
    if (pending) {
      CHECK(journal.retrieved(2047, 4094, plan) && journal.verified());
    } else {
      CHECK(journal.retrieved(2047, 4094, {}));
    }
    CHECK(!journal.confirm(2048, 4095) && writes == (pending ? 8192u : 8190u));
  };
  fill(true);
  CHECK(opens(4096) && !opens(4095));
  fill(false);
  CHECK(opens(4095) && !opens(4096));
  flash[256] ^= 1;
  CHECK(!opens(4095));  // Even an earlier damaged dispatch breaks the sequence.
  flash.fill(0xff);
  CHECK(!opens(4095) && !opens(1) && writes == 8190);
}
}  // namespace

void checkS3Storage(const TMP11x::ProgramPlan& plan) {
  localAssignment();
  enrollment();
  bootExchange(plan);
  cuts();
  correlation(plan);
  terminalCuts(plan);
  capacity(plan);
}
