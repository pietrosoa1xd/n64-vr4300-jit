#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <type_traits>
#include <utility>

// Subset of the VR4300 exception codes used by the Phase 2 core.
enum class MipsExceptionCode : std::uint8_t {
    AddressErrorLoad = 4,
    AddressErrorStore = 5,
    BusDataError = 7,
    ReservedInstruction = 10,
    Overflow = 12,
};

enum class MipsExecutionState : std::uint8_t {
    Running,
    Exception,
};

using MipsMemoryWriteObserver = void (*)(const std::shared_ptr<void>& state,
                                         std::uint64_t address,
                                         std::size_t size);

// Architectural state used by generated blocks. Register storage is private
// so callers cannot accidentally make MIPS R0 nonzero.
class MipsCpuContext final {
public:
    MipsCpuContext() noexcept = default;

    [[nodiscard]] std::uint64_t read_gpr(std::size_t index) const {
        if (index >= gpr_.size()) {
            throw std::out_of_range("MIPS GPR index must be in [0, 31]");
        }
        return index == 0 ? 0 : gpr_[index];
    }

    void write_gpr(std::size_t index, std::uint64_t value) {
        if (index >= gpr_.size()) {
            throw std::out_of_range("MIPS GPR index must be in [0, 31]");
        }
        if (index != 0) {
            gpr_[index] = value;
        }
    }

    [[nodiscard]] std::uint64_t hi() const noexcept { return hi_; }
    void set_hi(std::uint64_t value) noexcept { hi_ = value; }
    [[nodiscard]] std::uint64_t lo() const noexcept { return lo_; }
    void set_lo(std::uint64_t value) noexcept { lo_ = value; }
    [[nodiscard]] std::uint64_t pc() const noexcept { return pc_; }
    void set_pc(std::uint64_t value) noexcept { pc_ = value; }
    [[nodiscard]] std::uint8_t* dram_pointer() const noexcept { return dram_pointer_; }
    void set_dram_pointer(std::uint8_t* pointer) noexcept { dram_pointer_ = pointer; }
    [[nodiscard]] std::size_t dram_size() const noexcept { return dram_size_; }
    void set_dram_size(std::size_t size) noexcept { dram_size_ = size; }

    [[nodiscard]] std::uint64_t cp0_status() const noexcept { return cp0_status_; }
    void set_cp0_status(std::uint64_t value) noexcept { cp0_status_ = value; }
    [[nodiscard]] std::uint64_t cp0_cause() const noexcept { return cp0_cause_; }
    [[nodiscard]] std::uint64_t cp0_epc() const noexcept { return cp0_epc_; }
    [[nodiscard]] std::uint64_t cp0_badvaddr() const noexcept { return cp0_badvaddr_; }
    [[nodiscard]] MipsExecutionState execution_state() const noexcept { return execution_state_; }
    [[nodiscard]] MipsExceptionCode exception_code() const noexcept { return exception_code_; }
    [[nodiscard]] bool in_delay_slot() const noexcept { return delay_slot_active_; }
    [[nodiscard]] std::uint64_t delay_target() const noexcept { return delay_target_; }
    [[nodiscard]] std::uint64_t delay_branch_pc() const noexcept { return delay_branch_pc_; }

    void clear_exception() noexcept {
        execution_state_ = MipsExecutionState::Running;
        delay_slot_active_ = false;
    }

    void set_delay_slot(std::uint64_t branch_pc, std::uint64_t target) noexcept {
        delay_branch_pc_ = branch_pc;
        delay_target_ = target;
        delay_slot_active_ = true;
    }

    void finish_delay_slot() noexcept { delay_slot_active_ = false; }

    void set_memory_write_observer(MipsMemoryWriteObserver observer,
                                   std::shared_ptr<void> state) noexcept {
        memory_write_observer_ = observer;
        memory_write_observer_state_ = std::move(state);
    }

    void notify_memory_write(std::uint64_t address, std::size_t size) const {
        if (memory_write_observer_ != nullptr) {
            memory_write_observer_(memory_write_observer_state_, address, size);
        }
    }

    // Enter the architectural general exception vector and populate the CP0
    // fields required to diagnose synchronous exceptions.
    void raise_exception(MipsExceptionCode code, std::uint64_t fault_pc,
                         bool was_delay_slot, std::uint64_t bad_address = 0) noexcept {
        constexpr std::uint64_t kStatusExl = 1u << 1;
        constexpr std::uint64_t kStatusBev = 1u << 22;
        constexpr std::uint64_t kCauseBd = 1ull << 31;
        constexpr std::uint64_t kCauseExceptionMask = 0x1Full << 2;
        const bool already_exl = (cp0_status_ & kStatusExl) != 0;
        if (!already_exl) {
            cp0_epc_ = was_delay_slot ? delay_branch_pc_ : fault_pc;
            cp0_cause_ = (cp0_cause_ & ~kCauseBd) | (was_delay_slot ? kCauseBd : 0);
        }
        cp0_cause_ = (cp0_cause_ & ~kCauseExceptionMask) |
                     (static_cast<std::uint64_t>(code) << 2);
        if (code == MipsExceptionCode::AddressErrorLoad ||
            code == MipsExceptionCode::AddressErrorStore) {
            cp0_badvaddr_ = bad_address;
        }
        cp0_status_ |= kStatusExl;
        exception_code_ = code;
        execution_state_ = MipsExecutionState::Exception;
        delay_slot_active_ = false;
        // VR4300 exception vectors are sign-extended canonical addresses in
        // 64-bit mode; zero-extending these values enters the wrong segment.
        pc_ = (cp0_status_ & kStatusBev) != 0
                  ? 0xFFFFFFFFBFC00380ull
                  : 0xFFFFFFFF80000180ull;
    }

    [[nodiscard]] static constexpr std::size_t gpr_offset(std::size_t index) noexcept;
    [[nodiscard]] static constexpr std::size_t pc_offset() noexcept;
    [[nodiscard]] static constexpr std::size_t dram_pointer_offset() noexcept;

private:
    // Standard-layout order is part of the JIT's generated-code ABI.
    std::array<std::uint64_t, 32> gpr_{};
    std::uint64_t hi_{};
    std::uint64_t lo_{};
    std::uint64_t pc_{};
    std::uint8_t* dram_pointer_{};
    std::size_t dram_size_{};
    std::uint64_t cp0_status_{};
    std::uint64_t cp0_cause_{};
    std::uint64_t cp0_epc_{};
    std::uint64_t cp0_badvaddr_{};
    std::uint64_t delay_target_{};
    std::uint64_t delay_branch_pc_{};
    MipsExecutionState execution_state_{MipsExecutionState::Running};
    MipsExceptionCode exception_code_{MipsExceptionCode::ReservedInstruction};
    bool delay_slot_active_{};
    MipsMemoryWriteObserver memory_write_observer_{};
    std::shared_ptr<void> memory_write_observer_state_{};
};

static_assert(std::is_standard_layout_v<MipsCpuContext>);

inline constexpr std::size_t MipsCpuContext::gpr_offset(std::size_t index) noexcept {
    return offsetof(MipsCpuContext, gpr_) + index * sizeof(std::uint64_t);
}

inline constexpr std::size_t MipsCpuContext::pc_offset() noexcept {
    return offsetof(MipsCpuContext, pc_);
}

inline constexpr std::size_t MipsCpuContext::dram_pointer_offset() noexcept {
    return offsetof(MipsCpuContext, dram_pointer_);
}
