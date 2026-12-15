"""Exclusive S3 PROGRAM boot verification. No CLI command or enrollment path."""

from contextlib import closing
from copy import copy
import math

from check_fixture_flash import check_program_files
import hil_tmp11x_budget as budget
from hil_tmp11x_images import _verified_application
from hil_tmp11x_owner import Owner
from hil_tmp11x_program import _selection
from hil_tmp11x_protocol import ENVELOPE, ProtocolError
from hil_tmp11x_runner import ExpectedTarget, ObservationSession
import hil_tmp11x_serial as serial


def _image(args):
    row, image, inventory_sha = _verified_application(args, serial.INVENTORY)
    if row["profile"] != "program" or row["protocol"] != 2:
        raise serial.Blocked("expected a direct S3 PROGRAM receipt")
    flash_sha = check_program_files(args.image, image, row, importing=True)
    if flash_sha != args.flash_sha256:
        raise serial.Blocked("PROGRAM flash manifest differs from the selected archive")
    return {**row, "inventory_sha256": inventory_sha, "flash_sha256": flash_sha}


def _grant(args):
    review = serial.grant_bytes(args.grant_interpretation) if args.grant_interpretation else None
    return serial.check_grant(serial.grant_bytes(args.grant), args, review)


def _quiet(wire):
    if not wire.port.is_open or wire.input:
        raise ProtocolError("lost PROGRAM port or buffered suffix")
    extra = wire.port.read(1)
    if extra:
        wire.record("rx", extra)
        raise ProtocolError("unexpected input during PROGRAM boot")
    if not wire.port.is_open:
        raise ProtocolError("lost PROGRAM port during read")


async def _exchange(session, owner, verify):
    wire = session.reader
    challenge = await wire.readline(128)
    session._count(len(challenge))
    _quiet(wire)
    verify()
    session._check_deadline()
    authority = owner.authorize(challenge)

    def before_write():
        verify()
        owner.check_boot_claim()
        _quiet(wire)

    session._count(len(authority))
    wire.write(authority)
    await wire.drain_until(session._deadline, before_write=before_write)
    boot = await session._connect(None)
    fields = {*ENVELOPE, "protocol", "library", "firmware", "build", "target", "last_req",
              "program_blocked", "physical_unit", "log_generation", "log_state"}
    if owner.state == "PENDING":
        fields.update(("restore_status", "result_req", "eeprom_unsafe"))
    if set(boot) != fields:
        raise ProtocolError("unexpected PROGRAM session fields")
    verify()
    _quiet(wire)
    return boot


async def verify_boot(args, transcript):
    """Verify one previously enrolled controller and close without sending any Q2.

    The owner supplies a protected checkpoint outside the ledger directory,
    a reviewed flash manifest digest and exclusive access to the named port.
    All failures are terminal. Never join an existing boot or replay A2.
    """
    args = copy(args)
    if (args.mode != "program-boot" or args.confirm_nonvolatile is not True
            or type(args.acknowledge_traceability_loss) is not bool
            or getattr(args, "provision_log", False) or args.grant == "-" or args.checkpoint is None
            or not all(isinstance(s, str) and s.strip() for s in (args.fixture, args.port, args.library))
            or args.address != 75 or args.bus_hz != 100000 or args.peers != "none"
            or not math.isfinite(args.timeout) or not 0 < args.timeout <= 5):
        raise serial.Blocked("expected a bounded exclusive open on the enrolled S3 PROGRAM route")
    grant = _grant(args)
    targets, restore, _ = budget.check_plan(grant["scope"])
    for words in (targets, restore):
        _selection(args.model, words, args.acknowledge_traceability_loss)
    image = _image(args)
    owner = Owner(args.ledger, grant, checkpoint=args.checkpoint)
    expected = ExpectedTarget(args.library, image["source"], image["elf_sha256"],
                              image["target"], args.model, args.address, protocol=2)

    def verify():
        if _grant(args) != grant or _image(args) != image:
            raise serial.Blocked("PROGRAM authority or archive changed")

    verify()
    with closing(serial.open_port(args, exclusive=True)) as port:
        wire = serial.SerialWire(port, transcript, limit=128 + 257 + 1024)
        session = ObservationSession(wire, wire, expected, timeout=args.timeout, byte_limit=wire.limit)
        boot = await session._bounded(_exchange, session, owner, verify)
        # Clear the durable claim only after an on-time, correlated R2.
        if not port.is_open:
            raise ProtocolError("lost PROGRAM port before acknowledgement")
        owner.boot(boot)
        return dict(image=image, grant=grant, boot=boot)
