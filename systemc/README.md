# SERV-compatible RV32I + Zicsr — SystemC / TLM-2.0 model

This directory contains a **loosely-timed SystemC TLM-2.0** model of a RISC-V
core that is **ISA-compatible with SERV** (the bit-serial core in this repo's
`rtl/`). It executes the same RV32I machine code and adds the **Zicsr**
extension with machine-mode CSRs and trap handling.

## What this is (and is not)

* It is a **functional / instruction-accurate** model: it fetches, decodes, and
  executes whole instructions, with *approximate* loosely-timed (LT) timing and
  a real TLM-2.0 memory bus (blocking transport + DMI + a quantum keeper). This
  is the right abstraction for virtual-platform and SoC integration work.
* It is **not** a cycle-accurate, bit-serial translation of the SERV Verilog.
  SERV processes one bit per clock; this model does not reproduce that per-bit
  timing. If you need cycle-for-cycle equivalence with the RTL, use the Verilog
  core under `rtl/` with a Verilog/Verilator simulation instead.

## ISA coverage

* **RV32I** — the complete base integer instruction set (LUI, AUIPC, JAL, JALR,
  all branches, all loads/stores, OP-IMM, OP, FENCE as NOP).
* **Zicsr** — `CSRRW/S/C` and their immediate forms, machine-mode CSRs
  (`mstatus`, `mie`, `mip`, `mtvec`, `mscratch`, `mepc`, `mcause`, `mtval`,
  `misa`, the `cycle`/`instret` counters, and the read-only `*id` registers).
* **Traps** — illegal instruction, mis-aligned/access faults, `ECALL`,
  `EBREAK`, and `MRET`. (External-interrupt delivery is not modelled.)
* The RISC-V **M** and **C** extensions that SERV optionally supports are
  *not* implemented here (the scope chosen for this model was RV32I + Zicsr).

## Components

| File             | Role                                                          |
| ---------------- | ------------------------------------------------------------- |
| `rv32_cpu.{h,cpp}` | The CPU: a TLM-2.0 initiator running an `SC_THREAD` ISS.     |
| `bus.h`          | Address-decoding TLM router (RAM vs. memory-mapped I/O).       |
| `memory.h`       | RAM target (blocking transport, DMI, `$readmemh`/hex loader). |
| `peripherals.h`  | `IoBlock`: console-out + halt + a free-running time counter.  |
| `soc_map.h`      | Address map constants.                                         |
| `main.cpp`       | `sc_main` that wires CPU → bus → RAM + I/O and loads firmware. |
| `tests/`         | Example programs (assembly source + hex).                     |

### Address map (see `soc_map.h`)

| Region   | Base         | Notes                                            |
| -------- | ------------ | ------------------------------------------------ |
| RAM      | `0x00000000` | 512 KiB; reset/boot vector at base, like SERV.   |
| I/O      | `0x10000000` | `+0x0` console out, `+0x4` halt, `+0x8` mtime.    |

> Note: this is the model's own simple SoC map, **not** the exact Servant SoC
> map. You can run any RV32I+Zicsr hex here, but a binary built for Servant's
> bit-banged UART / GPIO addresses won't drive this console — retarget its I/O
> addresses (or extend `peripherals.h`) to match.

## Building

Requires an Accellera SystemC ≥ 2.3.1 install (which bundles TLM-2.0). Point
`SYSTEMC_HOME` at it:

```sh
make SYSTEMC_HOME=/path/to/systemc
```

The Makefile auto-detects the library subdir (`lib`, `lib64`, `lib-linux64`, …).

## Running

```sh
# Built-in demo: prints "OK" and halts.
make run

# Self-check (demo prints "OK", sum loop prints "7"):
make test

# Run your own SERV-style hex (one 32-bit word per line, like sw/*.hex):
./serv_tlm_sim path/to/firmware.hex
```

### Debugging knobs (environment variables)

| Variable             | Effect                                             |
| -------------------- | -------------------------------------------------- |
| `SERV_TLM_TRACE=1`   | Per-instruction PC/register trace to stderr.       |
| `SERV_TLM_MAX_INSTR=N` | Stop after N instructions (runaway-program guard). |

## Verification status

Built and run against Accellera SystemC 2.3.4. Both bundled examples pass:
the demo prints `OK`; `tests/sumloop.hex` computes sum(1..10)=55 and prints
`'7'`, exercising arithmetic, taken/untaken branches, a backward jump, a
computed-value store, and the halt path. `make test` checks both.
