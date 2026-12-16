"""Versioned TMP11x wire framing. Campaigns validate command payloads."""

import re
from collections.abc import Iterable, Iterator


U32_MAX = (1 << 32) - 1
U64_MAX = (1 << 64) - 1
ENVELOPE = ("session", "seq", "req", "cmd", "type", "index", "model", "addr", "id")
MODELS = {"TMP116", "TMP116N", "TMP117", "TMP117M", "TMP117N", "TMP119"}


class ProtocolError(ValueError):
    """Malformed frame or loss of stream continuity."""


def require_scope(verify):
    """A verifier may raise on denial or return an explicit False."""
    if verify() is False:
        raise ProtocolError("operation scope denied")


def checksum(body: bytes) -> bytes:
    value = 2166136261
    for byte in body:
        value = ((value ^ byte) * 16777619) & U32_MAX
    return f"{value:08x}".encode("ascii")


def _check_protocol(protocol: int) -> None:
    if type(protocol) is not int or protocol not in (1, 2):
        raise ProtocolError("unsupported wire protocol")


def encode_request(session: int, request: int, command: str, *args: str, protocol: int = 1) -> bytes:
    """Frame one command from individual tokens. The caller owns ID allocation."""
    _check_protocol(protocol)
    if type(session) is not int or not 0 <= session <= U64_MAX:
        raise ProtocolError("session outside uint64 range")
    if type(request) is not int or not 1 <= request <= U32_MAX:
        raise ProtocolError("request outside nonzero uint32 range")
    if session == 0 and (command != "version" or args):
        raise ProtocolError("only version can bootstrap a session")
    if 4 + len(args) > 24:
        raise ProtocolError("request exceeds 24 tokens")
    tokens = (f"Q{protocol}", str(session), str(request), command, *args)
    if any(not isinstance(token, str) or not re.fullmatch(r"[!-~]{1,256}", token)
           for token in tokens):
        raise ProtocolError("request requires individual printable ASCII tokens")
    body = " ".join(tokens).encode("ascii")
    if len(body) + 10 > 256:
        raise ProtocolError("request exceeds 256 bytes before delimiter")
    return body + b" *" + checksum(body) + b"\n"


def integer(fields: dict[str, str], key: str, minimum: int, maximum: int) -> int:
    token = fields.get(key, "")
    if not re.fullmatch(r"0|-?[1-9][0-9]*", token):
        raise ProtocolError(f"missing or noncanonical {key}")
    value = int(token)
    if not minimum <= value <= maximum:
        raise ProtocolError(f"{key} outside [{minimum}, {maximum}]")
    return value


def _decode(line: bytes, protocol: int) -> dict[str, str]:
    # The stream reader has already removed LF and checked the record length.
    body, separator, digest = line.rpartition(b" *")
    if not separator or digest != checksum(body):
        raise ProtocolError("invalid reply checksum")
    if not body.startswith(f"R{protocol} ".encode("ascii")) or not re.fullmatch(rb"[ -~]+", body):
        raise ProtocolError(f"invalid R{protocol} prefix or nonprintable byte")
    fields = {}
    for token in body[3:].decode("ascii").split(" "):
        key, sep, value = token.partition("=")
        if not sep or not key or not value or "=" in value or "*" in token or key in fields:
            raise ProtocolError("invalid or duplicate reply field")
        fields[key] = value
    if tuple(fields)[:len(ENVELOPE)] != ENVELOPE:
        raise ProtocolError("incomplete or out-of-order reply envelope")
    _check_envelope(fields, protocol)
    return fields


def _check_envelope(fields: dict[str, str], protocol: int) -> None:
    integer(fields, "session", 1, U64_MAX)
    seq = integer(fields, "seq", 1, U64_MAX)
    req = integer(fields, "req", 0, U32_MAX)
    kind = fields["type"]
    if kind not in {"session", "error", "row", "end", "operation", "watch"}:
        raise ProtocolError("unknown reply type")
    if seq == 1 and kind != "session":
        raise ProtocolError("first boot record must be a session announcement")
    if fields["model"] == "null":
        if fields["addr"] != "null":
            raise ProtocolError("unbound reply has an address")
    else:
        if fields["model"] not in MODELS:
            raise ProtocolError("unknown selected model")
        integer(fields, "addr", 0x48, 0x4B)
    if fields["id"] != "null":
        integer(fields, "id", 0, 0xFFFF)
    if kind in {"session", "error"}:
        if req or fields["cmd"] != "null" or fields["index"] != "0":
            raise ProtocolError("invalid uncorrelated reply")
        if kind == "session" and seq != 1:
            raise ProtocolError("session announcement must start the boot sequence")
        if kind == "error" and fields.get("reason") not in {
            "invalid_byte", "line_too_long", "rx_loss", "unterminated", "envelope",
            "checksum", "session", "request_order", "invalid_write_count", "output_loss",
        }:
            raise ProtocolError("missing or unknown framing error reason")
    else:
        if not req:
            raise ProtocolError("correlated reply requires a nonzero request")
        if kind == "end":
            rows = integer(fields, "rows", 0, 10)
            integer(fields, "index", rows, rows)
        else:
            integer(fields, "index", 0, 65534 if kind == "watch" else 9)
        if kind in {"end", "watch"}:
            integer(fields, "detail", -(1 << 31), (1 << 31) - 1)
            if not re.fullmatch(r"[A-Z][A-Z_0-9]*", fields.get("status", "")):
                raise ProtocolError("missing or malformed status")
    if kind == "session" or (kind == "end" and fields["cmd"] == "version"
                             and fields["status"] == "OK"):
        if fields.get("protocol") != str(protocol) or fields.get("library") in {None, "null"}:
            raise ProtocolError("missing library or incompatible protocol version")
        for key, limit in (("firmware", 96), ("build", 96), ("target", 64)):
            if key not in fields or len(fields[key]) > limit:
                raise ProtocolError(f"missing or oversized {key} metadata")
        integer(fields, "last_req", 0, U32_MAX)


class ReplyDecoder:
    """Validate consecutive LF-terminated records for one boot and selected protocol."""

    def __init__(self, *, protocol: int = 1):
        _check_protocol(protocol)
        self._protocol = protocol
        self.session = None
        self.previous_seq = 0

    def decode_line(self, line: bytes) -> dict[str, str]:
        if len(line) > 1024 or not line.endswith(b"\n"):
            raise ProtocolError("oversized or unterminated reply")
        fields = _decode(line[:-1], self._protocol)
        seq = int(fields["seq"])
        if self.session is not None:
            if self.session != fields["session"]:
                raise ProtocolError("boot session changed")
            if seq != self.previous_seq + 1:
                raise ProtocolError("missing, duplicate or out-of-order sequence")
        self.session = fields["session"]
        self.previous_seq = seq
        return fields


def iter_replies(chunks: Iterable[bytes], *, protocol: int = 1) -> Iterator[dict[str, str]]:
    """Yield complete records from one boot, retaining at most one partial line.

    End the input iterable at true EOF. The caller captures raw bytes, bounds
    transport time and total traffic, and matches records to sent requests.
    """
    line = bytearray()
    decoder = ReplyDecoder(protocol=protocol)
    for chunk in chunks:
        for byte in chunk:
            if byte != 10:
                if len(line) >= 1023:
                    raise ProtocolError("reply exceeds 1024 bytes including LF")
                line.append(byte)
                continue
            line.append(byte)
            fields = decoder.decode_line(bytes(line))
            line.clear()
            yield fields
    if line:
        raise ProtocolError("unterminated reply at EOF")
