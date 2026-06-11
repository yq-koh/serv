#ifndef PERIPHERALS_H
#define PERIPHERALS_H

#include <systemc>
#include <tlm>
#include <tlm_utils/simple_target_socket.h>

#include <cstdio>

#include "soc_map.h"

// -----------------------------------------------------------------------------
// IoBlock: a tiny memory-mapped peripheral target.
//
//   IO_BASE + IO_CONSOLE : write a byte -> emitted to stdout (UART-like sink),
//                          mirroring how Servant's bit-banged UART is observed.
//   IO_BASE + IO_HALT    : write non-zero -> sc_stop() ends the simulation.
//   IO_BASE + IO_MTIME   : read -> current simulation time in nanoseconds,
//                          a stand-in free-running counter.
// -----------------------------------------------------------------------------
class IoBlock : public sc_core::sc_module {
public:
  tlm_utils::simple_target_socket<IoBlock> socket;

  explicit IoBlock(sc_core::sc_module_name name)
      : sc_module(name), socket("socket") {
    socket.register_b_transport(this, &IoBlock::b_transport);
  }

  void b_transport(tlm::tlm_generic_payload &trans, sc_core::sc_time &delay) {
    sc_dt::uint64 off = trans.get_address(); // already IO-relative (router subtracts base)
    unsigned char *ptr = trans.get_data_ptr();
    unsigned int len = trans.get_data_length();

    if (trans.get_command() == tlm::TLM_WRITE_COMMAND) {
      uint32_t val = 0;
      for (unsigned i = 0; i < len && i < 4; ++i)
        val |= static_cast<uint32_t>(ptr[i]) << (8 * i);

      if (off == soc::IO_CONSOLE) {
        std::putchar(static_cast<char>(val & 0xff));
        std::fflush(stdout);
      } else if (off == soc::IO_HALT) {
        if (val != 0) {
          SC_REPORT_INFO("IoBlock", "halt requested by software");
          sc_core::sc_stop();
        }
      }
      delay += sc_core::sc_time(5, sc_core::SC_NS);
      trans.set_response_status(tlm::TLM_OK_RESPONSE);
      return;
    }

    if (trans.get_command() == tlm::TLM_READ_COMMAND) {
      uint32_t val = 0;
      if (off == soc::IO_MTIME)
        val = static_cast<uint32_t>(
            sc_core::sc_time_stamp().to_seconds() * 1e9);
      for (unsigned i = 0; i < len && i < 4; ++i)
        ptr[i] = (val >> (8 * i)) & 0xff;
      delay += sc_core::sc_time(5, sc_core::SC_NS);
      trans.set_response_status(tlm::TLM_OK_RESPONSE);
      return;
    }

    trans.set_response_status(tlm::TLM_COMMAND_ERROR_RESPONSE);
  }
};

#endif // PERIPHERALS_H
