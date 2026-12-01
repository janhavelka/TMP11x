"""TMP11x runner tests using literal v1 vectors and damaged wire records."""

import sys
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / "tools"))
from hil_tmp11x_protocol import ProtocolError, checksum, encode_request, iter_replies


def golden(name):
    # Git may check these text vectors out with CRLF. Live R1 records use LF.
    return (HERE / "cli" / name).read_text(encoding="ascii").encode("ascii")


def frame(body):
    return body + b" *" + checksum(body) + b"\n"


class WireTests(unittest.TestCase):
    def test_request_vectors(self):
        self.assertEqual(encode_request(0, 1, "version"), b"Q1 0 1 version *2eb86a90\n")
        for name in ("observation.in", "operations.in"):
            for line in golden(name).splitlines(keepends=True):
                _, session, request, *command, _ = line.decode("ascii").split()
                self.assertEqual(encode_request(int(session), int(request), *command), line)

    def test_request_limits_and_token_injection(self):
        self.assertEqual(len(encode_request(9, 1, "a" * 239)), 257)
        encode_request(2**64 - 1, 2**32 - 1, "a", *(["x"] * 20))
        invalid = [
            (0, 1, "read"), (0, 1, "version", "extra"), (1, 0, "x"), (-1, 1, "x"),
            (2**64, 1, "x"), (1, 2**32, "x"), (True, 1, "x"), (1, 1, ""),
            (1, 1, "x", "a b"), (1, 1, "x\ny"), (1, 1, "x\t"), (1, 1, "°"),
            (1, 1, "a" * 240), (1, 1, "x", *(["a"] * 21)),
        ]
        for args in invalid:
            with self.subTest(args=args), self.assertRaises(ProtocolError):
                encode_request(*args)

    def test_split_golden_records_and_failure_evidence(self):
        for name in ("observation.golden", "fault.golden", "operations.golden"):
            transcript = golden(name)
            records = list(iter_replies(bytes([byte]) for byte in transcript))
            self.assertEqual(records, list(iter_replies([transcript])))
            self.assertEqual(len(records), len(transcript.splitlines()))
            self.assertEqual(records[0]["id"], "null")
            if name == "operations.golden":
                operation = next(i for i, record in enumerate(records) if record["type"] == "operation")
                self.assertEqual(records[operation]["op_status"], "CANCELLED")
                self.assertEqual(records[operation + 1]["status"], "OK")
            if name == "fault.golden":
                terminal = next(r for r in records if r.get("status") == "I2C_SHORT_TRANSFER")
                self.assertEqual((terminal["rows"], terminal["possible_cleared"]), ("2", "57344"))

    def test_record_size_and_eof(self):
        body = golden("observation.golden").splitlines()[0].rsplit(b" *", 1)[0] + b" extra="
        body += b"x" * (1024 - len(frame(body)))
        line = frame(body)
        self.assertEqual(len(line), 1024)
        self.assertIn("extra", next(iter_replies([line])))
        for data in (frame(body + b"x"), line[:-1], line[:-1] + b"\r\n", b"PASS\n", b"\n",
                     line.replace(b"extra=x", b"extra=y")):
            with self.subTest(size=len(data)), self.assertRaises(ProtocolError):
                list(iter_replies([data]))

    def test_invalid_envelope_with_valid_checksum(self):
        body = golden("operations.golden").splitlines()[1].rsplit(b" *", 1)[0]
        for old, new in [
            (b"R1 ", b"R2 "), (b"seq=2", b"seq=02"), (b"id=null", b"id=-0"),
            (b"seq=2", b"seq=18446744073709551616"), (b"cmd=job", b"cmd=job cmd=x"),
            (b"cmd=job type=end", b"type=end cmd=job"), (b"cmd=job", b"cmd="),
            (b"addr=72", b"addr=128"), (b"req=1", b"req=0"), (b"type=end", b"type=other"),
            (b"rows=0", b"rows=1"), (b"detail=0", b"detail=+0"), (b"rows=0", b"data=0"),
            (b"status=OK", b"state=OK"), (b"auto=0", b"auto=\x00"), (b"auto=0", b"x=\xff"),
        ]:
            with self.subTest(new=new), self.assertRaises(ProtocolError):
                list(iter_replies([frame(body.replace(old, new))]))

    def test_boot_and_sequence_continuity(self):
        lines = golden("operations.golden").splitlines(keepends=True)
        # A listener can join mid-boot. Its owner still has to verify bootstrap.
        self.assertEqual(next(iter_replies(lines[1:]))["seq"], "2")
        body = lines[1].rsplit(b" *", 1)[0]
        for bad in (lines[0], lines[2], frame(body.replace(b"session=37", b"session=38"))):
            stream = iter_replies([lines[0] + bad])
            self.assertEqual(next(stream)["seq"], "1")
            with self.assertRaises(ProtocolError):
                next(stream)

    def test_required_boot_metadata_and_error_reason(self):
        boot, version = [line.rsplit(b" *", 1)[0] for line in
                         golden("observation.golden").splitlines()[:2]]
        for body in (boot, version):
            for key in (b"protocol", b"library", b"firmware", b"build", b"target", b"last_req"):
                damaged = b" ".join(word for word in body.split() if not word.startswith(key + b"="))
                with self.subTest(key=key), self.assertRaises(ProtocolError):
                    list(iter_replies([frame(damaged)]))
            for old, new in ((b"protocol=1", b"protocol=2"), (b"last_req=", b"last_req=+"),
                             (b"target=native", b"target=" + b"x" * 65)):
                with self.subTest(new=new), self.assertRaises(ProtocolError):
                    list(iter_replies([frame(body.replace(old, new))]))
            unavailable = frame(body.replace(b"firmware=host-fixture", b"firmware=null"))
            self.assertEqual(next(iter_replies([unavailable]))["firmware"], "null")
        error = golden("fault.golden").splitlines()[1].split(b" reason=", 1)[0]
        for suffix in (b"", b" reason=PASS"):
            with self.assertRaises(ProtocolError):
                list(iter_replies([frame(error + suffix)]))


if __name__ == "__main__":
    unittest.main()
