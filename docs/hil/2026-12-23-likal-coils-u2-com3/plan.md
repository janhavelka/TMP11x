# Independent 12-hour TEMP watch on COM3

The [first attempt](../2026-12-22-likal-coils-u2-com3/172930-e2add7db91f4/summary.json)
stopped on a 98 ms gap at the start of window 414. The original controller
was restored. Keep that failure and all samples separate. Start again
from zero under the same live owner request, after a fresh backup and
verification. Use a separate archive and match the S3 and the full
[original live sensor profile](../2026-12-22-likal-coils-u2-com3/stress-plan.md).
No sensor changes. Use the same reviewed Arduino bench image on 400 kHz
direct, same runner revision and pySerial 3.5. Select Python 3.13.15 for
its high-resolution monotonic clock on this Windows host.

Keep 432,001 ordinary reads, 100 ms interval and all stock checks,
including the 99 ms minimum accepted timestamp gap. Set `--soak-window
6000` to reduce host-paced boundaries from 720 to 72. Check 73 counter
windows, complete sample and response order, zero data writes, same
boot throughout, every adjacent step at most 1 °C and all values in
0 to 60 °C. Require at least 43,200 s from first to last reading on both
device and host. On success recheck the read-only profile on the same
boot. Independently restore and verify the full controller flash on exit.
