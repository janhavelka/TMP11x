# Likal_coils U2 on COM3 — 2026-12-05

Stage 40 read-only evidence for one Likal_coils sensor head wired directly
to an ESP32-S3 test board on COM3. U2 answers at `0x4B` with DEVICE_ID
`0x0117`. The owner confirmed the part is a TMP117 (TMP117AIDRVR); the
KiCad sheet's TMP112AIDRLR label at that position is wrong. The
[stage 40 report](../../reports/prompt_40.md#physical-session-2026-12-05)
interprets these files.

| Path | Content | Verdict |
| --- | --- | --- |
| `probe/` | IDF 5.5.5 probe source, host script, flash log and raw JSONL. The probe read DEVICE_ID first, then ran one address-only scan of `0x08`–`0x77`. | ID `0x0117`. ACK at `0x2A`, `0x3C`, `0x4B`, `0x50`, `0x51`, `0x54` |
| `bench/` | Bench driver, fixture metadata and the observation image flash log | Reference |
| `154542-73049c4f9ee6/` | First bench attempt. A name collision in the driver stopped it after opening the port. | FAIL, zero bytes exchanged |
| `154556-7737f03b8f2b/` | Complete campaign. The driver wrongly expected `latest` to return OK in bound-only mode. | FAIL, device observations OK, no final counter snapshot |
| `154646-202106fd601b/` | Complete campaign on the same boot with the corrected driver | PASS |

Each run directory holds the runner-format `transcript.jsonl`, `summary.json`
and a SHA-256 `manifest.json`. The bench driver imports the stage 39 runner
modules unmodified. Each summary records the SHA-256 of the driver and of
the runner files it used.

Probe file hashes (SHA-256):

- `probe/main/main.c` `a9b7fc7f7c15d46c9de4da7edb17271076be6752aa4588ef2d13ea8c0bc89bad`
- `probe/probe-id.jsonl` `05c0392992747e4d6f2c6a4056976971d3594b4d71b2948697f1508098cb77a7`
- `probe/probe-scan.jsonl` `de268e0895ea879aeac54b310603866ce04c17b8bed543a07c07c9a078d1a23c`
- Flashed probe application BIN `d0d8e70743b788e7da23cd79b6ac60921085e477f8a7b001e4a0e7d1ef9049f9`
