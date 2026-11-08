#include "arm64_emitter.hpp"

#include "../cpu/cpu_context.hpp"

#include <stdexcept>

namespace {
constexpr unsigned kContext = 0;
constexpr unsigned kLeft = 9;
constexpr unsigned kShift = 12;

void check_register(unsigned reg) {
    if (reg > 31) throw std::invalid_argument("invalid AArch64 register index");
}
}

void Arm64Emitter::emit(std::uint32_t word) { code_.push_back(word); }

void Arm64Emitter::mov_imm_x(unsigned rd, std::uint64_t value) {
    check_register(rd);
    for (unsigned halfword = 0; halfword < 4; ++halfword) {
        const auto imm = static_cast<std::uint32_t>((value >> (halfword * 16)) & 0xFFFFu);
        const auto base = halfword == 0 ? 0xD2800000u : 0xF2800000u;
        emit(base | (halfword << 21) | (imm << 5) | rd);
    }
}

void Arm64Emitter::load_x(unsigned rt, unsigned rn, unsigned byte_offset) {
    check_register(rt); check_register(rn);
    if ((byte_offset & 7u) != 0 || byte_offset / 8 > 0xFFF) {
        throw std::logic_error("AArch64 context load offset is not encodable");
    }
    emit(0xF9400000u | ((byte_offset / 8) << 10) | (rn << 5) | rt);
}

void Arm64Emitter::store_x(unsigned rt, unsigned rn, unsigned byte_offset) {
    check_register(rt); check_register(rn);
    if ((byte_offset & 7u) != 0 || byte_offset / 8 > 0xFFF) {
        throw std::logic_error("AArch64 context store offset is not encodable");
    }
    emit(0xF9000000u | ((byte_offset / 8) << 10) | (rn << 5) | rt);
}

void Arm64Emitter::add_w(unsigned rd, unsigned rn, unsigned rm) {
    check_register(rd); check_register(rn); check_register(rm);
    emit(0x0B000000u | (rm << 16) | (rn << 5) | rd);
}

void Arm64Emitter::sub_w(unsigned rd, unsigned rn, unsigned rm) {
    check_register(rd); check_register(rn); check_register(rm);
    emit(0x4B000000u | (rm << 16) | (rn << 5) | rd);
}

void Arm64Emitter::and_x(unsigned rd, unsigned rn, unsigned rm) {
    emit(0x8A000000u | (rm << 16) | (rn << 5) | rd);
}

void Arm64Emitter::orr_x(unsigned rd, unsigned rn, unsigned rm) {
    emit(0xAA000000u | (rm << 16) | (rn << 5) | rd);
}

void Arm64Emitter::eor_x(unsigned rd, unsigned rn, unsigned rm) {
    emit(0xCA000000u | (rm << 16) | (rn << 5) | rd);
}

void Arm64Emitter::nor_x(unsigned rd, unsigned rn, unsigned rm) {
    orr_x(rd, rn, rm);
    // MVN Xd,Xd is ORN Xd,XZR,Xd.
    emit(0xAA2003E0u | (rd << 16) | rd);
}

void Arm64Emitter::compare_set(unsigned rd, unsigned rn, unsigned rm, bool is_signed) {
    // CMP Xn,Xm is SUBS XZR,Xn,Xm. CSET uses the inverse condition in CSINC.
    emit(0xEB00001Fu | (rm << 16) | (rn << 5));
    const unsigned condition = is_signed ? 0xB : 0x3; // LT / LO
    emit(0x1A9F07E0u | ((condition ^ 1u) << 12) | rd);
}

void Arm64Emitter::shift_w(unsigned rd, unsigned rn, unsigned amount, unsigned operation) {
    if (operation > 2 || amount > 31) throw std::invalid_argument("invalid word shift");
    const auto movz_w = 0x52800000u | (amount << 5) | kShift;
    emit(movz_w);
    const std::uint32_t base[] = {0x1AC02000u, 0x1AC02400u, 0x1AC02800u};
    emit(base[operation] | (kShift << 16) | (rn << 5) | rd);
}

void Arm64Emitter::sign_extend_w(unsigned rd, unsigned rn) {
    emit(0x93407C00u | (rn << 5) | rd); // SXTW Xd,Wn.
}

void Arm64Emitter::add_pc_four() {
    load_x(kLeft, kContext, static_cast<unsigned>(MipsCpuContext::pc_offset()));
    emit(0x91001000u | (kLeft << 5) | kLeft); // ADD X9,X9,#4.
    store_x(kLeft, kContext, static_cast<unsigned>(MipsCpuContext::pc_offset()));
}

