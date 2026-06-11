#include <systemc>
#include <tlm>
#include <tlm_utils/tlm_quantumkeeper.h>

#include <cstdio>
#include <cstring>

#include "bus.h"
#include "memory.h"
#include "peripherals.h"
#include "rv32_cpu.h"
#include "soc_map.h"

using namespace sc_core;

// A tiny hand-assembled RV32I program used when no firmware is supplied.
// It writes "OK\n" to the memory-mapped console and then halts the simulation.
//
//   lui  x5, 0x10000        ; x5 = IO_BASE (0x10000000)
//   addi x6, x0, 'O'        ; 0x4F
//   sw   x6, 0(x5)          ; console <- 'O'
//   addi x6, x0, 'K'        ; 0x4B
//   sw   x6, 0(x5)          ; console <- 'K'
//   addi x6, x0, 10         ; '\n'
//   sw   x6, 0(x5)          ; console <- '\n'
//   addi x6, x0, 1
//   sw   x6, 4(x5)          ; halt <- 1
//   jal  x0, 0              ; spin (never reached once halted)
static const uint32_t kDemoProgram[] = {
    0x100002b7, 0x04f00313, 0x0062a023, 0x04b00313, 0x0062a023,
    0x00a00313, 0x0062a023, 0x00100313, 0x0062a223, 0x0000006f,
};

int sc_main(int argc, char *argv[]) {
  // Loosely-timed: let the CPU run ahead of the rest of the platform up to a
  // global quantum before synchronising.
  tlm_utils::tlm_quantumkeeper::set_global_quantum(sc_time(1, SC_US));

  Rv32Cpu cpu("cpu", soc::RAM_BASE);
  Bus bus("bus");
  Memory ram("ram", soc::RAM_SIZE);
  IoBlock io("io");

  cpu.socket.bind(bus.cpu_socket);
  bus.ram_socket.bind(ram.socket);
  bus.io_socket.bind(io.socket);

  // Load firmware: a SERV-style hex file if given, otherwise the demo program.
  if (argc > 1) {
    if (!ram.load_hex(argv[1])) {
      std::fprintf(stderr, "error: could not load hex file '%s'\n", argv[1]);
      return 1;
    }
    std::printf("[serv-tlm] loaded firmware: %s\n", argv[1]);
  } else {
    ram.load_words(kDemoProgram, sizeof(kDemoProgram) / sizeof(uint32_t));
    std::printf("[serv-tlm] no firmware given; running built-in demo (expect "
                "\"OK\")\n");
  }

  std::printf("[serv-tlm] starting simulation\n--- program output ---\n");
  sc_start();

  std::printf("\n--- end of output ---\n");
  std::printf("[serv-tlm] simulated %.3f us, retired %llu instructions\n",
              sc_time_stamp().to_seconds() * 1e6,
              static_cast<unsigned long long>(cpu.instret()));
  return 0;
}
