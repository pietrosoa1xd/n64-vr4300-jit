#include "jit_compiler.hpp"

#include "../cpu/decoder.hpp"
#include "../cpu/interpreter.hpp"
#include "arm64_emitter.hpp"

#include <bit>
#include <stdexcept>

extern "C" void n64_phase2_interpret_block(MipsCpuContext* cpu,
                                            const std::uint32_t* words,
                                            std::size_t count) {
    MipsInterpreter interpreter;
    (void)interpreter.run_block(*cpu, std::span<const std::uint32_t>(words, count));
}

namespace {
constexpr unsigned kContext = 0;
constexpr unsigned kLeft = 9;
constexpr unsigned kRight = 10;
constexpr unsigned kResult = 11;
constexpr unsigned kImmediate = 13;

void load_gpr(Arm64Emitter& out, unsigned host, std::uint8_t guest) {
    if (guest == 0) {
        // MOV Xd,XZR.
        out.emit(0xAA1F03E0u | host);
    } else {
        out.load_x(host, kContext, static_cast<unsigned>(MipsCpuContext::gpr_offset(guest)));
    }
}

void store_gpr(Arm64Emitter& out, unsigned host, std::uint8_t guest) {
    if (guest != 0) out.store_x(host, kContext, static_cast<unsigned>(MipsCpuContext::gpr_offset(guest)));
}

bool native_supported(const DecodedMipsInstruction& d) {
    switch (d.op) {
    case MipsOp::Addu: case MipsOp::Addiu: case MipsOp::Subu:
    case MipsOp::And: case MipsOp::Or: case MipsOp::Xor: case MipsOp::Nor:
    case MipsOp::Slt: case MipsOp::Sltu:
        return d.opcode != 0 || d.shamt == 0;
    case MipsOp::Sll: case MipsOp::Srl: case MipsOp::Sra:
        return d.rs == 0;
    default:
        return false;
    }
}

void emit_native_instruction(Arm64Emitter& out, const DecodedMipsInstruction& d) {
    const bool immediate = d.op == MipsOp::Addiu;
    load_gpr(out, kLeft, d.rs);
    if (immediate) {
        const auto value = static_cast<std::uint64_t>(static_cast<std::int64_t>(d.signed_immediate()));
        out.mov_imm_x(kImmediate, value);
        out.add_w(kResult, kLeft, kImmediate);
    } else {
        load_gpr(out, kRight, d.rt);
        switch (d.op) {
        case MipsOp::Addu: out.add_w(kResult, kLeft, kRight); break;
        case MipsOp::Subu: out.sub_w(kResult, kLeft, kRight); break;
        case MipsOp::And: out.and_x(kResult, kLeft, kRight); break;
        case MipsOp::Or: out.orr_x(kResult, kLeft, kRight); break;
        case MipsOp::Xor: out.eor_x(kResult, kLeft, kRight); break;
        case MipsOp::Nor: out.nor_x(kResult, kLeft, kRight); break;
        case MipsOp::Slt: out.compare_set(kResult, kLeft, kRight, true); break;
        case MipsOp::Sltu: out.compare_set(kResult, kLeft, kRight, false); break;
        case MipsOp::Sll: out.shift_w(kResult, kRight, d.shamt, 0); break;
        case MipsOp::Srl: out.shift_w(kResult, kRight, d.shamt, 1); break;
        case MipsOp::Sra: out.shift_w(kResult, kRight, d.shamt, 2); break;
        default: throw std::logic_error("unsupported native instruction");
        }
    }

    const auto destination = immediate ? d.rt : d.rd;
    if (d.op == MipsOp::Addu || d.op == MipsOp::Addiu || d.op == MipsOp::Subu ||
        d.op == MipsOp::Sll || d.op == MipsOp::Srl || d.op == MipsOp::Sra) {
        out.sign_extend_w(kResult, kResult);
    }
    store_gpr(out, kResult, destination);
    out.add_pc_four();
}

void emit_interpreter_stub(Arm64Emitter& out, const std::vector<std::uint32_t>& words) {
    // Preserve the caller's LR around the generated call into the shared slow path.
    out.emit(0xA9BF7BFD); // STP X29,X30,[SP,#-16]!
    out.mov_imm_x(1, reinterpret_cast<std::uintptr_t>(words.data()));
    out.mov_imm_x(2, words.size());
    out.mov_imm_x(16, reinterpret_cast<std::uintptr_t>(&n64_phase2_interpret_block));
    out.emit(0xD63F0200); // BLR X16.
    out.emit(0xA8C17BFD); // LDP X29,X30,[SP],#16.
    out.emit(0xD65F03C0); // RET.
}
}

CompiledMipsBlock::CompiledMipsBlock(std::span<const std::uint32_t> words,
                                     std::size_t capacity_bytes)
    : words_(words.begin(), words.end()), code_(capacity_bytes) {
    if (words_.empty()) throw std::invalid_argument("cannot compile an empty MIPS block");
    const auto native = generate_code();
    code_.write(native);
    code_.seal();
}

std::vector<std::uint32_t> CompiledMipsBlock::generate_code() const {
    Arm64Emitter out;
    bool all_native = true;
    for (const auto word : words_) {
        if (!native_supported(decode_mips(word))) {
            all_native = false;
            break;
        }
    }

    if (all_native) {
        for (const auto word : words_) emit_native_instruction(out, decode_mips(word));
        out.emit(0xD65F03C0); // RET.
    } else {
        emit_interpreter_stub(out, words_);
    }
    return out.code();
}

void CompiledMipsBlock::execute(MipsCpuContext& cpu) const {
    if (cpu.execution_state() != MipsExecutionState::Running) return;
    // A basic block may be entered to execute a branch's delay slot. Keep that
    // architectural state in the reference path before taking the native fast path.
    if (cpu.in_delay_slot() || (cpu.pc() & 3u) != 0) {
        n64_phase2_interpret_block(&cpu, words_.data(), words_.size());
        return;
    }
    reinterpret_cast<NativeBlock>(const_cast<void*>(code_.data()))(&cpu);
}

