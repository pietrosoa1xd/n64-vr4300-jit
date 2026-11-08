#include "jit_compiler.hpp"
#include "memory_manager.hpp"
#include "n64_cpu_context.hpp"

#include <array>
#include <cstdint>
#include <cstring>
#include <exception>
#include <iostream>

namespace {

constexpr std::uint32_t encode_i(std::uint8_t opcode, std::uint8_t rs,
                                 std::uint8_t rt, std::int16_t immediate) noexcept {
    return (static_cast<std::uint32_t>(opcode) << 26) |
           (static_cast<std::uint32_t>(rs) << 21) |
           (static_cast<std::uint32_t>(rt) << 16) |
           static_cast<std::uint16_t>(immediate);
}

constexpr std::uint32_t encode_r(std::uint8_t rs, std::uint8_t rt,
                                 std::uint8_t rd, std::uint8_t function) noexcept {
    return (static_cast<std::uint32_t>(rs) << 21) |
           (static_cast<std::uint32_t>(rt) << 16) |
           (static_cast<std::uint32_t>(rd) << 11) |
           function;
}

} // namespace

int main() {
    try {
        MipsCpuContext cpu;
        alignas(8) std::array<std::uint8_t, 64> dram{};
        cpu.set_dram_pointer(dram.data());

        // r1 = 20; r2 = 22; r3 = r1 + r2; RAM[0] = r3; r4 = RAM[0]; JR r0.
        constexpr std::array<std::uint32_t, 6> mips_block{
            encode_i(0x08, 0, 1, 20),       // ADDI r1, r0, 20
            encode_i(0x08, 0, 2, 22),       // ADDI r2, r0, 22
            encode_r(1, 2, 3, 0x20),        // ADD r3, r1, r2
            encode_i(0x2B, 0, 3, 0),        // SW r3, 0(r0)
            encode_i(0x23, 0, 4, 0),        // LW r4, 0(r0)
            encode_r(0, 0, 0, 0x08),        // JR r0 (no delay slot in this prototype)
        };

        ExecutableMemory code(4096);
        JITCompiler compiler;
        compiler.compile(mips_block, code);
        code.seal();

        // POSIX Android/ARM64 uses a callable address returned by mmap.
        const auto block = reinterpret_cast<JITCompiler::NativeBlock>(code.data());
        block(&cpu);

        std::uint32_t stored_value{};
        std::memcpy(&stored_value, dram.data(), sizeof(stored_value));
        const auto loaded_value = cpu.read_gpr(4);
        std::cout << "DRAM[0]=" << stored_value << ", r4=" << loaded_value << '\n';

        if (stored_value != 42 || loaded_value != 42) {
            std::cerr << "JIT example failed\n";
            return 1;
        }
        std::cout << "JIT example succeeded\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "JIT error: " << error.what() << '\n';
        return 1;
    }
}
