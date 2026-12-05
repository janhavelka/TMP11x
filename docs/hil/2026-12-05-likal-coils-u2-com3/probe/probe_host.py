"""Send probe commands on one explicit port and keep a raw directional JSONL transcript."""
import json, sys, time
from datetime import datetime, timezone
import serial

port_name, transcript_path, *commands = sys.argv[1:]
with open(transcript_path, "x", encoding="ascii", newline="\n") as log:
    def record(direction, data):
        log.write(json.dumps({"utc": datetime.now(timezone.utc).isoformat(), "monotonic_ns": time.monotonic_ns(),
                              "dir": direction, "hex": data.hex()}) + "\n")
        log.flush()
    port = serial.Serial(port=None, baudrate=115200, timeout=0)
    port.dtr = False
    port.rts = False
    port.port = port_name
    port.open()
    try:
        time.sleep(0.5)
        stale = port.read(4096)
        if stale:
            record("rx_stale", stale)
        for command in commands:
            frame = (command + "\n").encode("ascii")
            record("tx", frame)
            port.write(frame)
            deadline = time.monotonic() + (6.0 if command == "scan" else 2.0)
            buffer = b""
            while time.monotonic() < deadline:
                data = port.read(1024)
                if data:
                    record("rx", data)
                    buffer += data
                    if buffer.endswith(b"\n") and b"P40 " in buffer:
                        break
                else:
                    time.sleep(0.01)
            print(command, "->", buffer.decode("ascii", "replace").strip() or "<no reply>")
    finally:
        port.close()
