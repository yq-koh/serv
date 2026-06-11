#ifndef RV32_CPU_H
#define RV32_CPU_H

#include <systemc>
#include <tlm>
#include <tlm_utils/simple_initiator_socket.h>
#include <tlm_utils/tlm_quantumkeeper.h>

#include <cstdint>

// -----------------------------------------------------------------------------
// Rv32Cpu: a loosely-timed TLM-2.0 model of an RV32I + Zicsr core.
//
// This is a functional (instruction-accurate) model that is ISA-compatible with
// the SERV bit-serial core: it can execute the same RV32I machine code, but it
// does not reproduce SERV's per-bit cycle timing. Timing is approximate (a
// configurable number of cycles per instruction) and synchronised to the rest
// of the platform through a TLM quantum keeper.
//
// Supported: the full RV32I base integer ISA plus the Zicsr extension with
// machine-mode CSRs and trap/ECALL/EBREAK/MRET handling.
// -----------------------------------------------------------------------------
class Rv32Cpu : public sc_core::sc_module {
public:
  tlm_utils::simple_initiator_socket<Rv32Cpu> socket;

  SC_HAS_PROCESS(Rv32Cpu);

  Rv32Cpu(sc_core::sc_module_name name, uint32_t reset_pc = 0x0,
          const sc_core::sc_time &cycle_time = sc_core::sc_time(31250,
                                                               sc_core::SC_PS))
      : sc_module(name), socket("socket"), m_reset_pc(reset_pc),
        m_cycle_time(cycle_time) {
    socket.register_invalidate_direct_mem_ptr(
        this, &Rv32Cpu::invalidate_direct_mem_ptr);
    SC_THREAD(run);
  }

  // Number of executed instructions, for reporting.
  uint64_t instret() const { return m_instret; }
  uint32_t reg(unsigned i) const { return i < 32 ? m_x[i] : 0; }
  uint32_t pc() const { return m_pc; }

private:
  // --- TLM helpers ----------------------------------------------------------
  uint32_t bus_read(uint32_t addr, unsigned bytes, bool &fault);
  void bus_write(uint32_t addr, uint32_t data, unsigned bytes, bool &fault);

  void invalidate_direct_mem_ptr(sc_dt::uint64 start, sc_dt::uint64 end);

  // --- CSR + trap helpers ---------------------------------------------------
  bool csr_read(uint32_t csr, uint32_t &out);
  bool csr_write(uint32_t csr, uint32_t val);
  void take_trap(uint32_t cause, uint32_t tval, bool interrupt);

  // --- main execution -------------------------------------------------------
  void run();
  void step();

  // --- architectural state --------------------------------------------------
  uint32_t m_x[32] = {0};
  uint32_t m_pc = 0;

  // Machine-mode CSRs (Zicsr).
  uint32_t m_mstatus = 0;
  uint32_t m_mie = 0;
  uint32_t m_mip = 0;
  uint32_t m_mtvec = 0;
  uint32_t m_mscratch = 0;
  uint32_t m_mepc = 0;
  uint32_t m_mcause = 0;
  uint32_t m_mtval = 0;
  uint64_t m_cycle = 0;
  uint64_t m_instret = 0;

  // --- configuration / timing ----------------------------------------------
  uint32_t m_reset_pc;
  sc_core::sc_time m_cycle_time;
  tlm_utils::tlm_quantumkeeper m_qk;

  // DMI cache for instruction fetch / data in RAM.
  bool m_dmi_valid = false;
  unsigned char *m_dmi_ptr = nullptr;
  sc_dt::uint64 m_dmi_start = 0;
  sc_dt::uint64 m_dmi_end = 0;
  sc_core::sc_time m_dmi_read_latency = sc_core::SC_ZERO_TIME;
  sc_core::sc_time m_dmi_write_latency = sc_core::SC_ZERO_TIME;
  void try_get_dmi(uint32_t addr);
};

#endif // RV32_CPU_H
