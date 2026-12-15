#pragma once
#include <cstdint>

constexpr std::uint32_t USB_SERIAL_JTAG_INTR_BUS_RESET = 1u << 9;
std::uint32_t usb_serial_jtag_ll_get_intr_ena_status();
std::uint32_t usb_serial_jtag_ll_get_intraw_mask();
void usb_serial_jtag_ll_clr_intsts_mask(std::uint32_t);
