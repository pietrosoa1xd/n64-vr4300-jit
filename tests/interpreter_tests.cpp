#include "test_support.hpp"

#include "../cpu/decoder.hpp"
#include "../cpu/interpreter.hpp"

#include <array>
#include <cstdint>

namespace {
void test_decode_fields() {
    const auto decoded = decode_mips(encode_i(0x23, 9, 17, -4));
    CHECK(decoded.op == MipsOp::Lw);
    CHECK(decoded.opcode == 0x23);
    CHECK(decoded.rs == 9);
    CHECK(decoded.rt == 17);
    CHECK(decoded.immediate == 0xFFFC);
    CHECK(decoded.signed_immediate() == -4);
}

void test_word_arithmetic_and_zero() {
    MipsInterpreter interpreter;
    MipsCpuContext cpu;
    cpu.set_pc(0x100);
    cpu.write_gpr(1, 0x7FFFFFFF);
    cpu.write_gpr(2, 1);
    CHECK(interpreter.step(cpu, encode_r(1, 2, 3, 0, 0x21)).executed); // ADDU
    CHECK(cpu.read_gpr(3) == 0xFFFFFFFF80000000ull);
    CHECK(cpu.pc() == 0x104);

    CHECK(interpreter.step(cpu, encode_i(0x09, 3, 4, -1)).executed); // ADDIU
    CHECK(cpu.read_gpr(4) == 0x000000007FFFFFFFull);
    CHECK(interpreter.step(cpu, encode_r(3, 2, 5, 0, 0x23)).executed); // SUBU
    CHECK(cpu.read_gpr(5) == 0x000000007FFFFFFFull);
    CHECK(interpreter.step(cpu, encode_i(0x09, 0, 0, 123)).executed);
    CHECK(cpu.read_gpr(0) == 0);
}

void test_logic_comparison_and_shifts() {
    MipsInterpreter interpreter;
    MipsCpuContext cpu;
    cpu.set_pc(0x200);
    cpu.write_gpr(1, 0xFFFFFFFF00000000ull);
    cpu.write_gpr(2, 0x00000000FFFFFFFFull);
    CHECK(interpreter.step(cpu, encode_r(1, 2, 3, 0, 0x24)).executed); // AND
    CHECK(cpu.read_gpr(3) == 0);
    CHECK(interpreter.step(cpu, encode_r(1, 2, 4, 0, 0x25)).executed); // OR
    CHECK(cpu.read_gpr(4) == 0xFFFFFFFFFFFFFFFFull);
    CHECK(interpreter.step(cpu, encode_r(1, 2, 5, 0, 0x26)).executed); // XOR
    CHECK(cpu.read_gpr(5) == 0xFFFFFFFFFFFFFFFFull);
    CHECK(interpreter.step(cpu, encode_r(1, 2, 6, 0, 0x27)).executed); // NOR
    CHECK(cpu.read_gpr(6) == 0);
    CHECK(interpreter.step(cpu, encode_r(1, 2, 7, 0, 0x2A)).executed); // SLT signed
    CHECK(cpu.read_gpr(7) == 1);
    CHECK(interpreter.step(cpu, encode_r(1, 2, 8, 0, 0x2B)).executed); // SLTU
    CHECK(cpu.read_gpr(8) == 0);

    cpu.write_gpr(9, 0xFFFFFFFF80000001ull);
    CHECK(interpreter.step(cpu, encode_r(0, 9, 10, 1, 0x00)).executed); // SLL
    CHECK(cpu.read_gpr(10) == 2);
    CHECK(interpreter.step(cpu, encode_r(0, 9, 11, 1, 0x02)).executed); // SRL
    CHECK(cpu.read_gpr(11) == 0x40000000);
    CHECK(interpreter.step(cpu, encode_r(0, 9, 12, 1, 0x03)).executed); // SRA
    CHECK(cpu.read_gpr(12) == 0xFFFFFFFFC0000000ull);
}

void test_big_endian_memory() {
    MipsInterpreter interpreter;
    MipsCpuContext cpu;
    std::array<std::uint8_t, 32> dram{};
    cpu.set_dram_pointer(dram.data());
    cpu.set_dram_size(dram.size());
    cpu.set_pc(0x300);
    cpu.write_gpr(1, 4);
    cpu.write_gpr(2, 0x1122334480FF7F01ull);

    CHECK(interpreter.step(cpu, encode_i(0x2B, 1, 2, 0)).executed); // SW
    CHECK((std::array<std::uint8_t, 4>{dram[4], dram[5], dram[6], dram[7]} ==
           std::array<std::uint8_t, 4>{0x80, 0xFF, 0x7F, 0x01}));
    CHECK(interpreter.step(cpu, encode_i(0x23, 1, 3, 0)).executed); // LW
    CHECK(cpu.read_gpr(3) == 0xFFFFFFFF80FF7F01ull);
    CHECK(interpreter.step(cpu, encode_i(0x20, 1, 4, 0)).executed); // LB
    CHECK(cpu.read_gpr(4) == 0xFFFFFFFFFFFFFF80ull);
    CHECK(interpreter.step(cpu, encode_i(0x24, 1, 5, 1)).executed); // LBU
    CHECK(cpu.read_gpr(5) == 0xFF);
    CHECK(interpreter.step(cpu, encode_i(0x21, 1, 6, 0)).executed); // LH
    CHECK(cpu.read_gpr(6) == 0xFFFFFFFFFFFF80FFull);
    CHECK(interpreter.step(cpu, encode_i(0x25, 1, 7, 2)).executed); // LHU
    CHECK(cpu.read_gpr(7) == 0x7F01);

    cpu.write_gpr(8, 0xAABBCCDD);
    CHECK(interpreter.step(cpu, encode_i(0x28, 1, 8, 1)).executed); // SB
    CHECK(dram[5] == 0xDD);
    CHECK(interpreter.step(cpu, encode_i(0x29, 1, 8, 2)).executed); // SH
    CHECK(dram[6] == 0xCC && dram[7] == 0xDD);
}

void test_exceptions() {
    MipsInterpreter interpreter;
    MipsCpuContext cpu;
    std::array<std::uint8_t, 16> dram{};
    cpu.set_dram_pointer(dram.data());
    cpu.set_dram_size(dram.size());
    cpu.set_pc(0x400);
    cpu.write_gpr(1, 0x7FFFFFFF);
    CHECK(interpreter.step(cpu, encode_i(0x08, 1, 2, 1)).exception); // ADDI overflow
    CHECK(cpu.exception_code() == MipsExceptionCode::Overflow);
    CHECK(cpu.cp0_epc() == 0x400);
    CHECK(((cpu.cp0_cause() >> 2) & 0x1F) == 12);
    CHECK((cpu.cp0_status() & 2) != 0);
    CHECK(cpu.pc() == 0xFFFFFFFF80000180ull);
    CHECK(cpu.read_gpr(2) == 0);

    cpu.clear_exception(); cpu.set_pc(0x404); cpu.set_cp0_status(0);
    cpu.write_gpr(1, 0x7FFFFFFF); cpu.write_gpr(2, 1);
    CHECK(interpreter.step(cpu, encode_r(1, 2, 3, 0, 0x20)).exception); // ADD overflow
    CHECK(cpu.exception_code() == MipsExceptionCode::Overflow);
    CHECK(cpu.cp0_epc() == 0x404);

    cpu.clear_exception(); cpu.set_pc(0x408); cpu.set_cp0_status(0);
    cpu.write_gpr(1, 0xFFFFFFFF80000000ull); cpu.write_gpr(2, 1);
    CHECK(interpreter.step(cpu, encode_r(1, 2, 3, 0, 0x22)).exception); // SUB overflow
    CHECK(cpu.exception_code() == MipsExceptionCode::Overflow);
    CHECK(cpu.cp0_epc() == 0x408);

    cpu.clear_exception(); cpu.set_pc(0x500); cpu.set_cp0_status(0);
    cpu.write_gpr(1, 1);
    CHECK(interpreter.step(cpu, encode_i(0x23, 1, 2, 0)).exception); // misaligned LW
    CHECK(cpu.exception_code() == MipsExceptionCode::AddressErrorLoad);
    CHECK(cpu.cp0_badvaddr() == 1);

    cpu.clear_exception(); cpu.set_pc(0x600); cpu.set_cp0_status(0);
    cpu.write_gpr(1, 16);
    CHECK(interpreter.step(cpu, encode_i(0x23, 1, 2, 0)).exception); // outside DRAM
    CHECK(cpu.exception_code() == MipsExceptionCode::BusDataError);

    cpu.clear_exception(); cpu.set_pc(0x700); cpu.set_cp0_status(1ull << 22);
    CHECK(interpreter.step(cpu, 0xFFFFFFFFu).exception); // reserved opcode
    CHECK(cpu.exception_code() == MipsExceptionCode::ReservedInstruction);
    CHECK(cpu.pc() == 0xFFFFFFFFBFC00380ull);
}

void test_branches_and_delay_slots() {
    MipsInterpreter interpreter;
    MipsCpuContext cpu;
    cpu.set_pc(0x1000);
    cpu.write_gpr(1, 9);
    cpu.write_gpr(2, 9);
    const std::array<std::uint32_t, 3> taken{
        encode_i(0x04, 1, 2, 2),
        encode_i(0x09, 0, 3, 77),
        encode_i(0x09, 0, 4, 88),
    };
    CHECK(interpreter.run_block(cpu, taken) == 2);
    CHECK(cpu.read_gpr(3) == 77 && cpu.read_gpr(4) == 0);
    CHECK(cpu.pc() == 0x100C && !cpu.in_delay_slot());

    cpu.clear_exception(); cpu.set_pc(0x2000); cpu.set_cp0_status(0);
    cpu.write_gpr(1, 9);
    cpu.write_gpr(2, 9);
    const std::array<std::uint32_t, 2> bne_not_taken{
        encode_i(0x05, 1, 2, -4),
        encode_i(0x09, 0, 3, 5),
    };
    CHECK(interpreter.run_block(cpu, bne_not_taken) == 2);
    CHECK(cpu.pc() == 0x2008 && !cpu.in_delay_slot());
    CHECK(cpu.read_gpr(3) == 5);

    cpu.clear_exception(); cpu.set_pc(0x2100); cpu.set_cp0_status(0);
    cpu.write_gpr(1, 9);
    cpu.write_gpr(2, 10);
    const std::array<std::uint32_t, 2> bne_taken_backward{
        encode_i(0x05, 1, 2, -4),
        encode_i(0x09, 0, 4, 6),
    };
    CHECK(interpreter.run_block(cpu, bne_taken_backward) == 2);
    CHECK(cpu.pc() == 0x20F4 && !cpu.in_delay_slot());
    CHECK(cpu.read_gpr(4) == 6);

    cpu.clear_exception(); cpu.set_pc(0x80000000ull); cpu.set_cp0_status(0);
    const std::array<std::uint32_t, 2> call{
        (0x03u << 26) | 8u, // JAL 0x80000020
        encode_i(0x09, 0, 4, 3),
    };
    CHECK(interpreter.run_block(cpu, call) == 2);
    CHECK(cpu.read_gpr(31) == 0x80000008ull);
    CHECK(cpu.pc() == 0x80000020ull);

    cpu.clear_exception(); cpu.set_pc(0x9000); cpu.set_cp0_status(0);
    cpu.write_gpr(6, 0xA000);
    const std::array<std::uint32_t, 2> jalr{
        encode_r(6, 0, 5, 0, 0x09),
        encode_i(0x09, 0, 7, 1),
    };
    CHECK(interpreter.run_block(cpu, jalr) == 2);
    CHECK(cpu.read_gpr(5) == 0x9008 && cpu.pc() == 0xA000);

    cpu.clear_exception(); cpu.set_pc(0x80000080ull); cpu.set_cp0_status(0);
    const std::array<std::uint32_t, 2> jump{
        (0x02u << 26) | 0x40u, // J 0x80000100
        encode_i(0x09, 0, 8, 1),
    };
    CHECK(interpreter.run_block(cpu, jump) == 2);
    CHECK(cpu.pc() == 0x80000100ull);

    cpu.clear_exception(); cpu.set_pc(0xB000); cpu.set_cp0_status(0);
    cpu.write_gpr(6, 0xC000);
    const std::array<std::uint32_t, 2> jr{
        encode_r(6, 0, 0, 0, 0x08),
        encode_i(0x09, 0, 8, 2),
    };
    CHECK(interpreter.run_block(cpu, jr) == 2);
    CHECK(cpu.pc() == 0xC000);

    cpu.clear_exception(); cpu.set_pc(0xD000); cpu.set_cp0_status(0);
    cpu.write_gpr(1, 0xFFFFFFFFFFFFFFFFull);
    const std::array<std::uint32_t, 2> blez{
        encode_i(0x06, 1, 0, 1),
        encode_i(0x09, 0, 8, 3),
    };
    CHECK(interpreter.run_block(cpu, blez) == 2);
    CHECK(cpu.pc() == 0xD008 && cpu.read_gpr(8) == 3);

    cpu.clear_exception(); cpu.set_pc(0xE000); cpu.set_cp0_status(0);
    cpu.write_gpr(1, 1);
    const std::array<std::uint32_t, 2> bgtz{
        encode_i(0x07, 1, 0, 1),
        encode_i(0x09, 0, 8, 4),
    };
    CHECK(interpreter.run_block(cpu, bgtz) == 2);
    CHECK(cpu.pc() == 0xE008 && cpu.read_gpr(8) == 4);
}

void test_delay_slot_exception_state() {
    MipsInterpreter interpreter;
    MipsCpuContext cpu;
    cpu.set_pc(0x5000);
    const std::array<std::uint32_t, 2> program{
        encode_i(0x04, 0, 0, 1),
        (2u << 26) | 3u, // J in a branch delay slot: reserved by this model.
    };
    CHECK(interpreter.run_block(cpu, program) == 1);
    CHECK(cpu.exception_code() == MipsExceptionCode::ReservedInstruction);
    CHECK(cpu.cp0_epc() == 0x5000);
    CHECK((cpu.cp0_cause() & (1ull << 31)) != 0);

    cpu.clear_exception(); cpu.set_pc(0x6000); cpu.set_cp0_status(0);
    cpu.write_gpr(1, 0x7FFFFFFF);
    const std::array<std::uint32_t, 2> overflow_in_delay{
        encode_i(0x04, 0, 0, 1),
        encode_i(0x08, 1, 2, 1),
    };
    CHECK(interpreter.run_block(cpu, overflow_in_delay) == 1);
    CHECK(cpu.exception_code() == MipsExceptionCode::Overflow);
    CHECK(cpu.cp0_epc() == 0x6000);
    CHECK((cpu.cp0_cause() & (1ull << 31)) != 0);
}
}

void test_interpreter() {
    test_decode_fields();
    test_word_arithmetic_and_zero();
    test_logic_comparison_and_shifts();
    test_big_endian_memory();
    test_exceptions();
    test_branches_and_delay_slots();
    test_delay_slot_exception_state();
}

