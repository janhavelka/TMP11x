# TMP11x release checklist

[v1.1.0](https://github.com/janhavelka/TMP11x/releases/tag/v1.1.0)
was published on 2026-12-24 at
[`2e9861a`](https://github.com/janhavelka/TMP11x/commit/2e9861a9d83b41971f08806afbb8f77fd9324dfa).
For a new release, use the candidate version in [library.json](../library.json)
and a new tag. Keep published tags unchanged.

## Upgrade and hardware scope

The [release notes](../CHANGELOG.md#110) cover TMP116, TMP116N, TMP117,
TMP117M, TMP117N and TMP119. Existing calls remain available. Rebuild all
C++ objects against the same headers and library. Check exact version pins,
enum switches and any code that depends on aggregate layouts.

Version 1.1.0 added adoption, trigger-only conversion, job scheduling hints,
retained reads, power-on settings, scratch writes, EEPROM programming,
general-call reset and SMBus alert response. Keep optional callbacks
disabled until their [operating conditions](eeprom-and-reset-policy.md)
are satisfied. The S2/S3 examples speak [protocol 2](cli-protocol.md).

The [hardware record](board-integration.md#fixture-evidence) covers earlier
builds on one confirmed TMP117AIDRVR and a second unit of uncertain grade.
Only the first unit ran the [12-hour watch](hil/2026-12-23-likal-coils-u2-com3/README.md).
The [timing sweep](hil/2026-12-23-likal-coils-u2-com3/timing.md) leaves
missed READY indications possible. Preserve the second unit's restoration
hold. No new firmware image inherits a hardware result or fixture grant.

Outstanding physical checks include the other five models, ALERT pin,
P4 hardware, adapter timing and post-fault quiescence, cold adoption,
trigger-only operation, witnessed reload, scratch and persistent writes,
general-call reset and alert response. See the [coverage matrix](feature-coverage.md).

## Before tagging

1. Compare the candidate with the previous tag. Check the [version mirrors
   and source package](testing.md#version-and-package-checks), README, changelog and
   fixture version replies. Keep earlier hardware receipts unchanged.
2. Run the [host suite](testing.md#host-suite) in Release and with the
   [UBSan trap flags](testing.md#hosted-software-checkpoint). Check public
   Doxygen, documentation links, pinned references and the register ledger.
3. Pack with PlatformIO. Check the [file inventory](../tools/check_package.py)
   and run the [source, extracted and relocated consumers](testing.md#protected-consumers).
   Link the S3 sketch against the candidate archive separately from the
   pinned example.
4. Verify the [CI runs](https://github.com/janhavelka/TMP11x/actions/workflows/ci.yml)
   for each release commit and the exact draft target. Require both host
   compilers, the package job, both Arduino jobs and all three ESP-IDF jobs.
   Check the source revision on each firmware profile.

## Tag and publish

1. Keep the [GitHub release](https://github.com/janhavelka/TMP11x/releases)
   in draft until the owner approves tagging. Check the draft target and
   the package checksum against the verified commit.
2. After approval, push a new annotated `vX.Y.Z` tag at that exact commit.
   Verify its peeled SHA and wait for the **tag's own eight CI jobs**.
   Resolve any failure and repeat the checks before publishing.
3. Publish the draft against the verified tag. Check the release page,
   source links and the downloaded package's SHA-256.
