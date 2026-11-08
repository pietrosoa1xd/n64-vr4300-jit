#include "jit_compiler.hpp"

#include "n64_cpu_context.hpp"

#include <limits>
#include <stdexcept>
#include <vector>

namespace {

constexpr std::uint8_t kSpecial = 0x00;
constexpr std::uint8_t kAddi = 0x08;
constexpr std::uint8_t kLw = 0x23;
constexpr std::uint8_t kSw = 0x2B;
constexpr std::uint8_t kAdd = 0x20;
constexpr std::uint8_t kSub = 0x22;
constexpr std::uint8_t kJr = 0x08;

constexpr unsigned kContext = 0; // x0: function argument, preserved throughout.
constexpr unsigned kBase = 9;
constexpr unsigned kImmediate = 10;
constexpr unsigned kAddress = 11;
constexpr unsigned kDram = 12;
constexpr unsigned kValue = 13;
constexpr unsigned kZero = 31;

void emit(std::vector<std::uint32_t>& code, std::uint32_t instruction) {
    code.push_back(instruction);
}

void emit_mov_x(std::vector<std::uint32_t>& code, unsigned destination, unsigned source) {
    // ORR Xd, XZR, Xm is the AArch64 MOV Xd, Xm alias.
    emit(code, 0xAA0003E0u | (source << 16) | destination);
}

void emit_load_x(std::vector<std::uint32_t>& code, unsigned destination,
                 unsigned base, std::size_t byte_offset) {
    if ((byte_offset & 7u) != 0 || byte_offset / 8 > 0xFFF) {
        throw std::logic_error("unaligned or oversized context X-register offset");
    }
    emit(code, 0xF9400000u | (static_cast<std::uint32_t>(byte_offset / 8) << 10) |
                   (base << 5) | destination);
}

void emit_store_x(std::vector<std::uint32_t>& code, unsigned source,
                  unsigned base, std::size_t byte_offset) {
    if ((byte_offset & 7u) != 0 || byte_offset / 8 > 0xFFF) {
        throw std::logic_error("unaligned or oversized context X-register offset");
    }
    emit(code, 0xF9000000u | (static_cast<std::uint32_t>(byte_offset / 8) << 10) |
                   (base << 5) | source);
}

void emit_load_mips_gpr(std::vector<std::uint32_t>& code,
                        unsigned destination, std::uint8_t source) {
    if (source == 0) {
        emit_mov_x(code, destination, kZero);
    } else {
        emit_load_x(code, destination, kContext, MipsCpuContext::gpr_offset(source));
    }
}

void emit_store_mips_gpr(std::vector<std::uint32_t>& code,
                         unsigned source, std::uint8_t destination) {
    if (destination != 0) {
        emit_store_x(code, source, kContext, MipsCpuContext::gpr_offset(destination));
    }
}

void emit_mov_imm_x(std::vector<std::uint32_t>& code, unsigned destination,
                    std::uint64_t value) {
    // MOVZ initializes one halfword; MOVK inserts each remaining halfword.
    for (unsigned halfword = 0; halfword != 4; ++halfword) {
        const auto immediate = static_cast<std::uint32_t>((value >> (halfword * 16)) & 0xFFFF);
        const std::uint32_t base = halfword == 0 ? 0xD2800000u : 0xF2800000u;
        emit(code, base | (halfword << 21) | (immediate << 5) | destination);
    }
}

void emit_add_x(std::vector<std::uint32_t>& code, unsigned destination,
                unsigned left, unsigned right) {
    emit(code, 0x8B000000u | (right << 16) | (left << 5) | destination);
}

void emit_word_alu(std::vector<std::uint32_t>& code, std::uint8_t operation,
                   std::uint8_t rs, std::uint8_t rt, std::uint8_t rd) {
    emit_load_mips_gpr(code, kBase, rs);
    emit_load_mips_gpr(code, kImmediate, rt);
    const std::uint32_t base = operation == kAdd ? 0x0B000000u : 0x4B000000u;
    // 32-bit ARM arithmetic gives the VR4300 ADD/SUB low-word result.
    emit(code, base | (kImmediate << 16) | (kBase << 5) | kValue);
    // MIPS III word arithmetic sign-extends its 32-bit result to 64 bits.
    emit(code, 0x93407C00u | (kValue << 5) | kValue); // SXTW X13, W13
    emit_store_mips_gpr(code, kValue, rd);
}

void emit_effective_address(std::vector<std::uint32_t>& code,
                            const DecodedInstruction& instruction) {
    emit_load_mips_gpr(code, kBase, instruction.rs);
    const auto signed_offset = static_cast<std::int64_t>(instruction.signed_immediate());
    emit_mov_imm_x(code, kImmediate, static_cast<std::uint64_t>(signed_offset));
    emit_add_x(code, kAddress, kBase, kImmediate);
    emit_load_x(code, kDram, kContext, MipsCpuContext::dram_pointer_offset());
    emit_add_x(code, kAddress, kDram, kAddress);
}

void emit_load_word(std::vector<std::uint32_t>& code,
                    const DecodedInstruction& instruction) {
    emit_effective_address(code, instruction);
    // LDRSW sign-extends the loaded 32-bit word to the VR4300 64-bit GPR.
    emit(code, 0xB9800000u | (kAddress << 5) | kValue);
    emit_store_mips_gpr(code, kValue, instruction.rt);
}

void emit_store_word(std::vector<std::uint32_t>& code,
                     const DecodedInstruction& instruction) {
    emit_effective_address(code, instruction);
    emit_load_mips_gpr(code, kValue, instruction.rt);
    // STR W13,[X11] stores only the low 32 bits as MIPS SW requires.
    emit(code, 0xB9000000u | (kAddress << 5) | kValue);
}

void emit_return(std::vector<std::uint32_t>& code,
                 const DecodedInstruction& instruction) {
    if (instruction.rt != 0 || instruction.rd != 0 || instruction.shamt != 0) {
        throw std::invalid_argument("malformed MIPS JR encoding");
    }
    emit_load_mips_gpr(code, kValue, instruction.rs);
    emit_store_x(code, kValue, kContext, MipsCpuContext::pc_offset());
    emit(code, 0xD65F03C0u); // RET; the MIPS delay slot is intentionally unsupported.
}

void emit_instruction(std::vector<std::uint32_t>& code,
                      const DecodedInstruction& instruction, bool& terminal) {
    switch (instruction.opcode) {
    case kAddi: {
        emit_load_mips_gpr(code, kBase, instruction.rs);
        emit_mov_imm_x(code, kImmediate,
                       static_cast<std::uint64_t>(static_cast<std::int64_t>(instruction.signed_immediate())));
        emit(code, 0x0B000000u | (kImmediate << 16) | (kBase << 5) | kValue);
        emit(code, 0x93407C00u | (kValue << 5) | kValue); // SXTW X13, W13
        emit_store_mips_gpr(code, kValue, instruction.rt);
        break;
    }
    case kLw:
        emit_load_word(code, instruction);
        break;
    case kSw:
        emit_store_word(code, instruction);
        break;
    case kSpecial:
        if (instruction.funct == kAdd || instruction.funct == kSub) {
            if (instruction.shamt != 0) {
                throw std::invalid_argument("malformed MIPS ADD/SUB encoding");
            }
            emit_word_alu(code, instruction.funct, instruction.rs,
                          instruction.rt, instruction.rd);
        } else if (instruction.funct == kJr) {
            emit_return(code, instruction);
            terminal = true;
        } else {
            throw std::invalid_argument("unsupported MIPS SPECIAL function");
        }
        break;
    default:
        throw std::invalid_argument("unsupported MIPS opcode");
    }
}

} // namespace

void JITCompiler::compile(std::span<const std::uint32_t> mips_words,
                          ExecutableMemory& destination) const {
    if (mips_words.empty()) {
        throw std::invalid_argument("cannot compile an empty MIPS block");
    }
    if (mips_words.size() > (std::numeric_limits<std::size_t>::max() - 1) / 10) {
        throw std::length_error("MIPS block is too large to compile");
    }

    std::vector<std::uint32_t> arm64;
    arm64.reserve(mips_words.size() * 10 + 1);
    bool terminal = false;
    for (std::size_t index = 0; index < mips_words.size(); ++index) {
        if (terminal) {
            throw std::invalid_argument("MIPS instructions after JR are unsupported");
        }
        emit_instruction(arm64, DecodedInstruction::decode(mips_words[index]), terminal);
    }
    if (!terminal) {
        emit(arm64, 0xD65F03C0u); // A block without JR still returns to its caller.
    }

    destination.write(std::span<const std::uint32_t>(arm64.data(), arm64.size()));
}
