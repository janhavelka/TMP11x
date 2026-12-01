"""Use the runner's synchronous request path on a live compiled host fixture."""

import asyncio
import json
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from hil_tmp11x_protocol import MODELS
from hil_tmp11x_runner import compiled_fixture


async def exchange(executable, model, library, short_read=False):
    async with compiled_fixture(executable, model, library, short_at=3 if short_read else None) as session:
        await session.connect(bootstrap_id=17 if short_read else None)
        result = await session.observe("dump" if short_read else "eeprom")
        if short_read:
            assert [r["ptr"] for r in result.rows] == ["15", "0"]
            assert result.terminal["status"] == "I2C_SHORT_TRANSFER"
            assert result.terminal["possible_cleared"] == "57344"
        else:
            shadows = ["5", "6", "7", "8"] if model in {"TMP116", "TMP116N"} else ["5", "6", "8"]
            assert [r["ptr"] for r in result.rows] == ["15", "4", *shadows]
            assert result.terminal["status"] == "OK"
            assert result.terminal["shadows"] == str(len(shadows))
        counts = (await session.observe("xfer")).terminal
        assert counts["status"] == "OK" and counts["saturated"] == counts["data_writes"] == "0"
        assert counts["pointer_writes"] == counts["reads"] == str(3 if short_read else len(result.rows))


async def main(executable):
    library = json.loads((ROOT / "library.json").read_text(encoding="utf-8"))["version"]
    for model in sorted(MODELS):
        await asyncio.wait_for(exchange(executable, model, library), 15)
    await asyncio.wait_for(exchange(executable, "TMP117", library, short_read=True), 15)
    print("Six host EEPROM maps and one short-read transaction verified.")


if __name__ == "__main__":
    asyncio.run(main(sys.argv[1]))
