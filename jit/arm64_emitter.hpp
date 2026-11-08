#pragma once

#include <cstdint>
#include <vector>

// Small AArch64 encoder used by the Phase 2 block compiler. The emitted code
// uses memory-resident MIPS state and x9-x16 as temporary registers.
class Arm64Emitter final {
public:
    void emit(std::uint32_t word);
    void mov_imm_x(unsigned rd, std::uint64_t value);
    void load_x(unsigned rt, unsigned rn, unsigned byte_offset);
    void store_x(unsigned rt, unsigned rn, unsigned byte_offset);
    void add_w(unsigned rd, unsigned rn, unsigned rm);
    void sub_w(unsigned rd, unsigned rn, unsigned rm);
    void and_x(unsigned rd, unsigned rn, unsigned rm);
    void orr_x(unsigned rd, unsigned rn, unsigned rm);
    void eor_x(unsigned rd, unsigned rn, unsigned rm);
    void nor_x(unsigned rd, unsigned rn, unsigned rm);
    void compare_set(unsigned rd, unsigned rn, unsigned rm, bool is_signed);
    void shift_w(unsigned rd, unsigned rn, unsigned amount, unsigned operation);
    void sign_extend_w(unsigned rd, unsigned rn);
    void add_pc_four();
    [[nodiscard]] const std::vector<std::uint32_t>& code() const noexcept { return code_; }

private:
    std::vector<std::uint32_t> code_;
};

