#ifndef BUS_H
#define BUS_H

#include <systemc>
#include <tlm>
#include <tlm_utils/simple_initiator_socket.h>
#include <tlm_utils/simple_target_socket.h>

#include "soc_map.h"

// -----------------------------------------------------------------------------
// Bus: a minimal loosely-timed TLM-2.0 router.
//
// The CPU is the single initiator. The bus decodes the transaction address and
// forwards it to either RAM (base-relative offset 0) or the IO block (offset
// relative to IO_BASE), translating the address in place. DMI requests and
// debug transactions are forwarded with the same translation, and DMI
// invalidations from targets are passed back upstream.
// -----------------------------------------------------------------------------
class Bus : public sc_core::sc_module {
public:
  tlm_utils::simple_target_socket<Bus> cpu_socket;   // from CPU
  tlm_utils::simple_initiator_socket<Bus> ram_socket; // to RAM
  tlm_utils::simple_initiator_socket<Bus> io_socket;  // to IO block

  explicit Bus(sc_core::sc_module_name name)
      : sc_module(name), cpu_socket("cpu_socket"), ram_socket("ram_socket"),
        io_socket("io_socket") {
    cpu_socket.register_b_transport(this, &Bus::b_transport);
    cpu_socket.register_get_direct_mem_ptr(this, &Bus::get_direct_mem_ptr);
    cpu_socket.register_transport_dbg(this, &Bus::transport_dbg);
    ram_socket.register_invalidate_direct_mem_ptr(this,
                                                  &Bus::invalidate_direct_mem_ptr);
    io_socket.register_invalidate_direct_mem_ptr(this,
                                                 &Bus::invalidate_direct_mem_ptr);
  }

  void b_transport(tlm::tlm_generic_payload &trans, sc_core::sc_time &delay) {
    sc_dt::uint64 addr = trans.get_address();
    if (soc::in_ram(addr)) {
      trans.set_address(addr - soc::RAM_BASE);
      ram_socket->b_transport(trans, delay);
    } else if (soc::in_io(addr)) {
      trans.set_address(addr - soc::IO_BASE);
      io_socket->b_transport(trans, delay);
    } else {
      trans.set_response_status(tlm::TLM_ADDRESS_ERROR_RESPONSE);
    }
  }

  bool get_direct_mem_ptr(tlm::tlm_generic_payload &trans, tlm::tlm_dmi &dmi) {
    sc_dt::uint64 addr = trans.get_address();
    if (soc::in_ram(addr)) {
      trans.set_address(addr - soc::RAM_BASE);
      bool ok = ram_socket->get_direct_mem_ptr(trans, dmi);
      // Re-base the granted region back into the CPU's address space.
      dmi.set_start_address(dmi.get_start_address() + soc::RAM_BASE);
      dmi.set_end_address(dmi.get_end_address() + soc::RAM_BASE);
      return ok;
    }
    return false; // IO is not DMI-able
  }

  unsigned int transport_dbg(tlm::tlm_generic_payload &trans) {
    sc_dt::uint64 addr = trans.get_address();
    if (soc::in_ram(addr)) {
      trans.set_address(addr - soc::RAM_BASE);
      return ram_socket->transport_dbg(trans);
    } else if (soc::in_io(addr)) {
      trans.set_address(addr - soc::IO_BASE);
      return io_socket->transport_dbg(trans);
    }
    return 0;
  }

  void invalidate_direct_mem_ptr(sc_dt::uint64 start, sc_dt::uint64 end) {
    cpu_socket->invalidate_direct_mem_ptr(start + soc::RAM_BASE,
                                          end + soc::RAM_BASE);
  }
};

#endif // BUS_H
