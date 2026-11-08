#pragma once

#include "cpu_context.hpp"
#include "decoder.hpp"

#include <cstddef>
#include <cstdint>
#include <span>

struct MipsStepResult final {
    bool executed{};
    bool exception{};
    bool control_transfer{};
};

// Reference executor for the Phase 2 integer instruction subset. Memory is a
// bounded, byte-addressed DRAM window whose contents use N64 big-endian order.
class MipsInterpreter final {
public:
    [[nodiscard]] MipsStepResult step(MipsCpuContext& cpu, std::uint32_t word) const;

    // Executes a linear compiled block. A branch always consumes at most one
    // following word as its delay slot, then returns to the dispatcher.
    [[nodiscard]] std::size_t run_block(MipsCpuContext& cpu,
                                        std::span<const std::uint32_t> words,
                                        std::size_t step_limit = 1'000'000) const;
};

