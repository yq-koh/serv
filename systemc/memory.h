#ifndef MEMORY_H
#define MEMORY_H

#include <systemc>
#include <tlm>
#include <tlm_utils/simple_target_socket.h>

#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

// -----------------------------------------------------------------------------
// Memory: a loosely-timed TLM-2.0 target modelling the SoC RAM.
//
// Supports blocking transport for byte/half/word (and arbitrary length) reads
// and writes, plus the direct memory interface (DMI) so the CPU can fetch
// instructions without paying transaction overhead in the common case.
// -----------------------------------------------------------------------------
class Memory : public sc_core::sc_module {
public:
  tlm_utils::simple_target_socket<Memory> socket;

  Memory(sc_core::sc_module_name name, sc_dt::uint64 size_bytes,
         const sc_core::sc_time &read_latency = sc_core::sc_time(10, sc_core::SC_NS),
         const sc_core::sc_time &write_latency = sc_core::sc_time(10, sc_core::SC_NS))
      : sc_module(name), socket("socket"), m_size(size_bytes),
        m_read_latency(read_latency), m_write_latency(write_latency),
        m_mem(size_bytes, 0) {
    socket.register_b_transport(this, &Memory::b_transport);
    socket.register_get_direct_mem_ptr(this, &Memory::get_direct_mem_ptr);
    socket.register_transport_dbg(this, &Memory::transport_dbg);
  }

  // Preload a Verilog $readmemh / SERV makehex.py style file: one 32-bit word
  // (8 hex chars) per line, written little-endian starting at offset 0.
  bool load_hex(const std::string &path) {
    std::ifstream in(path);
    if (!in.is_open())
      return false;
    sc_dt::uint64 addr = 0;
    std::string line;
    while (std::getline(in, line)) {
      // Trim comments and whitespace.
      auto hash = line.find_first_of("#/");
      if (hash != std::string::npos)
        line = line.substr(0, hash);
      std::istringstream ls(line);
      std::string tok;
      while (ls >> tok) {
        uint32_t word = static_cast<uint32_t>(std::stoul(tok, nullptr, 16));
        if (addr + 4 > m_size)
          return false;
        m_mem[addr + 0] = word & 0xff;
        m_mem[addr + 1] = (word >> 8) & 0xff;
        m_mem[addr + 2] = (word >> 16) & 0xff;
        m_mem[addr + 3] = (word >> 24) & 0xff;
        addr += 4;
      }
    }
    return true;
  }

  // Load a raw little-endian program image (array of 32-bit words).
  void load_words(const uint32_t *words, size_t count) {
    for (size_t i = 0; i < count && (i * 4 + 4) <= m_size; ++i) {
      m_mem[i * 4 + 0] = words[i] & 0xff;
      m_mem[i * 4 + 1] = (words[i] >> 8) & 0xff;
      m_mem[i * 4 + 2] = (words[i] >> 16) & 0xff;
      m_mem[i * 4 + 3] = (words[i] >> 24) & 0xff;
    }
  }

  void b_transport(tlm::tlm_generic_payload &trans, sc_core::sc_time &delay) {
    tlm::tlm_command cmd = trans.get_command();
    sc_dt::uint64 addr = trans.get_address();
    unsigned char *ptr = trans.get_data_ptr();
    unsigned int len = trans.get_data_length();

    if (addr + len > m_size) {
      trans.set_response_status(tlm::TLM_ADDRESS_ERROR_RESPONSE);
      return;
    }

    if (cmd == tlm::TLM_READ_COMMAND) {
      std::memcpy(ptr, &m_mem[addr], len);
      delay += m_read_latency;
    } else if (cmd == tlm::TLM_WRITE_COMMAND) {
      std::memcpy(&m_mem[addr], ptr, len);
      delay += m_write_latency;
    } else {
      trans.set_response_status(tlm::TLM_COMMAND_ERROR_RESPONSE);
      return;
    }

    // Advertise that DMI is allowed for this region.
    trans.set_dmi_allowed(true);
    trans.set_response_status(tlm::TLM_OK_RESPONSE);
  }

  bool get_direct_mem_ptr(tlm::tlm_generic_payload & /*trans*/,
                          tlm::tlm_dmi &dmi) {
    dmi.allow_read_write();
    dmi.set_dmi_ptr(m_mem.data());
    dmi.set_start_address(0);
    dmi.set_end_address(m_size - 1);
    dmi.set_read_latency(m_read_latency);
    dmi.set_write_latency(m_write_latency);
    return true;
  }

  // Debug (non-timed) access used by loaders/monitors.
  unsigned int transport_dbg(tlm::tlm_generic_payload &trans) {
    sc_dt::uint64 addr = trans.get_address();
    unsigned int len = trans.get_data_length();
    unsigned char *ptr = trans.get_data_ptr();
    if (addr + len > m_size)
      return 0;
    if (trans.get_command() == tlm::TLM_READ_COMMAND)
      std::memcpy(ptr, &m_mem[addr], len);
    else
      std::memcpy(&m_mem[addr], ptr, len);
    return len;
  }

private:
  sc_dt::uint64 m_size;
  sc_core::sc_time m_read_latency;
  sc_core::sc_time m_write_latency;
  std::vector<unsigned char> m_mem;
};

#endif // MEMORY_H
