"""Replay two direct PROGRAM jobs on one exclusive serial double."""

import asyncio
from copy import deepcopy
from hashlib import sha256
from pathlib import Path
import sys
import unittest
from unittest.mock import patch

from test_hil_program_serial import (
    SerialFixture, WITNESS, budget, encoded, finish_pending, native, program_and_restore,
)


class PairedFixture(SerialFixture):
    def prepare(self, *, high=1200, data=42330, reset=False):
        self.seed(self.clean)
        self.reset_port()
        self.args.mode = "program-dispatch"
        self.args.job_timeout_ms = 30000
        self.args.program_words = f"2:{high},8:{data}"
        self.source.write_bytes(encoded(dict(self.scope, program_words=self.args.program_words)))

        def profile(limit, word):
            return (f"4 shutdown 0 1 0 {limit} alert low threshold unmanaged keep keep {word} keep "
                    "confirm-nonvolatile acknowledge-traceability-loss")

        self.requests = self.paired_frames(260, (profile(high, data), profile(0, 17476)),
                                           skip=self.args.program_words == self.args.restore_words, reset=reset)
        self.images = [i for i, req in enumerate(self.requests, 1) if b" power-on-image " in req]
        self.assertEqual(len(self.images), 4)
        self.start = self.images[2] + 2

    def reset_veto_script(self):
        self.source.write_bytes(encoded(self.scope))
        self.finish_script(lost_ack=True)
        self.alter(1, "program=1", "program=1 program_reset=1")
        for i, reply in enumerate(self.responses):
            if b" cmd=xfer " in reply:
                self.alter(i, "mux_writes=0", "mux_writes=0 general_calls=0 alert_responses=0")

    def pair(self, cycle):
        try:
            return asyncio.run(program_and_restore(self.args, self.log, witness=WITNESS, power_cycle=cycle))
        finally:
            self.assertFalse(self.port.is_open)
            self.assertLessEqual(self.opens, 1)

    def pending_restoration(self):
        saved = self.held()["journal"]["restore"]["terminal"]
        result = saved["result_request"]
        self.finish_script(restart=True)
        self.alter(0, "log_generation=3", "log_generation=6")
        self.alter(0, "result_req=36", f"result_req={result}")
        for req in (2, 5):
            self.alter(req, "token=36", f"token={result}")
        self.alter(5, "log_generation=4", "log_generation=7")
        self.alter(5, "last_possible_write_ms=180", f"last_possible_write_ms={saved['last_possible_write_ms']}")
        for old, new in (("2=1200", "2=0"), ("8=42330", "8=17476")):
            self.alter(5, old, new)
        self.alter(7, "raw=1200 counts=1200", "raw=0 counts=0")
        self.alter(7, "raw=42330", "raw=17476")


class SerialRestoration(PairedFixture):
    def test_pair_across_clock_wrap(self):
        self.prepare()
        # Wrap inside the fresh restoration preimage, retaining the
        # first CONFIG alert from the original boot on all four scans.
        self.wrap_clock(140)
        job = self.pair(self.cycle)
        self.assertEqual(self.port.sent.splitlines(keepends=True)[1:], self.requests)
        self.assertEqual((job["closed"], job["log_generation"], job["log_state"]), (True, 7, "CLEAN"))
        self.assertEqual((job["restore_finish"]["reads"], job["restore_finish"]["writes"]), (66, 8))
        record = self.record()
        visit, = record["visits"]
        self.assertEqual(self.pin.read_bytes(), self.checkpoint(record))
        self.assertEqual(visit["charged"], {"2": 2, "8": 2})
        self.assertTrue(visit["closed"])
        self.assertEqual(visit["before_restore"], visit["program"]["after"])
        self.assertEqual(visit["restore"]["after"]["8"], 17476)
        journal = visit["journal"]
        self.assertEqual(journal, job["restore_finish"]["journal"])
        self.assertEqual([w["writes"] for w in journal["restore"]["writes"]], [4, 5, 6, 7])
        for write in journal["restore"]["writes"][2:]:
            self.assertEqual(write["before"], {"15": 279, "5": 4369, "6": 8738, "8": 42330})
            self.assertEqual(write["after"], {"15": 279, "5": 4369, "6": 8738, "8": 17476})
        with self.assertRaisesRegex(ValueError, "insufficient"):
            budget.preview(self.path, job["grant"]["scope"])

    def test_skip_credit_only_after_closure(self):
        for data, charge in ((17476, 0), (42330, 2)):
            self.prepare(high=0, data=data)

            def observe():
                self.respond()
                if self.port.sent.endswith(self.requests[-1]):
                    self.assertTrue(self.held()["program"]["verified"])

            self.port.after_write = observe
            job = self.pair(self.cycle if charge else None)
            self.assertTrue(job["closed"])
            self.assertEqual(job["log_generation"], 7 if charge else 5)
            self.assertEqual(self.port.sent.count(b"program-reload"), charge)
            self.assertEqual(job["restore_finish"]["writes"], 6 if charge else 0)
            self.assertEqual(self.record()["visits"][0]["charged"], {"2": 0, "8": charge})

    def test_skip_credit_requires_distinct_jobs(self):
        self.prepare(high=0, data=17476)
        self.assertTrue(self.pair(None)["closed"])
        record = self.record()
        visit, = record["visits"]
        # Duplicate the first skipped job while retaining the later
        # generation numbers and recomputing both file digests.
        visit["journal"]["restore"] = deepcopy(visit["journal"]["program"])
        visit["restore"]["journal_sha256"] = sha256(encoded(visit["journal"]["restore"])).hexdigest()
        for earlier, later in zip(visit["log"]["program"], visit["log"]["restore"]):
            later.update(earlier, generation=later["generation"])
        self.seed(record)
        self.reset_port()
        self.args.mode = "program-boot"
        with patch("secrets.randbelow", return_value=56):
            self.blocked()
        self.assertEqual(self.opens, 0)

    def test_no_restoration_after_failed_program(self):
        self.finish_script(lost_ack=True)
        job = self.pair(self.cycle)
        self.assertFalse(job["closed"])
        self.assertNotIn("restoration", job)
        self.assertEqual(self.port.sent.count(b"job start"), 1)
        self.assertIsNone(self.held()["before_restore"])

    def test_require_cycle_before_dispatch(self):
        self.args.mode = "program-dispatch"
        self.args.job_timeout_ms = 30000
        with self.assertRaises(ValueError):
            self.pair(None)
        self.assertEqual(self.opens, 0)
        self.assertFalse(self.record()["visits"])

    def test_fresh_image_required(self):
        for delta, old, new in ((0, "raw=4369", "raw=4370"), (0, "first_at=10", "first_at=139"),
                                (0, "at=135", "at=131"), (1, "data_writes=4", "data_writes=5")):
            self.prepare()
            self.alter(self.images[2] + delta, old, new)
            with self.subTest(field=old), self.assertRaises(ValueError):
                self.pair(self.cycle)
            self.assertEqual(self.port.sent.count(b"job start"), 1)
            self.assertIsNone(self.held()["before_restore"])

    def test_second_job_correlation(self):
        for delta, old, new in ((0, "token=2", "token=1"), (1, "reads=42", "reads=43"),
                                (2, "log_generation=5", "log_generation=2"), (2, "write_possible=0", "write_possible=1")):
            self.prepare()
            self.alter(self.start + delta, old, new)
            with self.subTest(field=old), self.assertRaises(ValueError):
                self.pair(self.cycle)
            self.assertLessEqual(self.port.sent.count(b"job program-step 2 "), 1)
            self.assertIsNone(self.held()["restore"])

    def test_lost_restoration_write(self):
        self.prepare()
        # The first location follows shutdown, unlock and a guard.
        self.responses[self.start + 22] = b""
        with self.assertRaises(asyncio.TimeoutError):
            self.pair(self.cycle)
        entry = self.held()["journal"]["restore"]
        self.assertEqual(entry["writes"][-1]["pointer"], 2)
        self.assertIsNone(entry["writes"][-1]["observed"])
        self.assertEqual(self.record()["controller"]["state"], "DISPATCH")
        self.reset_port()
        with patch("secrets.randbelow", return_value=56), self.assertRaises(ValueError):
            self.pair(self.cycle)
        self.assertEqual(self.opens, 0)

    def test_revoked_during_restore_fragment(self):
        self.prepare()
        self.port.chunk = 22
        prefix = self.requests[self.start + 21][:22]

        def revoke():
            self.respond()
            if self.port.sent.endswith(prefix):
                last = self.held()["journal"]["restore"]["writes"][-1]
                self.assertEqual(last["target"], 0)
                self.assertIsNone(last["observed"])
                self.source.write_bytes(self.source.read_bytes() + b" ")

        self.port.after_write = revoke
        with self.assertRaises(ValueError):
            self.pair(self.cycle)
        self.assertTrue(self.port.sent.endswith(prefix))
        self.assertIsNone(self.held()["restore"])

    def test_stale_cycle(self):
        self.prepare()
        cycles = []

        async def replay(request):
            cycles.append(await self.cycle(request))
            return cycles[0]

        with self.assertRaises(ValueError):
            self.pair(replay)
        self.assertEqual([c["token"] for c in cycles], ["1", "2"])
        self.assertEqual(self.port.sent.count(b"program-reload"), 1)
        self.assertIsNone(self.held()["restore"])
        self.assertEqual(self.record()["controller"]["state"], "PENDING")

    def test_pending_restoration_only_finishes_saved_result(self):
        self.prepare()
        idle = next(i for i, req in enumerate(self.requests, 1) if b"program-idle 2 " in req)
        self.responses[idle] = b""
        with self.assertRaises(asyncio.TimeoutError):
            self.pair(self.cycle)
        pending = self.record()
        def resume():
            with patch("secrets.randbelow", return_value=56):
                return asyncio.run(finish_pending(self.args, self.log, power_cycle=self.cycle))

        for field in ("token", "admission_request"):
            record = deepcopy(pending)
            visit, = record["visits"]
            visit["journal"]["restore"][field] = visit["journal"]["program"][field]
            if field == "token":
                for step in visit["log"]["restore"]:
                    step["token"] = 1
            self.seed(record)
            self.finish_script(restart=True)
            with self.subTest(field=field):
                with self.assertRaises(ValueError):
                    resume()
                self.assertEqual(self.opens, 0)

        self.seed(pending)
        self.pending_restoration()
        proof = resume()
        self.assertTrue(proof["finish"]["verified"])
        self.assertEqual(proof["finish"]["phase"], "restore")
        self.assertNotIn(b" job ", self.port.sent)
        self.assertFalse(self.responses)
        visit, = self.record()["visits"]
        self.assertTrue(visit["closed"])
        self.assertEqual(visit["charged"], {"2": 2, "8": 2})

    def test_final_unselected_mismatch(self):
        self.prepare()
        self.alter(self.images[-1], "raw=4369", "raw=4370")
        job = self.pair(self.cycle)
        self.assertFalse(job["closed"])
        self.assertEqual(job["log_state"], "CLEAN")
        self.assertFalse(self.held()["restore"]["verified"])


if __name__ == "__main__":
    native.EXE = Path(sys.argv.pop(1)).resolve()
    unittest.main()
