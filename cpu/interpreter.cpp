#include "interpreter.hpp"

#include <bit>
#include <cstdint>
#include <limits>

namespace {

[[nodiscard]] constexpr std::uint64_t sign_extend_word(std::uint32_t value) noexcept {
    return static_cast<std::uint64_t>(static_cast<std::int64_t>(std::bit_cast<std::int32_t>(value)));
}

[[nodiscard]] constexpr std::int64_t signed_gpr(std::uint64_t value) noexcept {
    return std::bit_cast<std::int64_t>(value);
}

[[nodiscard]] std::uint64_t effective_address(const MipsCpuContext& cpu,
                                              const DecodedMipsInstruction& d) noexcept {
    return cpu.read_gpr(d.rs) + static_cast<std::uint64_t>(static_cast<std::int64_t>(d.signed_immediate()));
}

[[nodiscard]] bool load_be(MipsCpuContext& cpu, std::uint64_t address,
                           std::size_t width, std::uint64_t& value,
                           bool in_delay_slot, std::uint64_t fault_pc) noexcept {
    if ((address & (width - 1)) != 0) {
        cpu.raise_exception(MipsExceptionCode::AddressErrorLoad, fault_pc,
                            in_delay_slot, address);
        return false;
    }
    if (cpu.dram_pointer() == nullptr || address > cpu.dram_size() ||
        width > cpu.dram_size() - static_cast<std::size_t>(address)) {
        cpu.raise_exception(MipsExceptionCode::BusDataError, fault_pc,
                            in_delay_slot, address);
        return false;
    }

    value = 0;
    for (std::size_t i = 0; i < width; ++i) {
        value = (value << 8) | cpu.dram_pointer()[static_cast<std::size_t>(address) + i];
    }
    return true;
}

[[nodiscard]] bool store_be(MipsCpuContext& cpu, std::uint64_t address,
                            std::size_t width, std::uint64_t value,
                            bool in_delay_slot, std::uint64_t fault_pc) {
    if ((address & (width - 1)) != 0) {
        cpu.raise_exception(MipsExceptionCode::AddressErrorStore, fault_pc,
                            in_delay_slot, address);
        return false;
    }
    if (cpu.dram_pointer() == nullptr || address > cpu.dram_size() ||
        width > cpu.dram_size() - static_cast<std::size_t>(address)) {
        cpu.raise_exception(MipsExceptionCode::BusDataError, fault_pc,
                            in_delay_slot, address);
        return false;
    }

    for (std::size_t i = 0; i < width; ++i) {
        const auto shift = static_cast<unsigned>((width - i - 1) * 8);
        cpu.dram_pointer()[static_cast<std::size_t>(address) + i] =
            static_cast<std::uint8_t>(value >> shift);
    }
    cpu.notify_memory_write(address, width);
    return true;
}

[[nodiscard]] bool is_control_transfer(MipsOp op) noexcept {
    switch (op) {
    case MipsOp::Beq: case MipsOp::Bne: case MipsOp::Blez: case MipsOp::Bgtz:
    case MipsOp::J: case MipsOp::Jal: case MipsOp::Jr: case MipsOp::Jalr:
        return true;
    default:
        return false;
    }
}

[[nodiscard]] bool is_valid_encoding(const DecodedMipsInstruction& d) noexcept {
    switch (d.op) {
    case MipsOp::Sll: case MipsOp::Srl: case MipsOp::Sra:
        return d.rs == 0;
    case MipsOp::Jr:
        return d.rt == 0 && d.rd == 0 && d.shamt == 0;
    case MipsOp::Jalr:
        return d.rt == 0 && d.shamt == 0;
    case MipsOp::Add: case MipsOp::Addu: case MipsOp::Sub: case MipsOp::Subu:
    case MipsOp::And: case MipsOp::Or: case MipsOp::Xor: case MipsOp::Nor:
    case MipsOp::Slt: case MipsOp::Sltu:
        return d.shamt == 0;
    case MipsOp::Blez: case MipsOp::Bgtz:
        return d.rt == 0;
    case MipsOp::Reserved:
        return false;
    default:
        return true;
    }
}

} // namespace

MipsStepResult MipsInterpreter::step(MipsCpuContext& cpu, std::uint32_t word) const {
    if (cpu.execution_state() != MipsExecutionState::Running) {
        return {};
    }

    const auto pc = cpu.pc();
    const bool was_delay_slot = cpu.in_delay_slot();
    const auto delayed_target = cpu.delay_target();

    if ((pc & 3u) != 0) {
        cpu.raise_exception(MipsExceptionCode::AddressErrorLoad, pc, was_delay_slot, pc);
        return {false, true, false};
    }

    const auto d = decode_mips(word);
    if (!is_valid_encoding(d) || (was_delay_slot && is_control_transfer(d.op))) {
        cpu.raise_exception(MipsExceptionCode::ReservedInstruction, pc, was_delay_slot);
        return {false, true, false};
    }

    bool transfers_control = is_control_transfer(d.op);
    std::uint64_t target = pc + 8;
    const auto a = cpu.read_gpr(d.rs);
    const auto b = cpu.read_gpr(d.rt);

    switch (d.op) {
    case MipsOp::Add: case MipsOp::Addi: case MipsOp::Sub: {
        const std::int64_t lhs = std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(a));
        const std::int64_t rhs = d.op == MipsOp::Addi
            ? static_cast<std::int64_t>(d.signed_immediate())
            : std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(b));
        const std::int64_t result = d.op == MipsOp::Sub ? lhs - rhs : lhs + rhs;
        if (result < std::numeric_limits<std::int32_t>::min() ||
            result > std::numeric_limits<std::int32_t>::max()) {
            cpu.raise_exception(MipsExceptionCode::Overflow, pc, was_delay_slot);
            return {false, true, false};
        }
        const auto destination = d.op == MipsOp::Add || d.op == MipsOp::Sub ? d.rd : d.rt;
        cpu.write_gpr(destination, sign_extend_word(static_cast<std::uint32_t>(result)));
        break;
    }
    case MipsOp::Addu: case MipsOp::Addiu: case MipsOp::Subu: {
        const std::uint32_t lhs = static_cast<std::uint32_t>(a);
        const std::uint32_t rhs = d.op == MipsOp::Addiu
            ? static_cast<std::uint32_t>(d.signed_immediate())
            : static_cast<std::uint32_t>(b);
        const std::uint32_t result = d.op == MipsOp::Subu ? lhs - rhs : lhs + rhs;
        const auto destination = d.op == MipsOp::Addu || d.op == MipsOp::Subu ? d.rd : d.rt;
        cpu.write_gpr(destination, sign_extend_word(result));
        break;
    }
    case MipsOp::And: cpu.write_gpr(d.rd, a & b); break;
    case MipsOp::Or:  cpu.write_gpr(d.rd, a | b); break;
    case MipsOp::Xor: cpu.write_gpr(d.rd, a ^ b); break;
    case MipsOp::Nor: cpu.write_gpr(d.rd, ~(a | b)); break;
    case MipsOp::Slt:
        cpu.write_gpr(d.rd, signed_gpr(a) < signed_gpr(b) ? 1 : 0);
        break;
    case MipsOp::Sltu: cpu.write_gpr(d.rd, a < b ? 1 : 0); break;
    case MipsOp::Sll:
        cpu.write_gpr(d.rd, sign_extend_word(static_cast<std::uint32_t>(b) << d.shamt));
        break;
    case MipsOp::Srl:
        cpu.write_gpr(d.rd, sign_extend_word(static_cast<std::uint32_t>(b) >> d.shamt));
        break;
    case MipsOp::Sra: {
        const auto shifted = std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(b)) >> d.shamt;
        cpu.write_gpr(d.rd, sign_extend_word(static_cast<std::uint32_t>(shifted)));
        break;
    }
    case MipsOp::Lw: case MipsOp::Lb: case MipsOp::Lbu:
    case MipsOp::Lh: case MipsOp::Lhu: {
        const std::size_t width = d.op == MipsOp::Lw ? 4 :
                                  (d.op == MipsOp::Lh || d.op == MipsOp::Lhu) ? 2 : 1;
        std::uint64_t value{};
        const auto address = effective_address(cpu, d);
        if (!load_be(cpu, address, width, value, was_delay_slot, pc)) {
            return {false, true, false};
        }
        if (d.op == MipsOp::Lw) value = sign_extend_word(static_cast<std::uint32_t>(value));
        if (d.op == MipsOp::Lb) value = static_cast<std::uint64_t>(static_cast<std::int64_t>(std::bit_cast<std::int8_t>(static_cast<std::uint8_t>(value))));
        if (d.op == MipsOp::Lh) value = static_cast<std::uint64_t>(static_cast<std::int64_t>(std::bit_cast<std::int16_t>(static_cast<std::uint16_t>(value))));
        cpu.write_gpr(d.rt, value);
        break;
    }
    case MipsOp::Sw: case MipsOp::Sb: case MipsOp::Sh: {
        const std::size_t width = d.op == MipsOp::Sw ? 4 : d.op == MipsOp::Sh ? 2 : 1;
        const auto address = effective_address(cpu, d);
        if (!store_be(cpu, address, width, b, was_delay_slot, pc)) {
            return {false, true, false};
        }
        break;
    }
    case MipsOp::Beq: if (a == b) target = pc + 4 + static_cast<std::uint64_t>(static_cast<std::int64_t>(d.signed_immediate()) * 4); break;
    case MipsOp::Bne: if (a != b) target = pc + 4 + static_cast<std::uint64_t>(static_cast<std::int64_t>(d.signed_immediate()) * 4); break;
    case MipsOp::Blez: if (signed_gpr(a) <= 0) target = pc + 4 + static_cast<std::uint64_t>(static_cast<std::int64_t>(d.signed_immediate()) * 4); break;
    case MipsOp::Bgtz: if (signed_gpr(a) > 0) target = pc + 4 + static_cast<std::uint64_t>(static_cast<std::int64_t>(d.signed_immediate()) * 4); break;
    case MipsOp::J: case MipsOp::Jal:
        target = ((pc + 4) & ~0x0FFFFFFFull) | (static_cast<std::uint64_t>(d.index) << 2);
        if (d.op == MipsOp::Jal) cpu.write_gpr(31, pc + 8);
        break;
    case MipsOp::Jr: case MipsOp::Jalr:
        target = a;
        if (d.op == MipsOp::Jalr) cpu.write_gpr(d.rd, pc + 8);
        break;
    case MipsOp::Reserved:
        // Reached only for completeness; reserved encodings were rejected above.
        cpu.raise_exception(MipsExceptionCode::ReservedInstruction, pc, was_delay_slot);
        return {false, true, false};
    }

    if (was_delay_slot) {
        cpu.finish_delay_slot();
        cpu.set_pc(delayed_target);
    } else if (transfers_control) {
        cpu.set_delay_slot(pc, target);
        cpu.set_pc(pc + 4);
    } else {
        cpu.set_pc(pc + 4);
    }
    return {true, false, transfers_control};
}

std::size_t MipsInterpreter::run_block(MipsCpuContext& cpu,
                                       std::span<const std::uint32_t> words,
                                       std::size_t step_limit) const {
    std::size_t executed = 0;
    for (std::size_t i = 0; i < words.size() && executed < step_limit; ++i) {
        const bool was_delay_slot = cpu.in_delay_slot();
        const auto result = step(cpu, words[i]);
        if (!result.executed) break;
        ++executed;
        if (was_delay_slot) break;
        if (result.control_transfer && i + 1 == words.size()) break;
    }
    return executed;
}

