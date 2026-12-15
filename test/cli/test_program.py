"""Replay PROGRAM with a fake target and check that other builds omit its routes."""

from pathlib import Path
import subprocess
import sys

from test_golden import stored, trial

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools"))
from hil_tmp11x_protocol import ReplyDecoder


def isolated(executable, *args):
    binary = Path(executable).read_bytes()
    for marker in (b"program-step", b"confirm-nonvolatile", b"program-idle", b"fixture-power-cycle", b"program-reload"):
        assert marker not in binary
    wire = stored("program.in").splitlines(keepends=True)
    # Try the confirmed start, a step and all finish commands before checking traffic.
    commands = wire[:1] + wire[3:4] + wire[6:7] + wire[-4:]
    result = subprocess.run([executable, "--session", "37", "--protocol", "2", *args],
                            input=b"".join(commands), capture_output=True, timeout=5, check=True)
    decoder = ReplyDecoder(protocol=2)
    boot, auto, *refused, counts = map(decoder.decode_line, result.stdout.splitlines(keepends=True))
    assert boot["protocol"] == "2" and auto["auto"] == "0"
    assert len(refused) == 5 and all(row["status"] == "INVALID_PARAM" for row in refused)
    assert counts["data_writes"] == counts["pointer_writes"] == counts["reads"] == "0"


def main(executable, dedicated, ordinary):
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
    isolated(dedicated, "--scratch-word", "1")
    isolated(ordinary)
    isolated(ordinary, "--retained-temp", "1")


if __name__ == "__main__":
    main(*sys.argv[1:])
