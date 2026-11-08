#pragma once

#include <bit>
#include <cstdint>

enum class MipsOp : std::uint8_t {
    Reserved,
    Add, Addu, Addi, Addiu, Sub, Subu,
    And, Or, Xor, Nor, Slt, Sltu,
    Sll, Srl, Sra,
    Lw, Sw, Lb, Lbu, Lh, Lhu, Sb, Sh,
    Beq, Bne, Blez, Bgtz, J, Jal, Jr, Jalr,
};

struct DecodedMipsInstruction final {
    std::uint32_t raw{};
    MipsOp op{MipsOp::Reserved};
    std::uint8_t opcode{};
    std::uint8_t rs{};
    std::uint8_t rt{};
    std::uint8_t rd{};
    std::uint8_t shamt{};
    std::uint8_t funct{};
    std::uint16_t immediate{};
    std::uint32_t index{};

    [[nodiscard]] constexpr std::int32_t signed_immediate() const noexcept {
        return std::bit_cast<std::int16_t>(immediate);
    }
};

[[nodiscard]] DecodedMipsInstruction decode_mips(std::uint32_t word) noexcept;

