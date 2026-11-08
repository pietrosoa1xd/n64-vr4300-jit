#include "test_support.hpp"

#include "../cpu/interpreter.hpp"
#include "../jit/jit_compiler.hpp"

#include <array>
#include <cstdint>

namespace {
void compare(const MipsCpuContext& lhs, const MipsCpuContext& rhs,
             const std::array<std::uint8_t, 64>& lhs_memory,
             const std::array<std::uint8_t, 64>& rhs_memory) {
    for (std::size_t i = 0; i < 32; ++i) CHECK(lhs.read_gpr(i) == rhs.read_gpr(i));
    CHECK(lhs.pc() == rhs.pc());
    CHECK(lhs.hi() == rhs.hi() && lhs.lo() == rhs.lo());
    CHECK(lhs.execution_state() == rhs.execution_state());
    CHECK(lhs.exception_code() == rhs.exception_code());
    CHECK(lhs.cp0_status() == rhs.cp0_status());
    CHECK(lhs.cp0_cause() == rhs.cp0_cause());
    CHECK(lhs.cp0_epc() == rhs.cp0_epc());
    CHECK(lhs.cp0_badvaddr() == rhs.cp0_badvaddr());
    CHECK(lhs.in_delay_slot() == rhs.in_delay_slot());
    CHECK(lhs_memory == rhs_memory);
}

void initialize(MipsCpuContext& cpu, std::array<std::uint8_t, 64>& memory) {
    cpu.set_pc(0x1000);
    cpu.set_dram_pointer(memory.data());
    cpu.set_dram_size(memory.size());
    cpu.write_gpr(1, 0xFFFFFFFF80000003ull);
    cpu.write_gpr(2, 0x0000000000000005ull);
    cpu.write_gpr(3, 0x0000000011223344ull);
}

void compare_run(std::span<const std::uint32_t> words) {
    MipsInterpreter interpreter;
    MipsCpuContext expected;
    MipsCpuContext actual;
    std::array<std::uint8_t, 64> expected_memory{};
    std::array<std::uint8_t, 64> actual_memory{};
    initialize(expected, expected_memory);
    initialize(actual, actual_memory);

    (void)interpreter.run_block(expected, words);
    CompiledMipsBlock block(words);
    block.execute(actual);
    compare(expected, actual, expected_memory, actual_memory);
}
}

void test_differential() {
    // This block uses directly emitted ARM64 operations.
    const std::array<std::uint32_t, 12> native_words{
        encode_r(1, 2, 4, 0, 0x21), // ADDU
        encode_i(0x09, 4, 5, -7),  // ADDIU
        encode_r(1, 2, 6, 0, 0x23), // SUBU
        encode_r(1, 2, 7, 0, 0x24), // AND
        encode_r(1, 2, 8, 0, 0x25), // OR
        encode_r(1, 2, 9, 0, 0x26), // XOR
        encode_r(1, 2, 10, 0, 0x27), // NOR
        encode_r(1, 2, 11, 0, 0x2A), // SLT
        encode_r(1, 2, 12, 0, 0x2B), // SLTU
        encode_r(0, 1, 13, 3, 0x00), // SLL
        encode_r(0, 1, 14, 3, 0x02), // SRL
        encode_r(0, 1, 15, 3, 0x03), // SRA
    };
    compare_run(native_words);

    // Memory and control-flow operations currently use the checked reference
    // path from generated AArch64, so their exception/delay semantics match.
    const std::array<std::uint32_t, 5> fallback_words{
        encode_i(0x2B, 0, 3, 0), // SW
        encode_i(0x23, 0, 4, 0), // LW
        encode_i(0x04, 4, 3, 1), // BEQ (taken)
        encode_i(0x09, 0, 5, 99), // delay slot
        encode_i(0x09, 0, 6, 1), // after branch; not executed in this block
    };
    compare_run(fallback_words);

    const std::array<std::uint32_t, 1> exception_words{
        encode_i(0x08, 1, 7, 1), // ADDI signed overflow
    };
    compare_run(exception_words);
}

