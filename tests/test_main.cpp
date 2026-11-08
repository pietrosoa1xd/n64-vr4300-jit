#include "test_support.hpp"

#include <exception>
#include <iostream>

int main() {
    try {
        test_interpreter();
#if defined(N64_WITH_JIT_TESTS)
        test_jit();
        test_differential();
#endif
        std::cout << "Phase 2 tests passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Phase 2 test failure: " << error.what() << '\n';
        return 1;
    }
}

