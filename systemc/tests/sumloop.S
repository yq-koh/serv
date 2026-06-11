# sumloop.S — reference assembly for tests/sumloop.hex
#
# Computes sum(1..10) = 55, writes it to the memory-mapped console (byte 55 is
# ASCII '7'), then halts. Exercises ADDI, ADD, BGE (taken + not-taken), a
# backward JAL, and a store of a computed value.
#
# IO_BASE = 0x10000000 ; console at +0x0, halt at +0x4 (see ../soc_map.h)
#
# Assemble + convert with the SERV toolchain, e.g.:
#   riscv64-unknown-elf-gcc -march=rv32i -mabi=ilp32 -nostdlib -Ttext=0 \
#       -o sumloop.elf sumloop.S
#   riscv64-unknown-elf-objcopy -O binary sumloop.elf sumloop.bin
#   python3 ../../sw/makehex.py sumloop.bin 16 > sumloop.hex

    lui   x5, 0x10000      # x5 = IO_BASE
    addi  x1, x0, 0        # sum = 0
    addi  x2, x0, 1        # i = 1
    addi  x3, x0, 11       # limit = 11
loop:
    bge   x2, x3, done     # while (i < 11)
    add   x1, x1, x2       #   sum += i
    addi  x2, x2, 1        #   i++
    jal   x0, loop
done:
    sw    x1, 0(x5)        # console <- sum  (55 -> '7')
    addi  x6, x0, 1
    sw    x6, 4(x5)        # halt <- 1
    jal   x0, 0            # spin (not reached once halted)
