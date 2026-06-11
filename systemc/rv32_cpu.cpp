#include "rv32_cpu.h"

#include <cstring>
#include <cstdlib>
#include <cstdio>

using namespace sc_core;

// CSR addresses (Zicsr, machine mode).
enum : uint32_t {
  CSR_MSTATUS = 0x300,
  CSR_MISA = 0x301,
  CSR_MIE = 0x304,
  CSR_MTVEC = 0x305,
  CSR_MSCRATCH = 0x340,
  CSR_MEPC = 0x341,
  CSR_MCAUSE = 0x342,
  CSR_MTVAL = 0x343,
  CSR_MIP = 0x344,
  CSR_MCYCLE = 0xB00,
  CSR_MINSTRET = 0xB02,
  CSR_MCYCLEH = 0xB80,
  CSR_MINSTRETH = 0xB82,
  CSR_CYCLE = 0xC00,
  CSR_TIME = 0xC01,
  CSR_INSTRET = 0xC02,
  CSR_CYCLEH = 0xC80,
  CSR_TIMEH = 0xC81,
  CSR_INSTRETH = 0xC82,
  CSR_MVENDORID = 0xF11,
  CSR_MARCHID = 0xF12,
  CSR_MIMPID = 0xF13,
  CSR_MHARTID = 0xF14,
};

// Trap causes (mcause, interrupt bit cleared).
enum : uint32_t {
  EXC_INSTR_MISALIGNED = 0,
  EXC_INSTR_ACCESS = 1,
  EXC_ILLEGAL = 2,
  EXC_BREAKPOINT = 3,
  EXC_LOAD_MISALIGNED = 4,
  EXC_LOAD_ACCESS = 5,
  EXC_STORE_MISALIGNED = 6,
  EXC_STORE_ACCESS = 7,
  EXC_ECALL_M = 11,
};

// mstatus bit fields.
static constexpr uint32_t MSTATUS_MIE = 1u << 3;
static constexpr uint32_t MSTATUS_MPIE = 1u << 7;
static constexpr uint32_t MSTATUS_MPP = 3u << 11;

// MISA: MXL=1 (RV32), 'I' extension bit set.
static constexpr uint32_t MISA_VALUE = 0x40000000u | (1u << 8);

// -----------------------------------------------------------------------------
// TLM bus access (with a DMI fast path for RAM).
// -----------------------------------------------------------------------------
void Rv32Cpu::try_get_dmi(uint32_t addr) {
  tlm::tlm_generic_payload trans;
  tlm::tlm_dmi dmi;
  trans.set_address(addr);
  trans.set_command(tlm::TLM_READ_COMMAND);
  if (socket->get_direct_mem_ptr(trans, dmi) && dmi.is_read_allowed() &&
      dmi.is_write_allowed()) {
    m_dmi_valid = true;
    m_dmi_ptr = dmi.get_dmi_ptr();
    m_dmi_start = dmi.get_start_address();
    m_dmi_end = dmi.get_end_address();
    m_dmi_read_latency = dmi.get_read_latency();
    m_dmi_write_latency = dmi.get_write_latency();
  } else {
    m_dmi_valid = false;
  }
}

void Rv32Cpu::invalidate_direct_mem_ptr(sc_dt::uint64 start, sc_dt::uint64 end) {
  if (m_dmi_valid && !(end < m_dmi_start || start > m_dmi_end))
    m_dmi_valid = false;
}

uint32_t Rv32Cpu::bus_read(uint32_t addr, unsigned bytes, bool &fault) {
  fault = false;

  // DMI fast path.
  if (m_dmi_valid && addr >= m_dmi_start && addr + bytes - 1 <= m_dmi_end) {
    uint32_t val = 0;
    std::memcpy(&val, m_dmi_ptr + (addr - m_dmi_start), bytes);
    m_qk.inc(m_dmi_read_latency);
    return val;
  }

  // Try to establish a DMI mapping for next time; fall through to b_transport.
  try_get_dmi(addr);
  if (m_dmi_valid && addr >= m_dmi_start && addr + bytes - 1 <= m_dmi_end) {
    uint32_t val = 0;
    std::memcpy(&val, m_dmi_ptr + (addr - m_dmi_start), bytes);
    m_qk.inc(m_dmi_read_latency);
    return val;
  }

  uint32_t data = 0;
  tlm::tlm_generic_payload trans;
  trans.set_command(tlm::TLM_READ_COMMAND);
  trans.set_address(addr);
  trans.set_data_ptr(reinterpret_cast<unsigned char *>(&data));
  trans.set_data_length(bytes);
  trans.set_streaming_width(bytes);
  trans.set_byte_enable_ptr(nullptr);
  trans.set_dmi_allowed(false);
  trans.set_response_status(tlm::TLM_INCOMPLETE_RESPONSE);

  sc_time delay = m_qk.get_local_time();
  socket->b_transport(trans, delay);
  m_qk.set(delay);

  if (trans.is_response_error())
    fault = true;
  return data;
}

void Rv32Cpu::bus_write(uint32_t addr, uint32_t data, unsigned bytes,
                        bool &fault) {
  fault = false;

  if (m_dmi_valid && addr >= m_dmi_start && addr + bytes - 1 <= m_dmi_end) {
    std::memcpy(m_dmi_ptr + (addr - m_dmi_start), &data, bytes);
    m_qk.inc(m_dmi_write_latency);
    return;
  }

  tlm::tlm_generic_payload trans;
  trans.set_command(tlm::TLM_WRITE_COMMAND);
  trans.set_address(addr);
  trans.set_data_ptr(reinterpret_cast<unsigned char *>(&data));
  trans.set_data_length(bytes);
  trans.set_streaming_width(bytes);
  trans.set_byte_enable_ptr(nullptr);
  trans.set_dmi_allowed(false);
  trans.set_response_status(tlm::TLM_INCOMPLETE_RESPONSE);

  sc_time delay = m_qk.get_local_time();
  socket->b_transport(trans, delay);
  m_qk.set(delay);

  if (trans.is_response_error())
    fault = true;
}

// -----------------------------------------------------------------------------
// CSR access.
// -----------------------------------------------------------------------------
bool Rv32Cpu::csr_read(uint32_t csr, uint32_t &out) {
  switch (csr) {
  case CSR_MSTATUS: out = m_mstatus; return true;
  case CSR_MISA: out = MISA_VALUE; return true;
  case CSR_MIE: out = m_mie; return true;
  case CSR_MTVEC: out = m_mtvec; return true;
  case CSR_MSCRATCH: out = m_mscratch; return true;
  case CSR_MEPC: out = m_mepc; return true;
  case CSR_MCAUSE: out = m_mcause; return true;
  case CSR_MTVAL: out = m_mtval; return true;
  case CSR_MIP: out = m_mip; return true;
  case CSR_MCYCLE:
  case CSR_CYCLE: out = static_cast<uint32_t>(m_cycle); return true;
  case CSR_MCYCLEH:
  case CSR_CYCLEH: out = static_cast<uint32_t>(m_cycle >> 32); return true;
  case CSR_MINSTRET:
  case CSR_INSTRET: out = static_cast<uint32_t>(m_instret); return true;
  case CSR_MINSTRETH:
  case CSR_INSTRETH: out = static_cast<uint32_t>(m_instret >> 32); return true;
  case CSR_TIME: out = static_cast<uint32_t>(m_cycle); return true;
  case CSR_TIMEH: out = static_cast<uint32_t>(m_cycle >> 32); return true;
  case CSR_MVENDORID:
  case CSR_MARCHID:
  case CSR_MIMPID:
  case CSR_MHARTID: out = 0; return true;
  default: return false;
  }
}

bool Rv32Cpu::csr_write(uint32_t csr, uint32_t val) {
  switch (csr) {
  case CSR_MSTATUS: m_mstatus = val; return true;
  case CSR_MIE: m_mie = val; return true;
  case CSR_MTVEC: m_mtvec = val; return true;
  case CSR_MSCRATCH: m_mscratch = val; return true;
  case CSR_MEPC: m_mepc = val & ~0x3u; return true;
  case CSR_MCAUSE: m_mcause = val; return true;
  case CSR_MTVAL: m_mtval = val; return true;
  case CSR_MIP: m_mip = val; return true;
  // Counters are writable in machine mode.
  case CSR_MCYCLE:
    m_cycle = (m_cycle & 0xffffffff00000000ull) | val; return true;
  case CSR_MCYCLEH:
    m_cycle = (m_cycle & 0xffffffffull) | (uint64_t(val) << 32); return true;
  case CSR_MINSTRET:
    m_instret = (m_instret & 0xffffffff00000000ull) | val; return true;
  case CSR_MINSTRETH:
    m_instret = (m_instret & 0xffffffffull) | (uint64_t(val) << 32); return true;
  // misa and the *id registers are read-only here; silently ignore writes.
  case CSR_MISA:
  case CSR_MVENDORID:
  case CSR_MARCHID:
  case CSR_MIMPID:
  case CSR_MHARTID: return true;
  default: return false;
  }
}

// -----------------------------------------------------------------------------
// Trap entry.
// -----------------------------------------------------------------------------
void Rv32Cpu::take_trap(uint32_t cause, uint32_t tval, bool interrupt) {
  m_mepc = m_pc & ~0x3u;
  m_mcause = (interrupt ? 0x80000000u : 0u) | cause;
  m_mtval = tval;

  uint32_t mie = (m_mstatus & MSTATUS_MIE) ? 1u : 0u;
  m_mstatus &= ~MSTATUS_MPIE;
  m_mstatus |= mie ? MSTATUS_MPIE : 0; // MPIE <- MIE
  m_mstatus &= ~MSTATUS_MIE;           // MIE <- 0
  m_mstatus |= MSTATUS_MPP;            // MPP <- 11 (machine)

  m_pc = m_mtvec & ~0x3u; // direct mode
}

// -----------------------------------------------------------------------------
// Single instruction step.
// -----------------------------------------------------------------------------
void Rv32Cpu::step() {
  const uint32_t cur_pc = m_pc;
  m_cycle++;

  // Fetch (RV32I requires 4-byte aligned instructions).
  if (cur_pc & 0x3u) {
    take_trap(EXC_INSTR_MISALIGNED, cur_pc, false);
    return;
  }
  bool fault = false;
  uint32_t instr = bus_read(cur_pc, 4, fault);
  if (fault) {
    take_trap(EXC_INSTR_ACCESS, cur_pc, false);
    return;
  }

  const uint32_t opcode = instr & 0x7f;
  const uint32_t rd = (instr >> 7) & 0x1f;
  const uint32_t funct3 = (instr >> 12) & 0x7;
  const uint32_t rs1 = (instr >> 15) & 0x1f;
  const uint32_t rs2 = (instr >> 20) & 0x1f;
  const uint32_t funct7 = (instr >> 25) & 0x7f;

  // Immediate decoders.
  auto imm_i = [&]() { return int32_t(instr) >> 20; };
  auto imm_s = [&]() {
    return (int32_t(instr) >> 25 << 5) | ((instr >> 7) & 0x1f);
  };
  auto imm_b = [&]() {
    int32_t v = ((instr >> 31) & 1) << 12 | ((instr >> 7) & 1) << 11 |
                ((instr >> 25) & 0x3f) << 5 | ((instr >> 8) & 0xf) << 1;
    if (v & 0x1000) v |= ~0x1fff; // sign-extend bit 12
    return v;
  };
  auto imm_u = [&]() { return int32_t(instr & 0xfffff000u); };
  auto imm_j = [&]() {
    int32_t v = ((instr >> 31) & 1) << 20 | ((instr >> 12) & 0xff) << 12 |
                ((instr >> 20) & 1) << 11 | ((instr >> 21) & 0x3ff) << 1;
    if (v & 0x100000) v |= ~0x1fffff; // sign-extend bit 20
    return v;
  };

  const uint32_t a = m_x[rs1];
  const uint32_t b = m_x[rs2];
  uint32_t next_pc = cur_pc + 4;
  uint32_t result = 0;
  bool write_rd = false;
  bool illegal = false;

  switch (opcode) {
  case 0x37: // LUI
    result = imm_u(); write_rd = true; break;
  case 0x17: // AUIPC
    result = cur_pc + imm_u(); write_rd = true; break;
  case 0x6f: // JAL
    result = cur_pc + 4; write_rd = true;
    next_pc = cur_pc + imm_j();
    break;
  case 0x67: // JALR
    if (funct3 != 0) { illegal = true; break; }
    result = cur_pc + 4; write_rd = true;
    next_pc = (a + imm_i()) & ~1u;
    break;
  case 0x63: { // BRANCH
    bool taken = false;
    switch (funct3) {
    case 0x0: taken = (a == b); break;            // BEQ
    case 0x1: taken = (a != b); break;            // BNE
    case 0x4: taken = (int32_t(a) < int32_t(b)); break;  // BLT
    case 0x5: taken = (int32_t(a) >= int32_t(b)); break; // BGE
    case 0x6: taken = (a < b); break;             // BLTU
    case 0x7: taken = (a >= b); break;            // BGEU
    default: illegal = true; break;
    }
    if (taken) next_pc = cur_pc + imm_b();
    break;
  }
  case 0x03: { // LOAD
    uint32_t addr = a + imm_i();
    unsigned sz = (funct3 & 0x3) == 0 ? 1 : (funct3 & 0x3) == 1 ? 2 : 4;
    if ((funct3 & 0x3) == 3) { illegal = true; break; }
    if (addr & (sz - 1)) { take_trap(EXC_LOAD_MISALIGNED, addr, false); goto done_timing; }
    bool lf = false;
    uint32_t v = bus_read(addr, sz, lf);
    if (lf) { take_trap(EXC_LOAD_ACCESS, addr, false); goto done_timing; }
    switch (funct3) {
    case 0x0: result = int32_t(int8_t(v)); break;   // LB
    case 0x1: result = int32_t(int16_t(v)); break;  // LH
    case 0x2: result = v; break;                    // LW
    case 0x4: result = uint8_t(v); break;           // LBU
    case 0x5: result = uint16_t(v); break;          // LHU
    default: illegal = true; break;
    }
    write_rd = !illegal;
    break;
  }
  case 0x23: { // STORE
    uint32_t addr = a + imm_s();
    unsigned sz = funct3 == 0 ? 1 : funct3 == 1 ? 2 : funct3 == 2 ? 4 : 0;
    if (sz == 0) { illegal = true; break; }
    if (addr & (sz - 1)) { take_trap(EXC_STORE_MISALIGNED, addr, false); goto done_timing; }
    bool sf = false;
    bus_write(addr, b, sz, sf);
    if (sf) { take_trap(EXC_STORE_ACCESS, addr, false); goto done_timing; }
    break;
  }
  case 0x13: { // OP-IMM
    int32_t imm = imm_i();
    uint32_t shamt = (instr >> 20) & 0x1f;
    switch (funct3) {
    case 0x0: result = a + imm; break;                       // ADDI
    case 0x2: result = (int32_t(a) < imm) ? 1 : 0; break;    // SLTI
    case 0x3: result = (a < uint32_t(imm)) ? 1 : 0; break;   // SLTIU
    case 0x4: result = a ^ imm; break;                       // XORI
    case 0x6: result = a | imm; break;                       // ORI
    case 0x7: result = a & imm; break;                       // ANDI
    case 0x1: // SLLI
      if (funct7 != 0) illegal = true; else result = a << shamt; break;
    case 0x5: // SRLI / SRAI
      if (funct7 == 0) result = a >> shamt;
      else if (funct7 == 0x20) result = int32_t(a) >> shamt;
      else illegal = true;
      break;
    }
    write_rd = !illegal;
    break;
  }
  case 0x33: { // OP
    uint32_t shamt = b & 0x1f;
    if (funct7 == 0x00) {
      switch (funct3) {
      case 0x0: result = a + b; break;                      // ADD
      case 0x1: result = a << shamt; break;                 // SLL
      case 0x2: result = (int32_t(a) < int32_t(b)) ? 1 : 0; break; // SLT
      case 0x3: result = (a < b) ? 1 : 0; break;            // SLTU
      case 0x4: result = a ^ b; break;                      // XOR
      case 0x5: result = a >> shamt; break;                 // SRL
      case 0x6: result = a | b; break;                      // OR
      case 0x7: result = a & b; break;                      // AND
      }
    } else if (funct7 == 0x20) {
      switch (funct3) {
      case 0x0: result = a - b; break;                      // SUB
      case 0x5: result = int32_t(a) >> shamt; break;        // SRA
      default: illegal = true; break;
      }
    } else {
      illegal = true; // (M-extension funct7==0x01 is not modelled here)
    }
    write_rd = !illegal;
    break;
  }
  case 0x0f: // MISC-MEM (FENCE / FENCE.I) -> NOP in this model
    break;
  case 0x73: { // SYSTEM
    if (funct3 == 0) {
      uint32_t imm = (instr >> 20) & 0xfff;
      if (instr == 0x00000073) {        // ECALL
        take_trap(EXC_ECALL_M, 0, false); goto done_timing;
      } else if (instr == 0x00100073) { // EBREAK
        take_trap(EXC_BREAKPOINT, cur_pc, false); goto done_timing;
      } else if (instr == 0x30200073) { // MRET
        uint32_t mpie = (m_mstatus & MSTATUS_MPIE) ? 1u : 0u;
        m_mstatus &= ~MSTATUS_MIE;
        m_mstatus |= mpie ? MSTATUS_MIE : 0; // MIE <- MPIE
        m_mstatus |= MSTATUS_MPIE;           // MPIE <- 1
        m_mstatus &= ~MSTATUS_MPP;           // MPP <- 0
        m_pc = m_mepc;
        goto done_timing;
      } else if (imm == 0x105) {            // WFI -> treat as NOP
        // nothing
      } else {
        illegal = true;
      }
    } else {
      // CSR instructions (Zicsr).
      uint32_t csr = (instr >> 20) & 0xfff;
      bool imm_form = funct3 & 0x4;
      uint32_t src = imm_form ? rs1 /*zimm*/ : a;
      uint32_t old = 0;
      bool readable = csr_read(csr, old);
      uint32_t op = funct3 & 0x3;
      bool do_write = (op == 1) || (src != 0); // CSRRW always writes
      uint32_t newval = old;
      switch (op) {
      case 1: newval = src; break;          // CSRRW
      case 2: newval = old | src; break;    // CSRRS
      case 3: newval = old & ~src; break;   // CSRRC
      default: illegal = true; break;
      }
      if (!illegal) {
        if (!readable && do_write) { illegal = true; }
        else if (!readable && !do_write) { illegal = true; }
        else {
          if (do_write && !csr_write(csr, newval)) illegal = true;
          if (!illegal) { result = old; write_rd = true; }
        }
      }
    }
    break;
  }
  default:
    illegal = true;
    break;
  }

  if (illegal) {
    take_trap(EXC_ILLEGAL, instr, false);
    goto done_timing;
  }

  if (write_rd && rd != 0)
    m_x[rd] = result;
  m_x[0] = 0;
  m_pc = next_pc;
  m_instret++;

done_timing:
  // Approximate timing: charge one cycle for the instruction itself; memory
  // latency was already folded into the quantum by bus_read/bus_write.
  m_qk.inc(m_cycle_time);
}

// -----------------------------------------------------------------------------
// SC_THREAD main loop.
// -----------------------------------------------------------------------------
void Rv32Cpu::run() {
  m_pc = m_reset_pc;
  m_mtvec = m_reset_pc; // default trap vector to reset (overwritten by software)
  m_qk.reset();

  // Optional debugging knobs, controlled by the environment:
  //   SERV_TLM_TRACE=1        : print a per-instruction PC trace to stderr
  //   SERV_TLM_MAX_INSTR=<n>  : stop after n instructions (runaway guard)
  const bool trace = (std::getenv("SERV_TLM_TRACE") != nullptr);
  const char *maxenv = std::getenv("SERV_TLM_MAX_INSTR");
  const uint64_t max_instr = maxenv ? std::strtoull(maxenv, nullptr, 0) : 0;

  while (true) {
    if (trace)
      std::fprintf(stderr, "[%8llu] pc=%08x x1=%08x x2=%08x x3=%08x x5=%08x\n",
                   static_cast<unsigned long long>(m_instret), m_pc, m_x[1],
                   m_x[2], m_x[3], m_x[5]);
    step();
    if (max_instr && m_instret >= max_instr) {
      SC_REPORT_INFO("Rv32Cpu", "max instruction count reached");
      sc_stop();
      return;
    }
    if (m_qk.need_sync())
      m_qk.sync();
  }
}
