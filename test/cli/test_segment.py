"""Check both byte streams and the absence of segment commands in other profiles."""

from pathlib import Path
import subprocess
import sys

from test_golden import stored

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools"))
from hil_tmp11x_protocol import ReplyDecoder, encode_request


ACTIONS = ("general-call-reset", "alert-response")


def exchange(executable, wire, *args):
    result = subprocess.run([executable, "--session", "37", "--clock", "fixed", "--protocol", "2", *args],
                            input=wire, capture_output=True, timeout=10, check=True)
    assert not result.stderr
    decoder = ReplyDecoder(protocol=2)
    return result.stdout, [decoder.decode_line(line) for line in result.stdout.splitlines(keepends=True)]


def replay(executable, action):
    wire = stored(action + ".in")
    output, records = exchange(executable, wire, "--segment-action", action)
    assert output == stored(action + ".golden")
    ends = [r for r in records if r["type"] == "end"]
    assert [r["status"] for r in ends] == [
        "OK", "OK", "INVALID_PARAM", "UNSUPPORTED", "OK", "BUSY", "CANCELLED", "BUSY", "OK", "OK", "OK", "OK"]
    operation, = (r for r in records if r["type"] == "operation")
    assert operation["op_status"] == "CANCELLED" and operation["callbacks"] == "0"
    before, evidence, after = ends[-3:]
    assert before["general_calls"] == before["alert_responses"] == "0"
    for counts in (before, after):
        assert counts["data_writes"] == counts["pointer_writes"] == counts["reads"] == counts["retained_reads"] == "0"
    assert evidence["participants"] == "72,72,73"
    if action == "alert-response":
        assert [(r["raw"], r["high"]) for r in records if r["type"] == "row"] == [("145", "1"), ("146", "0")]
        assert evidence["stop"] == "ADDRESS_NACK" and evidence["callbacks"] == after["alert_responses"] == "3"
        assert after["general_calls"] == "0"
    else:
        assert evidence["aggregate_ack"] == evidence["attempted"] == after["general_calls"] == "1"
        assert after["alert_responses"] == "0"


def isolated(executable, *args):
    binary = Path(executable).read_bytes()
    assert all(("confirm-" + action).encode() not in binary for action in ACTIONS)
    wire = (encode_request(37, 1, ACTIONS[0], "72,72,73", "exclusive", "confirm-general-call-reset", protocol=2)
            + encode_request(37, 2, ACTIONS[1], "72,72,73", "3", "exclusive", "confirm-alert-response", protocol=2)
            + encode_request(37, 3, "xfer", protocol=2))
    _, (boot, reset, scan, counts) = exchange(executable, wire, *args)
    assert boot["protocol"] == "2" and reset["status"] == scan["status"] == "INVALID_PARAM"
    assert counts["data_writes"] == counts["pointer_writes"] == counts["reads"] == counts["retained_reads"] == "0"


def main(executable, program, scratch, ordinary):
    for action in ACTIONS:
        replay(executable, action)
    arm = ["--segment-action", ACTIONS[0]]
    v2 = ["--protocol", "2"]
    for options in (arm, v2, [*v2, *arm, "--segment-action", ACTIONS[1]], [*v2, "--segment-action", "both"],
                    [*v2, *arm, "--retained-temp", "1"], [*v2, *arm, "--scratch-word", "1"],
                    [*v2, *arm, "--program-mask", "4"]):
        result = subprocess.run([executable, *options], input=b"", capture_output=True, timeout=5)
        assert result.returncode == 2 and not result.stdout
    isolated(program, "--program-mask", "4")
    isolated(scratch, "--scratch-word", "1")
    isolated(ordinary)
    isolated(ordinary, "--retained-temp", "1")


if __name__ == "__main__":
    main(*sys.argv[1:])
