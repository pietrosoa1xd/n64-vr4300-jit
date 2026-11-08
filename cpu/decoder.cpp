#include "decoder.hpp"

DecodedMipsInstruction decode_mips(std::uint32_t word) noexcept {
    DecodedMipsInstruction d{
        word,
        MipsOp::Reserved,
        static_cast<std::uint8_t>((word >> 26) & 0x3F),
        static_cast<std::uint8_t>((word >> 21) & 0x1F),
        static_cast<std::uint8_t>((word >> 16) & 0x1F),
        static_cast<std::uint8_t>((word >> 11) & 0x1F),
        static_cast<std::uint8_t>((word >> 6) & 0x1F),
        static_cast<std::uint8_t>(word & 0x3F),
        static_cast<std::uint16_t>(word),
        word & 0x03FFFFFFu,
    };

    if (d.opcode == 0) {
        switch (d.funct) {
        case 0x00: d.op = MipsOp::Sll; break;
        case 0x02: d.op = MipsOp::Srl; break;
        case 0x03: d.op = MipsOp::Sra; break;
        case 0x08: d.op = MipsOp::Jr; break;
        case 0x09: d.op = MipsOp::Jalr; break;
        case 0x20: d.op = MipsOp::Add; break;
        case 0x21: d.op = MipsOp::Addu; break;
        case 0x22: d.op = MipsOp::Sub; break;
        case 0x23: d.op = MipsOp::Subu; break;
        case 0x24: d.op = MipsOp::And; break;
        case 0x25: d.op = MipsOp::Or; break;
        case 0x26: d.op = MipsOp::Xor; break;
        case 0x27: d.op = MipsOp::Nor; break;
        case 0x2A: d.op = MipsOp::Slt; break;
        case 0x2B: d.op = MipsOp::Sltu; break;
        default: break;
        }
        return d;
    }

    switch (d.opcode) {
    case 0x08: d.op = MipsOp::Addi; break;
    case 0x09: d.op = MipsOp::Addiu; break;
    case 0x04: d.op = MipsOp::Beq; break;
    case 0x05: d.op = MipsOp::Bne; break;
    case 0x06: d.op = MipsOp::Blez; break;
    case 0x07: d.op = MipsOp::Bgtz; break;
    case 0x02: d.op = MipsOp::J; break;
    case 0x03: d.op = MipsOp::Jal; break;
    case 0x23: d.op = MipsOp::Lw; break;
    case 0x2B: d.op = MipsOp::Sw; break;
    case 0x20: d.op = MipsOp::Lb; break;
    case 0x24: d.op = MipsOp::Lbu; break;
    case 0x21: d.op = MipsOp::Lh; break;
    case 0x25: d.op = MipsOp::Lhu; break;
    case 0x28: d.op = MipsOp::Sb; break;
    case 0x29: d.op = MipsOp::Sh; break;
    default: break;
    }
    return d;
}

