#pragma once

#include "memory_manager.hpp"
#include "n64_cpu_context.hpp"

#include <cstddef>
#include <cstdint>
#include <span>

// Fields decoded from one 32-bit MIPS instruction. `immediate` preserves the
// raw 16-bit encoding; `signed_immediate()` supplies its signed interpretation.
struct DecodedInstruction final {
    std::uint32_t raw{};
    std::uint8_t opcode{};
    std::uint8_t rs{};
    std::uint8_t rt{};
    std::uint8_t rd{};
    std::uint8_t shamt{};
    std::uint8_t funct{};
    std::uint16_t immediate{};

    [[nodiscard]] static constexpr DecodedInstruction decode(std::uint32_t word) noexcept {
        return {
            word,
            static_cast<std::uint8_t>((word >> 26) & 0x3F),
            static_cast<std::uint8_t>((word >> 21) & 0x1F),
            static_cast<std::uint8_t>((word >> 16) & 0x1F),
            static_cast<std::uint8_t>((word >> 11) & 0x1F),
            static_cast<std::uint8_t>((word >> 6) & 0x1F),
            static_cast<std::uint8_t>(word & 0x3F),
            static_cast<std::uint16_t>(word & 0xFFFF),
        };
    }

    [[nodiscard]] constexpr std::int32_t signed_immediate() const noexcept {
        return static_cast<std::int16_t>(immediate);
    }
};

// Emits a leaf function with the AArch64 ABI: x0 is MipsCpuContext*, x9-x15
// are caller-saved scratch registers. MIPS state lives in memory between ops.
class JITCompiler final {
public:
    using NativeBlock = void (*)(MipsCpuContext*);

    void compile(std::span<const std::uint32_t> mips_words,
                 ExecutableMemory& destination) const;
};
