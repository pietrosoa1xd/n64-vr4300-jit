#include "memory_manager.hpp"

#include <cerrno>
#include <cstring>
#include <limits>
#include <stdexcept>
#include <system_error>

#include <sys/mman.h>
#include <unistd.h>

ExecutableMemory::ExecutableMemory(std::size_t capacity_bytes) {
    if (capacity_bytes == 0) {
        throw std::invalid_argument("executable memory capacity must be nonzero");
    }

    const long page_size = ::sysconf(_SC_PAGESIZE);
    if (page_size <= 0) {
        throw std::system_error(errno, std::generic_category(), "sysconf(_SC_PAGESIZE)");
    }
    const auto page = static_cast<std::size_t>(page_size);
    if (capacity_bytes > std::numeric_limits<std::size_t>::max() - (page - 1)) {
        throw std::length_error("executable memory capacity is too large");
    }

    capacity_ = capacity_bytes;
    mapped_size_ = ((capacity_bytes + page - 1) / page) * page;
    mapping_ = ::mmap(nullptr, mapped_size_, PROT_READ | PROT_WRITE,
                      MAP_ANONYMOUS | MAP_PRIVATE, -1, 0);
    if (mapping_ == MAP_FAILED) {
        mapping_ = nullptr;
        throw std::system_error(errno, std::generic_category(), "mmap executable buffer");
    }
}

ExecutableMemory::~ExecutableMemory() {
    if (mapping_ != nullptr) {
        ::munmap(mapping_, mapped_size_);
    }
}

void ExecutableMemory::write(std::span<const std::uint32_t> instructions) {
    if (executable_) {
        throw std::logic_error("cannot write after executable memory is sealed");
    }
    if (instructions.empty()) {
        throw std::invalid_argument("JIT code must contain at least one instruction");
    }
    if (instructions.size() > capacity_ / sizeof(std::uint32_t)) {
        throw std::length_error("JIT code exceeds executable memory capacity");
    }

    code_size_ = instructions.size_bytes();
    std::memcpy(mapping_, instructions.data(), code_size_);
}

void ExecutableMemory::seal() {
    if (executable_) {
        return;
    }
    if (code_size_ == 0) {
        throw std::logic_error("write JIT code before sealing executable memory");
    }

    auto* begin = static_cast<char*>(mapping_);
    __builtin___clear_cache(begin, begin + code_size_);
    if (::mprotect(mapping_, mapped_size_, PROT_READ | PROT_EXEC) != 0) {
        throw std::system_error(errno, std::generic_category(), "mprotect executable buffer");
    }
    executable_ = true;
}
