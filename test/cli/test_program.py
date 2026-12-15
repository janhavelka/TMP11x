"""Replay PROGRAM with a fake target and check that other builds omit its routes."""

from pathlib import Path
import subprocess
import sys

from test_golden import stored, trial

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools"))
from hil_tmp11x_protocol import ReplyDecoder, encode_request


def isolated(executable, *args):
    binary = Path(executable).read_bytes()
    for marker in (b"program-step", b"confirm-nonvolatile", b"program-idle", b"fixture-power-cycle",
                   b"program-reload", b"fixture-restart"):
        assert marker not in binary
    wire = stored("program.in").splitlines(keepends=True)
    # Try the confirmed start, a step and all finish commands before checking traffic.
    restart = encode_request(37, 36, "fixture-restart", "1", "35", "same-target", "exclusive",
                             "sole-alias", "complete", protocol=2)
    commands = wire[:1] + wire[3:4] + wire[6:7] + [restart] + wire[-4:]
    result = subprocess.run([executable, "--session", "37", "--protocol", "2", *args],
                            input=b"".join(commands), capture_output=True, timeout=5, check=True)
    decoder = ReplyDecoder(protocol=2)
    boot, auto, *refused, counts = map(decoder.decode_line, result.stdout.splitlines(keepends=True))
    assert boot["protocol"] == "2" and auto["auto"] == "0"
    assert len(refused) == 6 and all(row["status"] == "INVALID_PARAM" for row in refused)
    assert counts["data_writes"] == counts["pointer_writes"] == counts["reads"] == "0"


def restart_trial(executable):
    wire = stored("program-restart.in")
    result = subprocess.run([executable, "--session", "37", "--clock", "fixed", "--protocol", "2",
                             "--program-mask", "260"], input=wire, capture_output=True, timeout=15, check=True)
    assert not result.stderr and result.stdout == stored("program-restart.golden")
    lines = result.stdout.splitlines(keepends=True)
    split = next(i for i, line in enumerate(lines) if line.startswith(b"R2 session=38 "))
    decoder = ReplyDecoder(protocol=2)
    old = [decoder.decode_line(line) for line in lines[:split]]
    decoder = ReplyDecoder(protocol=2)
    fresh = [decoder.decode_line(line) for line in lines[split:]]
    assert old[-1]["complete"] == "1" and old[-2]["idle_verified"] == "1"
    boot, initial, premature, stale, idle, cycle, plan, alerts, reload, counts = fresh
    assert boot["restart_req"] == old[-1]["req"] == "38" and boot["restore_status"] == "OK"
    assert boot["id"] == "null" and initial["data_writes"] == initial["reads"] == "0"
    assert premature["status"] == "EEPROM_UNSAFE" and stale["status"] == "TOKEN_MISMATCH"
    assert idle["idle_verified"] == cycle["simulated"] == "1" and alerts["last_config_at"] == "null"
    assert plan["last_possible_write_ms"] == "160" and reload["guard_at"] == "18"
    assert reload["checked"] == "260" and counts["reads"] == "5" and counts["data_writes"] == "0"


def main(executable, dedicated, ordinary, direct):
    v2 = ["--protocol", "2"]
    arm = ["--program-mask", "260"]
    for args in (v2, arm, [*v2, "--program-mask", "16"], [*v2, *arm, *arm],
                 [*v2, *arm, "--retained-temp", "1"], [*v2, *arm, "--scratch-word", "1"]):
        result = subprocess.run([executable, *args], input=b"", capture_output=True, timeout=5)
        assert result.returncode == 2 and not result.stdout
    for name, options in (("program", []), ("program-fault", ["--short-at", "10"]),
                          ("program-partial", ["--short-at", "15"])):
        trial(executable, name, [*v2, *arm, *options], protocol=2, requests="program")
        decoder = ReplyDecoder(protocol=2)
        for line in stored(name + ".golden").splitlines(keepends=True):
            decoder.decode_line(line)
    restart_trial(executable)
    for binary in (executable, direct):
        image = Path(binary).read_bytes()
        for marker in (b"scratch-write", b"confirm-general-call-reset", b"confirm-alert-response"):
            assert marker not in image
        if binary == direct:
            for marker in (b"fixture-restart", b"fixture-power-cycle", b"confirm-power-cycle"):
                assert marker not in image
    pair = subprocess.run([direct, *v2, *arm, "--program-pair", "1"], input=b"", capture_output=True, timeout=5)
    assert pair.returncode == 2 and not pair.stdout
    trial(direct, "program-direct", [*v2, *arm], protocol=2)
    decoder = ReplyDecoder(protocol=2)
    for line in stored("program-direct.golden").splitlines(keepends=True):
        decoder.decode_line(line)
    isolated(dedicated, "--scratch-word", "1")
    isolated(ordinary)
    isolated(ordinary, "--retained-temp", "1")


if __name__ == "__main__":
    main(*sys.argv[1:])
