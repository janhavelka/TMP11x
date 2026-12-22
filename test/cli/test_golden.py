"""Replay checked-in requests through the compiled fixture, including its byte I/O."""

import difflib
import os
from pathlib import Path
import subprocess
import sys
from threading import Timer
import time


HERE = Path(__file__).resolve().parent


def stored(name):
    # Git checkouts on Windows may use CRLF for the text fixtures.
    return (HERE / name).read_text(encoding="ascii").encode("ascii")


def checksum(body):
    value = 2166136261
    for byte in body:
        value = ((value ^ byte) * 16777619) & 0xFFFFFFFF
    return f"{value:08x}".encode("ascii")


def fields(line, protocol=1):
    assert line.endswith(b"\n") and b"\r" not in line and len(line) <= 1024, line
    body, integrity = line[:-1].rsplit(b" *", 1)
    assert checksum(body) == integrity, line
    marker, *tokens = body.decode("ascii").split(" ")
    assert marker == f"R{protocol}"
    record = dict(token.split("=", 1) for token in tokens)
    assert len(record) == len(tokens), "duplicate field"
    return record


def trial(executable, name, args, *, protocol=1, requests=None):
    wire = stored((requests or name) + ".in")
    if "--stimulus" in args and "continuous" in args:
        # Virtual millisecond ticks allow FIRST_ACK to elapse deterministically.
        wire = b"".join(i.to_bytes(4, "little") + line
                        for i, line in enumerate(wire.splitlines(keepends=True), 1))
    if name in ("program-direct", "program-reset"):
        with subprocess.Popen([executable, "--first-use", "1", "--clock", "fixed", *args],
                              stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE) as process:
            timer = Timer(15, process.kill)
            timer.start()
            try:
                challenge = process.stdout.readline(129)
                nonce = int(challenge.split()[1])
                assert 1 <= nonce < 2**64
                identity = f"{nonce} native-unit.1 TMP117 75 100000".encode("ascii")
                body = b"B2 " + identity
                assert challenge == body + b" *" + checksum(body) + b"\n"
                authority = b"A2 " + identity + b" 37 provision 1 CLEAN"
                process.stdin.write(authority + b" *" + checksum(authority) + b"\n")
                process.stdin.flush()
                banner = process.stdout.readline(1025)
                assert fields(banner, 2)["program_blocked"] == "0"
                out, err = process.communicate(wire)
                assert process.returncode == 0
                completed = subprocess.CompletedProcess(process.args, process.returncode, banner + out, err)
            finally:
                timer.cancel()
                if process.poll() is None:
                    process.kill()
    else:
        completed = subprocess.run(
            [executable, "--session", "37", "--clock", "fixed", *args], input=wire,
            capture_output=True, timeout=15, check=True,
        )
    assert not completed.stderr, completed.stderr
    lines = completed.stdout.splitlines(keepends=True)
    records = [fields(line, protocol) for line in lines]
    assert records[0]["type"] == "session" and records[0]["id"] == "null"
    assert [int(r["seq"]) for r in records] == list(range(1, len(records) + 1))
    assert all(r["session"] == "37" for r in records)
    ends = [r for r in records if r["type"] == "end"]
    assert [int(r["req"]) for r in ends] == list(range(1, len(ends) + 1))
    for end in ends:
        rows = [r for r in records if r["type"] in ("row", "operation") and r["req"] == end["req"]]
        assert [int(r["index"]) for r in rows] == list(range(len(rows)))
        assert len(rows) == int(end["rows"])
    if name == "protocol2":
        assert records[0]["protocol"] == ends[0]["protocol"] == ends[2]["protocol"] == "2"
        assert ends[0]["last_req"] == "0" and ends[2]["last_req"] == "3"
        assert records[2]["reason"] == "envelope"
        assert ends[1]["pointer_writes"] == ends[1]["reads"] == ends[1]["data_writes"] == "0"
    elif name == "checks":
        op, = (r for r in records if r["type"] == "operation")
        assert ends[3]["state"] == "ACTIVE" and ends[3]["next_poll_ms"] == "108"
        assert ends[5]["status"] == "TOKEN_MISMATCH" and ends[6]["status"] == "OK"
        assert op["op_status"] == "CANCELLED" and op["callbacks"] == "1"
        assert ends[9]["verified_fields"] == "15" and ends[11]["offset_counts"] == "13107"
        assert ends[12]["alert_loss"] == "0" and ends[14]["reads"] == "15"
        assert ends[15]["status"] == "I2C_SHORT_TRANSFER" and ends[15]["verified_fields"] == "0"
        assert ends[16]["alert_loss"] == "1" and ends[17]["reads"] == ends[17]["pointer_writes"] == "16"
        assert ends[17]["data_writes"] == ends[17]["retained_reads"] == "0"
    elif name in ("program-direct", "program-reset"):
        if name == "program-reset":
            reset, snapshot = ends[-4:-2]
            del ends[-4:-2]
        caps, manual, refused, image, before, start, generic, *steps, result, idle, after, reload, counts = ends
        assert records[0]["program_blocked"] == "0" and all(r["addr"] == "75" for r in records)
        assert caps["program"] == "1" and "scratch_write" not in caps and manual["auto"] == "0"
        assert refused["status"] == "INVALID_CONFIG" and image["qualified"] == "1"
        assert before["reads"] == "9" and before["data_writes"] == "0"
        assert start["kind"] == "PROGRAM" and generic["status"] == "BUSY"
        assert all(r["status"] == "IN_PROGRESS" and r["token"] == "1" for r in steps[:-1])
        assert steps[-1]["status"] == "OK" and result["issued"] == result["completed"] == "260"
        assert idle["idle_verified"] == "1"
        if name == "program-reset":
            assert caps["program_reset"] == "1" and reset["participants"] == "75"
            assert reset["idle_req"] == idle["req"] and reload["reset_req"] == reset["req"]
            assert reset["attempted"] == reset["aggregate_ack"] == "1"
            assert reset["status"] == reset["transfer_status"] == reload["status"] == "OK"
            assert result["log_state"] == reset["log_state"] == "PENDING" and reload["log_state"] == "CLEAN"
            assert after["general_calls"] == "0" and snapshot["general_calls"] == counts["general_calls"] == "1"
            for key in ("reads", "pointer_writes", "data_writes", "mux_writes", "retained_reads", "alert_responses"):
                assert after[key] == snapshot[key]
            assert counts["reads"] == counts["pointer_writes"] == str(int(after["reads"]) + 4)
            assert reload["checked"] == "260" and reload["reloaded_locked"] == "1"
            assert reload["mismatched"] == reload["guard_raw"] == reload["eeprom_unsafe"] == "0"
            assert (reload["readback_2"], reload["readback_8"]) == ("1200", "42330")
        else:
            assert reload["idle_req"] == idle["req"]
            # A witness argument cannot relock the fake. Verification stops at EUN.
            assert reload["status"] == "EEPROM_UNSAFE" and reload["guard_raw"] == "32768"
            assert reload["checked"] == reload["reloaded_locked"] == "0" and reload["eeprom_unsafe"] == "1"
            assert counts["reads"] == counts["pointer_writes"] == str(int(after["reads"]) + 2)
        assert counts["data_writes"] == after["data_writes"] == "4"
    elif requests == "program":
        idle, cycle, reload, counts = ends[-4:]
        ends = ends[:-4]
        short = name == "program-fault"
        assert [r["status"] for r in ends[:6]] == [
            "OK", "INVALID_PARAM", "OK", "OK", "BUSY", "TOKEN_MISMATCH"]
        assert ends[2]["reads"] == ends[2]["data_writes"] == "0"
        assert all(r["status"] == "IN_PROGRESS" and r["token"] == "1" for r in ends[6:-3])
        op, = (r for r in records if r["type"] == "operation")
        assert op["kind"] == ends[3]["kind"] == "PROGRAM"
        assert op["op_status"] == ends[-3]["status"] == ("I2C_SHORT_TRANSFER" if short else "OK")
        assert op["callbacks"] == "14" and op["cleared"] == "57344"
        assert [(r["ptr"], r["raw"]) for r in records if r["type"] == "row" and r["cmd"] == "job"] == [
            ("15", "279"), ("5", "4369"), ("6", "8738"), ("8", "17476"), ("4", "0")]
        plan = ends[-2]
        assert plan["status"] == "OK" and plan["selected"] == plan["issued"] == "260"
        assert plan["skipped"] == plan["ambiguous"] == "0" and plan["unlock_status"] == "OK"
        assert (plan["target_2"], plan["target_8"]) == ("1200", "42330")
        assert (plan["completed"], plan["failed"], plan["awaiting_reload"]) == (
            ("4", "256", "0") if short else ("260", "0", "1"))
        assert ends[-1]["reads"] == "10" and ends[-1]["data_writes"] == "4"
        assert idle["idle_verified"] == cycle["simulated"] == "1"
        assert idle["token"] == cycle["token"] == reload["token"] == "1"
        assert cycle["req"] == cycle["cycle_req"] == reload["cycle_req"]
        session, alerts = (r for r in records if r["cmd"] == "program-reload" and r["type"] == "row")
        for key in ("issued", "failed", "completed", "ambiguous", "skipped", "last_possible_write_ms"):
            assert session[key] == plan[key]
        assert alerts["last_config_source"] == "9" and session["awaiting_reload"] == "1"
        assert reload["readback_2"] == "1200" and reload["mismatched"] == reload["guard_raw"] == "0"
        if name == "program-partial":
            assert reload["status"] == "I2C_SHORT_TRANSFER" and reload["failed_ptr"] == "8"
            assert reload["checked"] == "4" and "readback_8" not in reload and reload["eeprom_unsafe"] == "1"
        else:
            assert reload["status"] == "OK" and reload["reloaded_locked"] == "1"
            assert reload["checked"] == "260" and reload["readback_8"] == "42330"
        assert counts["reads"] == counts["pointer_writes"] == "15" and counts["data_writes"] == "4"
    elif name == "scratch":
        rows = [r for r in records if r["type"] == "row"]
        assert ends[2]["scratch_write"] == "1"
        assert [int(r["ptr"]) for r in rows] == [15, 4, 5, 6, 8, 15, 5, 6, 8, 4, 15, 4, 5, 6, 8]
        assert [int(r["raw"]) for r in rows if r["ptr"] == "8"] == [17476, 17476, 42330]
        assert ends[7]["attempted"] == "1" and ends[7]["transfer_status"] == ends[7]["status"] == "OK"
        assert [(r["reads"], r["data_writes"]) for r in ends if r["cmd"] == "xfer"] == [
            ("0", "0"), ("5", "0"), ("10", "1"), ("15", "1")]
    elif name == "scratch-fault":
        assert ends[0]["status"] == "INVALID_PARAM" and ends[1]["reads"] == ends[1]["data_writes"] == "0"
        assert [r["ptr"] for r in records if r["type"] == "row"] == ["15", "5", "6", "7", "8"]
        assert ends[2]["status"] == "I2C_SHORT_TRANSFER" and ends[2]["failed_ptr"] == "4"
        assert ends[2]["transfer_status"] == "null" and ends[2]["attempted"] == ends[3]["data_writes"] == "0"
        assert ends[3]["reads"] == "6"
    elif name == "reset-unverified":
        preflight, = (r for r in records if r["type"] == "row")
        assert preflight["last_config_source"] == "7" and preflight["alert_loss"] == "1"
        assert [int(preflight[k]) for k in ("id_at", "guard_at", "config_at")] == [104, 109, 111]
        assert preflight["config_raw"] == "1024" and ends[9]["command_word"] == "1026"
        assert ends[9]["status"] == "OK" and ends[9]["acknowledged"] == "1"
        assert ends[11]["initialized"] == "0" and ends[12]["trust"] == "UNKNOWN"
        assert ends[13]["status"] == "NOT_INITIALIZED"
        assert [(ends[i]["reads"], ends[i]["data_writes"]) for i in (6, 8, 10, 14)] == [
            ("0", "0"), ("1", "0"), ("4", "1"), ("4", "1")]
    elif name == "trigger-only":
        issue = ends[11]
        assert issue["status"] == "OK" and issue["acknowledged"] == issue["write_attempts"] == "1"
        assert issue["completed_at"] == "126" and issue["generation"] == ends[7]["generation"]
        assert issue["route_may_clear"] == "0" and not {"valid", "fresh", "raw", "ready"} & issue.keys()
        assert ends[13]["trigger_ready"] == ends[13]["ready"] == "1"
        assert ends[15]["valid"] == ends[16]["trigger_ready"] == ends[19]["trigger_ready"] == "0"
        assert [(ends[i]["reads"], ends[i]["data_writes"]) for i in (10, 12, 14, 20)] == [
            ("7", "0"), ("8", "1"), ("9", "1"), ("13", "3")]
    elif name == "retained-temp":
        by_req = {int(end["req"]): end for end in ends}
        for request in (11, 30):
            sample = by_req[request]
            assert sample["status"] == "OK" and sample["source"] == "LATEST" and sample["fresh"] == "0"
            assert sample["counts"] == "-128" and sample["cleared"] == "8192"
        assert by_req[20]["status"] == "I2C_SHORT_TRANSFER" and by_req[20]["possible_cleared"] == "8192"
        assert by_req[22]["at"] == by_req[18]["at"] and by_req[13]["at"] == by_req[11]["at"]
        assert by_req[23]["status"] == by_req[33]["status"] == "MEASUREMENT_NOT_READY"
        assert by_req[28]["status"] == "BUSY"
        op, = (r for r in records if r["type"] == "operation")
        assert op["req"] == "29" and op["op_status"] == "OK" and op["callbacks"] == "1"
        counts = [end for end in ends if end["cmd"] == "xfer"]
        assert [(int(c["reads"]), int(c["retained_reads"])) for c in counts] == [
            (0, 0), (6, 0), (6, 0), (7, 0), (7, 1), (7, 1), (8, 1), (8, 2), (8, 2), (9, 3), (10, 3)]
        assert all(c["pointer_writes"] == c["reads"] and c["data_writes"] == c["mux_writes"] == "0" for c in counts)
    elif name == "power-on-image":
        image, comparison, interrupted, stale = ends[1], ends[3], ends[6], ends[8]
        assert [int(r["ptr"]) for r in records if r["req"] == "2" and r["type"] == "row"] == [15, 4, 1, 2, 3, 5, 6, 7, 8]
        assert image["qualified"] == "1" and image["last_config_source"] == "8"
        assert comparison["image_req"] == image["req"] and comparison["matching_fields"] == "13"
        assert interrupted["status"] == "I2C_SHORT_TRANSFER" and interrupted["failed_ptr"] == "1"
        assert interrupted["possible_cleared"] == "57344" and interrupted["qualified"] == "0"
        assert stale["status"] == "RESULT_NOT_AVAILABLE" and stale["matching_fields"] == "0"
        counts = [end for end in ends if end["cmd"] == "xfer"]
        assert [c["reads"] for c in counts] == ["0", "9", "9", "9", "12"]
        assert all(c["data_writes"] == c["mux_writes"] == "0" for c in counts)
    elif name == "adopt":
        fault, taken, settings = ends[1], ends[-3], ends[-1]
        assert fault["status"] == "I2C_SHORT_TRANSFER" and fault["failed_ptr"] == fault["possible_loss"] == "1"
        assert fault["live_match"] == "0" and fault["config_raw"] == "null"
        op, = (r for r in records if r["type"] == "operation")
        assert op["kind"] == "ADOPT" and op["callbacks"] == "6" and op["op_status"] == "OK"
        assert taken["live_match"] == "1" and taken["defaults_match"] == "0"
        assert settings["trust"] == "VERIFIED" and settings["verified_at"] == taken["config_at"]
        counts = [end for end in ends if end["cmd"] == "xfer"]
        assert [c["reads"] for c in counts] == ["0", "3", "3", "9"]
        assert all(c["data_writes"] == c["mux_writes"] == "0" for c in counts)
    elif requests == "unique-id":
        pointers = ["15", "4", "5", "6", "7", "8"] if records[0]["model"] == "TMP116N" else ["15", "4", "5", "6", "8"]
        assert [r["status"] for r in ends] == ["OK", "OK", "I2C_SHORT_TRANSFER", "OK"]
        for i, sequence in enumerate((pointers, pointers[:-1])):
            scan, counts = ends[2 * i:2 * i + 2]
            assert [r["ptr"] for r in records if r["req"] == scan["req"] and r["type"] == "row"] == sequence
            assert scan["failed_ptr"] == ("8" if i else "null") and scan["provenance"] == "UNKNOWN"
            assert counts["pointer_writes"] == counts["reads"] == str((i + 1) * len(pointers))
            assert counts["data_writes"] == counts["mux_writes"] == "0"
    elif name == "observation":
        assert [r["status"] for r in ends] == [
            "OK", "OK", "OK", "MEASUREMENT_NOT_READY", "OK", "OK", "OK",
        ]
        assert ends[1]["reads"] == "0" and ends[1]["id"] == "null"
        assert ends[2]["counts"] == "-128" and ends[2]["cleared"] == "8192"
        assert ends[3]["valid"] == "0" and ends[4]["id"] == "279"
        assert ends[-1]["data_writes"] == "0" and ends[-1]["reads"] == "7"
    elif name == "fault":
        assert [r["status"] for r in ends] == ["I2C_SHORT_TRANSFER", "OK", "INVALID_PARAM", "NOT_INITIALIZED"]
        assert ends[1]["pointer_writes"] == "3" and ends[1]["reads"] == "3"
        assert ends[1]["data_writes"] == "0"
        assert any(r["type"] == "error" for r in records)
    else:
        assert [r["status"] for r in ends] == ["OK", "OK", "CANCELLED", "TOKEN_MISMATCH", "OK", "OK"]
        assert ends[1]["kind"] == "INITIALIZE" and ends[1]["token"] == "1"
        op, = (r for r in records if r["type"] == "operation")
        assert op["req"] == "5" and op["token"] == "1" and op["op_status"] == "CANCELLED"
        assert op["write_possible"] == "0" and op["last_physical_status"] == "null"
        assert int(op["seq"]) + 1 == int(ends[4]["seq"])
        assert ends[-1]["reads"] == ends[-1]["data_writes"] == "0"
    expected = stored(name + ".golden")
    if completed.stdout != expected:
        diff = difflib.unified_diff(
            expected.decode("ascii").splitlines(), completed.stdout.decode("ascii").splitlines(),
            fromfile=name + ".golden", tofile="compiled fixture", lineterm="",
        )
        raise AssertionError("\n".join(diff))


def protocol_selection(executable):
    for args in (["0"], ["3"], ["02"], ["1", "--protocol", "2"]):
        result = subprocess.run([executable, "--protocol", *args], input=b"", capture_output=True, timeout=5)
        assert result.returncode == 2 and not result.stdout
    # Default v1 must reject a valid Q2 mutation before dispatch or watermark advance.
    commands = (b"Q2 37 1 begin", b"Q1 37 1 xfer")
    wire = b"".join(body + b" *" + checksum(body) + b"\n" for body in commands)
    result = subprocess.run([executable, "--session", "37"], input=wire, capture_output=True, timeout=5, check=True)
    boot, error, counts = map(fields, result.stdout.splitlines(keepends=True))
    assert boot["protocol"] == "1" and error["reason"] == "envelope"
    assert counts["req"] == "1" and counts["status"] == "OK"
    assert counts["pointer_writes"] == counts["reads"] == counts["data_writes"] == counts["mux_writes"] == "0"


def interactive_boot(executable):
    # A runner must receive its boot nonce and a reply while stdin stays open.
    proc = subprocess.Popen([executable, "--session", "245"], stdin=subprocess.PIPE, stdout=subprocess.PIPE)
    timer = Timer(10, proc.kill)
    timer.start()
    try:
        assert fields(proc.stdout.readline())["session"] == "245"
        body = b"Q1 245 1 version"
        proc.stdin.write(body + b" *" + checksum(body) + b"\n")
        proc.stdin.flush()
        answer = fields(proc.stdout.readline())
        assert answer["type"] == "end" and answer["req"] == "1" and answer["session"] == "245"
        body = b"Q1 245 2 watch 2 10"
        proc.stdin.write(body + b" *" + checksum(body) + b"\n")
        proc.stdin.flush()
        admitted = fields(proc.stdout.readline())
        assert admitted["req"] == "2" and admitted["type"] == "end" and admitted["status"] == "OK"
        for index in ("0", "1"):
            sample = fields(proc.stdout.readline())
            assert sample["type"] == "watch" and sample["req"] == "2"
            assert sample["index"] == index and sample["status"] == "OK"
        assert sample["done"] == "1"
        proc.stdin.close()
        assert proc.wait(timeout=5) == 0
    finally:
        timer.cancel()
        proc.kill()
        proc.wait()
        proc.stdout.close()


def fill_pipe(fd):
    if os.name == "nt":
        # Get the actual capacity on all supported Python versions (3.10+).
        import ctypes
        import msvcrt
        size = ctypes.c_ulong()
        handle = ctypes.c_void_p(msvcrt.get_osfhandle(fd))
        assert ctypes.windll.kernel32.GetNamedPipeInfo(handle, None, ctypes.byref(size), None, None)
        assert size.value and os.write(fd, bytes(size.value)) == size.value
        return size.value
    was_blocking = os.get_blocking(fd)
    os.set_blocking(fd, False)
    total = 0
    try:
        for block in (bytes(4096), bytes(1)):
            while True:
                try:
                    total += os.write(fd, block)
                except BlockingIOError:
                    break
    finally:
        os.set_blocking(fd, was_blocking)
    return total


def stalled_output(executable):
    read_fd, write_fd = os.pipe()
    with os.fdopen(read_fd, "rb") as replies, os.fdopen(write_fd, "wb", buffering=0) as writer:
        with subprocess.Popen([executable, "--session", "42"], stdin=subprocess.PIPE, stdout=writer) as proc:
            timer = Timer(10, proc.kill)
            timer.start()
            try:
                assert fields(replies.readline())["type"] == "session"
                filled = fill_pipe(writer.fileno())
                writer.close()
                body = b"Q1 42 1 job start init 1000"
                proc.stdin.write(body + b" *" + checksum(body) + b"\n")
                proc.stdin.flush()
                time.sleep(1.2)  # Hold the admission reply past the operation deadline.
                assert filled and replies.read(filled) == bytes(filled)
                admitted = fields(replies.readline())
                assert admitted["req"] == "1" and admitted["token"] == "1"
                body = b"Q1 42 2 job result 1"
                proc.stdin.write(body + b" *" + checksum(body) + b"\n")
                proc.stdin.flush()
                result = fields(replies.readline())
                assert result["type"] == "operation" and result["op_status"] == "OK", result
                assert result["write_possible"] == "1" and result["token"] == "1"
                end = fields(replies.readline())
                assert end["req"] == "2" and end["status"] == "OK" and end["rows"] == "1"
                proc.stdin.close()
                assert proc.wait(timeout=5) == 0
            finally:
                timer.cancel()
                proc.kill()


if __name__ == "__main__":
    trial(sys.argv[1], "observation", [])
    trial(sys.argv[1], "fault", ["--short-at", "3"])
    trial(sys.argv[1], "operations", [])
    trial(sys.argv[1], "protocol2", ["--protocol", "2"], protocol=2)
    trial(sys.argv[1], "checks", ["--protocol", "2", "--stimulus", "shutdown", "--short-at", "16"], protocol=2)
    trial(sys.argv[1], "reset-unverified", ["--protocol", "2", "--stimulus", "shutdown"], protocol=2)
    trial(sys.argv[1], "trigger-only", ["--protocol", "2", "--stimulus", "shutdown"], protocol=2)
    trial(sys.argv[1], "adopt", ["--protocol", "2", "--stimulus", "continuous", "--short-at", "3"], protocol=2)
    trial(sys.argv[1], "retained-temp", ["--protocol", "2", "--retained-temp", "1", "--stimulus", "continuous",
                                         "--short-at", "10"], protocol=2)
    trial(sys.argv[1], "power-on-image", ["--protocol", "2", "--stimulus", "continuous", "--short-at", "12"], protocol=2)
    for model, short_at in (("TMP116N", "12"), ("TMP117", "10")):
        trial(sys.argv[1], "unique-id-" + model, ["--protocol", "2", "--model", model, "--short-at", short_at],
              protocol=2, requests="unique-id")
    protocol_selection(sys.argv[1])
    interactive_boot(sys.argv[1])
    stalled_output(sys.argv[1])
