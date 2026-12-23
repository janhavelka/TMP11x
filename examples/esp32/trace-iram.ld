/* Keep the S3 timing fixture's first CONFIG read off the flash fetch
   path where practical. Both SDKs place these adjacent sections in
   instruction RAM. The regular linker still accounts for shared DRAM. */
SECTIONS
{
  .iram0.trace : ALIGN(4)
  {
    *libesp_driver_i2c.a:i2c_master.*(.literal .literal.* .text .text.*)
    *libhal.a:i2c_hal.*(.literal .literal.* .text .text.*)
    *Wire.cpp.o(.literal .literal.* .text .text.*)
    *esp32-hal-i2c-ng.c.o(.literal .literal.* .text .text.*)
    *Diagnostics.cpp.o*(.literal .literal.* .text .text.*)
    *DeviceEvidence.cpp.o*(.literal .literal.* .text .text.*)
    *RegisterTransport.cpp.o*(.literal .literal.* .text .text.*)
  }
  ASSERT(SIZEOF(.iram0.trace) > 0 &&
         ADDR(.iram0.trace) >= ADDR(.iram0.vectors) + SIZEOF(.iram0.vectors) &&
         ADDR(.iram0.trace) + SIZEOF(.iram0.trace) <= ADDR(.iram0.text),
         "Check S3 trace placement in instruction RAM")
}
INSERT BEFORE .iram0.text;
