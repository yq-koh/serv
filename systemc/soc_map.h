#ifndef SOC_MAP_H
#define SOC_MAP_H

#include <cstdint>

// -----------------------------------------------------------------------------
// Address map for the SERV-compatible TLM virtual platform.
//
// The CPU model is ISA-compatible with the SERV RV32I core, so the layout here
// loosely mirrors the Servant reference SoC: RAM at the reset vector (0x0) and
// a small memory-mapped peripheral region higher up for console/halt control.
// -----------------------------------------------------------------------------
namespace soc {

// Main RAM. Reset/boot vector is the base of RAM, just like SERV.
constexpr uint32_t RAM_BASE = 0x00000000u;
constexpr uint32_t RAM_SIZE = 0x00080000u; // 512 KiB

// Memory-mapped I/O block (console + halt + a free-running timer).
constexpr uint32_t IO_BASE = 0x10000000u;
constexpr uint32_t IO_SIZE = 0x00001000u;

// Offsets within the IO block.
constexpr uint32_t IO_CONSOLE = 0x0000u; // write a byte -> stdout (UART-like sink)
constexpr uint32_t IO_HALT    = 0x0004u; // write non-zero -> stop simulation
constexpr uint32_t IO_MTIME   = 0x0008u; // read: free-running cycle/time counter

inline bool in_ram(uint32_t addr) {
  return addr >= RAM_BASE && addr < RAM_BASE + RAM_SIZE;
}

inline bool in_io(uint32_t addr) {
  return addr >= IO_BASE && addr < IO_BASE + IO_SIZE;
}

} // namespace soc

#endif // SOC_MAP_H
