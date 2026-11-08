#include "test_support.hpp"

#include "../cpu/cpu_context.hpp"
#include "../cpu/interpreter.hpp"
#include "../jit/code_cache.hpp"
#include "../jit/jit_compiler.hpp"

#include <array>

void test_jit() {
    const std::array<std::uint32_t, 3> words{
        encode_i(0x09, 0, 1, 20),
        encode_i(0x09, 0, 2, 22),
        encode_r(1, 2, 3, 0, 0x21),
    };
    CompiledMipsBlock block(words);
    CHECK(block.native_size() > 0);
    MipsCpuContext cpu;
    block.execute(cpu);
    CHECK(cpu.read_gpr(1) == 20);
    CHECK(cpu.read_gpr(2) == 22);
    CHECK(cpu.read_gpr(3) == 42);
    CHECK(cpu.pc() == 12);

    JitCodeCache cache;
    std::array<std::uint8_t, 32> dram{};
    MipsCpuContext memory_cpu;
    memory_cpu.set_dram_pointer(dram.data());
    memory_cpu.set_dram_size(dram.size());
    cache.attach(memory_cpu);
    auto cached = cache.get_or_compile(0x80000000ull, 8, words);
    CHECK(cache.size() == 1);
    auto same = cache.get_or_compile(0x80000000ull, 8, words);
    CHECK(cached == same);

    memory_cpu.write_gpr(1, 0);
    memory_cpu.write_gpr(2, 0xAA);
    MipsInterpreter interpreter;
    CHECK(interpreter.step(memory_cpu, encode_i(0x28, 1, 2, 0)).executed); // SB DRAM[0]
    CHECK(cache.size() == 1); // unrelated data write leaves the block cached
    memory_cpu.set_pc(4);
    memory_cpu.write_gpr(1, 9);
    CHECK(interpreter.step(memory_cpu, encode_i(0x28, 1, 2, 0)).executed); // code byte
    CHECK(cache.size() == 0);
    auto recompiled = cache.get_or_compile(0x80000000ull, 8, words);
    CHECK(recompiled != cached);
}

