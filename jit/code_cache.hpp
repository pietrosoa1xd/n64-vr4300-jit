#pragma once

#include "jit_compiler.hpp"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <span>
#include <unordered_map>
#include <vector>

// The caller supplies both the guest PC and the DRAM-relative byte address
// from which the block's instruction words were fetched. Stores notify this
// cache through the CPU context and invalidate overlapping code ranges.
class JitCodeCache final {
public:
    JitCodeCache();
    void attach(MipsCpuContext& cpu) const;
    [[nodiscard]] std::shared_ptr<const CompiledMipsBlock> get_or_compile(
        std::uint64_t guest_pc, std::uint64_t dram_code_address,
        std::span<const std::uint32_t> words) const;
    void invalidate(std::uint64_t dram_address, std::size_t size) const;
    [[nodiscard]] std::size_t size() const;

private:
    struct Entry final {
        std::uint64_t dram_start{};
        std::size_t dram_size{};
        std::vector<std::uint32_t> words;
        std::shared_ptr<CompiledMipsBlock> block;
    };

    struct State final {
        mutable std::mutex mutex;
        std::unordered_map<std::uint64_t, Entry> entries;
    };

    static void on_memory_write(const std::shared_ptr<void>& state,
                                std::uint64_t address, std::size_t size);

    std::shared_ptr<State> state_;
};

