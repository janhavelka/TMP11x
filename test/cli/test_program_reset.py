"""Exercise the isolated PROGRAM general-call rehearsal and its v2 transcript."""

from pathlib import Path
import subprocess
import sys

from test_golden import stored, trial

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools"))
from hil_tmp11x_protocol import ReplyDecoder


def main(executable, *others):
    direct, program, segment, scratch, ordinary = others
    for binary, required in ((executable, b"--participants"), (direct, b"--program-mask"),
                             (program, b"--program-mask"), (segment, b"--segment-action"),
                             (scratch, b"--scratch-word"), (ordinary, b"--retained-temp")):
        bad = subprocess.run([binary, "--unknown", "1"], input=b"", capture_output=True, timeout=5)
        assert bad.returncode == 2 and not bad.stdout and required in bad.stderr, binary
        if binary in (executable, direct):
            assert b"--session" not in bad.stderr and b"--protocol 2" in bad.stderr
    for other in others:
        binary = Path(other).read_bytes()
        for marker in (b"program-reset", b"witnessed-general-call"):
            assert marker not in binary, other
    binary = Path(executable).read_bytes()
    for marker in (b"witnessed-power-cycle", b"fixture-power-cycle", b"fixture-restart",
                   b"alert-response", b"confirm-alert-response", b"scratch-write"):
        assert marker not in binary, marker
    base = ["--protocol", "2", "--program-mask", "260"]
    grant = ["--segment-action", "general-call-reset", "--participants", "75", "--exclusive", "1"]
    denied = [grant[:i] + grant[i + 2:] for i in range(0, len(grant), 2)]
    denied += [grant + grant[i:i + 2] for i in range(0, len(grant), 2)]
    for i, bad in ((1, "alert-response"), (3, "74"), (3, "75,75"), (3, "75,76"), (5, "0")):
        denied.append(grant[:i] + [bad] + grant[i + 1:])
    for args in denied + [grant + ["--bench", "1"], grant + ["--program-pair", "1"]]:
        result = subprocess.run([executable, "--first-use", "1", "--clock", "fixed", *base, *args],
                                input=b"", capture_output=True, timeout=5)
        assert result.returncode == 2 and not result.stdout, args
    trial(executable, "program-reset", base + grant, protocol=2)
    decoder = ReplyDecoder(protocol=2)
    for line in stored("program-reset.golden").splitlines(keepends=True):
        decoder.decode_line(line)


if __name__ == "__main__":
    main(*sys.argv[1:])
