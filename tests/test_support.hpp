#pragma once

#include <stdexcept>
#include <string>
#include <cstdint>

#define CHECK(condition) do { \
    if (!(condition)) throw std::runtime_error(std::string("CHECK failed: ") + #condition + \
                                               " at " + __FILE__ + ":" + std::to_string(__LINE__)); \
} while (false)

constexpr std::uint32_t encode_i(std::uint8_t opcode, std::uint8_t rs,
                                std::uint8_t rt, std::int16_t immediate) noexcept {
    return (static_cast<std::uint32_t>(opcode) << 26) |
           (static_cast<std::uint32_t>(rs) << 21) |
           (static_cast<std::uint32_t>(rt) << 16) |
           static_cast<std::uint16_t>(immediate);
}

constexpr std::uint32_t encode_r(std::uint8_t rs, std::uint8_t rt,
                                std::uint8_t rd, std::uint8_t shamt,
                                std::uint8_t function) noexcept {
    return (static_cast<std::uint32_t>(rs) << 21) |
           (static_cast<std::uint32_t>(rt) << 16) |
           (static_cast<std::uint32_t>(rd) << 11) |
           (static_cast<std::uint32_t>(shamt) << 6) | function;
}

void test_interpreter();
#if defined(N64_WITH_JIT_TESTS)
void test_jit();
void test_differential();
#endif

