#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

// Owns one code mapping. Pages are writable while emitting and become
// read/execute only after seal(); they are never writable and executable at once.
class ExecutableMemory final {
public:
    explicit ExecutableMemory(std::size_t capacity_bytes);
    ~ExecutableMemory();

    ExecutableMemory(const ExecutableMemory&) = delete;
    ExecutableMemory& operator=(const ExecutableMemory&) = delete;
    ExecutableMemory(ExecutableMemory&&) = delete;
    ExecutableMemory& operator=(ExecutableMemory&&) = delete;

    void write(std::span<const std::uint32_t> instructions);
    void seal();

    [[nodiscard]] void* data() noexcept { return mapping_; }
    [[nodiscard]] const void* data() const noexcept { return mapping_; }
    [[nodiscard]] std::size_t size() const noexcept { return code_size_; }
    [[nodiscard]] std::size_t capacity() const noexcept { return capacity_; }
    [[nodiscard]] bool is_executable() const noexcept { return executable_; }

private:
    void* mapping_{};
    std::size_t mapped_size_{};
    std::size_t capacity_{};
    std::size_t code_size_{};
    bool executable_{};
};
