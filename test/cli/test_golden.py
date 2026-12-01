"""Replay checked-in requests through the compiled fixture, including its byte I/O."""

import difflib
from pathlib import Path
import subprocess
import sys


HERE = Path(__file__).resolve().parent


def stored(name):
    # Git checkouts on Windows may use CRLF for the text fixtures.
    return (HERE / name).read_text(encoding="ascii").encode("ascii")


def checksum(body):
    value = 2166136261
    for byte in body:
        value = ((value ^ byte) * 16777619) & 0xFFFFFFFF
    return f"{value:08x}".encode("ascii")


def fields(line):
    assert line.endswith(b"\n") and b"\r" not in line and len(line) <= 1024, line
    body, integrity = line[:-1].rsplit(b" *", 1)
    assert checksum(body) == integrity, line
    marker, *tokens = body.decode("ascii").split(" ")
    assert marker == "R1"
    record = dict(token.split("=", 1) for token in tokens)
    assert len(record) == len(tokens), "duplicate field"
    return record


def trial(executable, name, args):
    completed = subprocess.run(
        [executable, "--session", "37", *args], input=stored(name + ".in"),
        capture_output=True, timeout=15, check=True,
    )
    assert not completed.stderr, completed.stderr
    lines = completed.stdout.splitlines(keepends=True)
    records = [fields(line) for line in lines]
    assert records[0]["type"] == "session" and records[0]["id"] == "null"
    assert [int(r["seq"]) for r in records] == list(range(1, len(records) + 1))
    assert all(r["session"] == "37" for r in records)
    ends = [r for r in records if r["type"] == "end"]
    assert [int(r["req"]) for r in ends] == list(range(1, len(ends) + 1))
    for end in ends:
        rows = [r for r in records if r["type"] == "row" and r["req"] == end["req"]]
        assert [int(r["index"]) for r in rows] == list(range(len(rows)))
        assert len(rows) == int(end["rows"])
    if name == "observation":
        assert [r["status"] for r in ends] == [
            "OK", "OK", "OK", "MEASUREMENT_NOT_READY", "OK", "OK", "OK",
        ]
        assert ends[1]["reads"] == "0" and ends[1]["id"] == "null"
        assert ends[2]["counts"] == "-128" and ends[2]["cleared"] == "8192"
        assert ends[3]["valid"] == "0" and ends[4]["id"] == "279"
        assert ends[-1]["data_writes"] == "0" and ends[-1]["reads"] == "7"
    else:
        assert [r["status"] for r in ends] == ["I2C_SHORT_TRANSFER", "OK", "INVALID_PARAM", "UNSUPPORTED"]
        assert ends[1]["pointer_writes"] == "3" and ends[1]["reads"] == "3"
        assert ends[1]["data_writes"] == "0"
        assert any(r["type"] == "error" for r in records)
    expected = stored(name + ".golden")
    if completed.stdout != expected:
        diff = difflib.unified_diff(
            expected.decode("ascii").splitlines(), completed.stdout.decode("ascii").splitlines(),
            fromfile=name + ".golden", tofile="compiled fixture", lineterm="",
        )
        raise AssertionError("\n".join(diff))


def interactive_boot(executable):
    # A runner must receive its boot nonce and a reply while stdin stays open.
    proc = subprocess.Popen([executable, "--session", "245"], stdin=subprocess.PIPE, stdout=subprocess.PIPE)
    try:
        assert fields(proc.stdout.readline())["session"] == "245"
        body = b"Q1 245 1 version"
        proc.stdin.write(body + b" *" + checksum(body) + b"\n")
        proc.stdin.flush()
        answer = fields(proc.stdout.readline())
        assert answer["type"] == "end" and answer["req"] == "1" and answer["session"] == "245"
        proc.stdin.close()
        assert proc.wait(timeout=5) == 0
    finally:
        proc.kill()
        proc.wait()
        proc.stdout.close()


if __name__ == "__main__":
    trial(sys.argv[1], "observation", [])
    trial(sys.argv[1], "fault", ["--short-at", "3"])
    interactive_boot(sys.argv[1])
