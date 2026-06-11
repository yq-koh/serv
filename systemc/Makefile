# Build the SERV-compatible RV32I + Zicsr TLM-2.0 model.
#
# Requires an Accellera SystemC (>= 2.3.1, which bundles TLM-2.0) installation.
# Point SYSTEMC_HOME at it, e.g.:
#
#   make SYSTEMC_HOME=/opt/systemc
#
# or export SYSTEMC_HOME in your environment.

SYSTEMC_HOME ?= /usr/local/systemc

# Try to auto-detect the library directory (lib, lib64, lib-linux64, ...).
SYSTEMC_LIBDIR ?= $(firstword $(wildcard \
    $(SYSTEMC_HOME)/lib \
    $(SYSTEMC_HOME)/lib64 \
    $(SYSTEMC_HOME)/lib-linux64 \
    $(SYSTEMC_HOME)/lib-linux))

CXX      ?= g++
CXXSTD   ?= -std=c++17
CXXFLAGS ?= $(CXXSTD) -O2 -Wall -Wextra -I$(SYSTEMC_HOME)/include
LDFLAGS  ?= -L$(SYSTEMC_LIBDIR) -Wl,-rpath,$(SYSTEMC_LIBDIR)
LDLIBS   ?= -lsystemc -lm

TARGET  := serv_tlm_sim
HEADERS := soc_map.h memory.h peripherals.h bus.h rv32_cpu.h
SRCS    := main.cpp rv32_cpu.cpp
OBJS    := $(SRCS:.cpp=.o)

.PHONY: all clean run test

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CXX) $(CXXFLAGS) $(OBJS) -o $@ $(LDFLAGS) $(LDLIBS)

%.o: %.cpp $(HEADERS)
	$(CXX) $(CXXFLAGS) -c $< -o $@

# Run the built-in demo (prints "OK").
run: $(TARGET)
	./$(TARGET)

# Self-check: the demo must print "OK" and the sum loop must print "7".
test: $(TARGET)
	@echo "== demo (expect OK) =="; ./$(TARGET) | grep -q '^OK$$' && echo PASS || (echo FAIL; exit 1)
	@echo "== sumloop (expect 7) =="; ./$(TARGET) tests/sumloop.hex | grep -q '^7$$' && echo PASS || (echo FAIL; exit 1)

clean:
	rm -f $(OBJS) $(TARGET)
