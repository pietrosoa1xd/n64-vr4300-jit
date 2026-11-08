#pragma once

#include "../cpu/cpu_context.hpp"
#include "../memory_manager.hpp"

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

class CompiledMipsBlock final {
public:
    using NativeBlock = void (*)(MipsCpuContext*);

    explicit CompiledMipsBlock(std::span<const std::uint32_t> words,
                               std::size_t capacity_bytes = 4096);
    CompiledMipsBlock(const CompiledMipsBlock&) = delete;
    CompiledMipsBlock& operator=(const CompiledMipsBlock&) = delete;
    CompiledMipsBlock(CompiledMipsBlock&&) = delete;
    CompiledMipsBlock& operator=(CompiledMipsBlock&&) = delete;

    void execute(MipsCpuContext& cpu) const;
    [[nodiscard]] std::span<const std::uint32_t> guest_words() const noexcept { return words_; }
    [[nodiscard]] std::size_t native_size() const noexcept { return code_.size(); }

private:
    [[nodiscard]] std::vector<std::uint32_t> generate_code() const;

    std::vector<std::uint32_t> words_;
    ExecutableMemory code_;
};

