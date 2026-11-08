#include "code_cache.hpp"

#include <algorithm>
#include <limits>
#include <stdexcept>

JitCodeCache::JitCodeCache() : state_(std::make_shared<State>()) {}

void JitCodeCache::attach(MipsCpuContext& cpu) const {
    cpu.set_memory_write_observer(&JitCodeCache::on_memory_write, state_);
}

std::shared_ptr<const CompiledMipsBlock> JitCodeCache::get_or_compile(
    std::uint64_t guest_pc, std::uint64_t dram_code_address,
    std::span<const std::uint32_t> words) const {
    std::lock_guard lock(state_->mutex);
    auto existing = state_->entries.find(guest_pc);
    if (existing != state_->entries.end() && existing->second.dram_start == dram_code_address &&
        existing->second.words.size() == words.size() &&
        std::equal(existing->second.words.begin(), existing->second.words.end(), words.begin())) {
        return existing->second.block;
    }

    if (words.size() > std::numeric_limits<std::size_t>::max() / sizeof(std::uint32_t)) {
        throw std::length_error("guest code block is too large");
    }
    auto block = std::make_shared<CompiledMipsBlock>(words);
    Entry entry{
        dram_code_address,
        words.size() * sizeof(std::uint32_t),
        std::vector<std::uint32_t>(words.begin(), words.end()),
        block,
    };
    state_->entries.insert_or_assign(guest_pc, std::move(entry));
    return block;
}

void JitCodeCache::invalidate(std::uint64_t dram_address, std::size_t size) const {
    if (size == 0) return;
    const auto max = std::numeric_limits<std::uint64_t>::max();
    const std::uint64_t write_end = size > max - dram_address ? max : dram_address + size;
    std::lock_guard lock(state_->mutex);
    for (auto it = state_->entries.begin(); it != state_->entries.end();) {
        const auto start = it->second.dram_start;
        const auto block_size = it->second.dram_size;
        const std::uint64_t block_end = block_size > max - start ? max : start + block_size;
        if (dram_address < block_end && start < write_end) it = state_->entries.erase(it);
        else ++it;
    }
}

std::size_t JitCodeCache::size() const {
    std::lock_guard lock(state_->mutex);
    return state_->entries.size();
}

void JitCodeCache::on_memory_write(const std::shared_ptr<void>& opaque,
                                   std::uint64_t address, std::size_t size) {
    const auto state = std::static_pointer_cast<State>(opaque);
    const auto max = std::numeric_limits<std::uint64_t>::max();
    const std::uint64_t write_end = size > max - address ? max : address + size;
    if (size == 0) return;
    std::lock_guard lock(state->mutex);
    for (auto it = state->entries.begin(); it != state->entries.end();) {
        const auto start = it->second.dram_start;
        const auto block_size = it->second.dram_size;
        const std::uint64_t block_end = block_size > max - start ? max : start + block_size;
        if (address < block_end && start < write_end) it = state->entries.erase(it);
        else ++it;
    }
}

