#include <takatori/util/stack_guard.h>

#include <cstddef>
#include <memory>
#include <stdexcept>
#include <string>
#include <thread>
#include <type_traits>
#include <utility>

#include <gtest/gtest.h>

#if defined(__SANITIZE_ADDRESS__)
#define TAKATORI_TESTING_ASAN
#elif defined(__has_feature)
#if __has_feature(address_sanitizer)
#define TAKATORI_TESTING_ASAN
#endif
#endif

#if defined(TAKATORI_TESTING_ASAN)
#include <cerrno>
#include <cstdint>

#include <sanitizer/asan_interface.h>
#include <sys/mman.h>
#include <unistd.h>
#endif

namespace takatori::util {

class stack_guard_test : public ::testing::Test {
protected:
    void SetUp() override {
        if (!run_with_stack_guard([] { return is_stack_guard_active(); })) {
            GTEST_SKIP() << "the stack guard is disabled (ENABLE_STACK_GUARD=OFF)";
        }
    }
};

namespace {

class custom_error : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

/**
 * @brief recurses with check_stack_guard() until max_depth, and records the deepest depth.
 */
[[gnu::noinline]] std::size_t recurse(std::size_t depth, std::size_t max_depth, std::size_t& reached) { // NOLINT(misc-no-recursion)
    check_stack_guard();
    reached = depth;
    if (depth >= max_depth) {
        return depth;
    }
    volatile char buffer[1024] {}; // NOLINT
    buffer[0] = static_cast<char>(depth);
    return recurse(depth + 1, max_depth, reached) + static_cast<std::size_t>(buffer[0]); // NOLINT
}

constexpr std::size_t unbounded = static_cast<std::size_t>(-1);

/**
 * @brief recurses with check_stack_guard() until the guard is raised, and records the lowest frame address.
 */
[[gnu::noinline]] std::size_t recurse_frame(std::size_t depth, char const*& lowest) { // NOLINT(misc-no-recursion)
    check_stack_guard();
    lowest = static_cast<char const*>(__builtin_frame_address(0));
    if (depth >= unbounded) {
        return depth;
    }
    volatile char buffer[1024] {}; // NOLINT
    buffer[0] = 1;
    return recurse_frame(depth + 1, lowest) + static_cast<std::size_t>(buffer[0]); // NOLINT
}

constexpr std::size_t kib = 1024UL;
constexpr std::size_t mib = 1024UL * kib;

/**
 * @brief returns the depth where the guard was raised in a fresh isolated stack.
 */
std::size_t guarded_depth(std::size_t stack_size, std::size_t margin) {
    std::size_t reached = 0;
    EXPECT_THROW(
            run_with_stack_guard([&] { recurse(0, unbounded, reached); }, stack_size, margin),
            stack_guard_error);
    return reached;
}

} // namespace

TEST_F(stack_guard_test, outside) {
    EXPECT_FALSE(is_stack_guard_active());
    EXPECT_NO_THROW(check_stack_guard());
    std::size_t reached = 0;
    EXPECT_GE(recurse(0, 100, reached), 100);
    EXPECT_EQ(reached, 100);
}

TEST_F(stack_guard_test, run_void) {
    bool active = false;
    run_with_stack_guard([&] {
        active = is_stack_guard_active();
        check_stack_guard();
    });
    EXPECT_TRUE(active);
    EXPECT_FALSE(is_stack_guard_active());
}

TEST_F(stack_guard_test, run_value) {
    auto result = run_with_stack_guard([] { return 100; });
    EXPECT_EQ(result, 100);
    EXPECT_FALSE(is_stack_guard_active());
}

TEST_F(stack_guard_test, run_value_class) {
    auto result = run_with_stack_guard([] { return std::string(1000, 'a'); });
    EXPECT_EQ(result, std::string(1000, 'a'));
}

TEST_F(stack_guard_test, run_value_move_only) {
    auto result = run_with_stack_guard([] { return std::make_unique<int>(100); });
    ASSERT_TRUE(result);
    EXPECT_EQ(*result, 100);
}

namespace {

int plain_function() {
    return 100;
}

} // namespace

TEST_F(stack_guard_test, run_function_reference) {
    EXPECT_EQ(run_with_stack_guard(plain_function), 100);
    EXPECT_EQ(run_with_stack_guard(&plain_function), 100);
}

TEST_F(stack_guard_test, run_function_object) {
    struct function_object {
        int value;
        int operator()() const {
            return value + 1;
        }
    };
    function_object const f { 10 };
    EXPECT_EQ(run_with_stack_guard(f), 11);
    EXPECT_EQ(run_with_stack_guard(function_object { 20 }), 21);
}

TEST_F(stack_guard_test, rethrow) {
    try {
        run_with_stack_guard([]() -> int { throw custom_error { "testing" }; });
        FAIL();
    } catch (custom_error const& e) {
        EXPECT_EQ(std::string { e.what() }, "testing");
    }
    EXPECT_FALSE(is_stack_guard_active());
}

TEST_F(stack_guard_test, guard) {
    std::size_t reached = 0;
    EXPECT_THROW(
            run_with_stack_guard([&] { recurse(0, unbounded, reached); }, 1 * mib),
            stack_guard_error);
    EXPECT_GT(reached, 0);
    EXPECT_FALSE(is_stack_guard_active());
}

TEST_F(stack_guard_test, guard_repeat) {
    for (std::size_t i = 0; i < 100; ++i) {
        auto depth = guarded_depth(1 * mib, stack_guard_default_margin);
        EXPECT_GT(depth, 0);
    }
    EXPECT_EQ(run_with_stack_guard([] { return 1; }), 1);
}

TEST_F(stack_guard_test, guard_fits) {
    std::size_t reached = 0;
    auto result = run_with_stack_guard([&] { return recurse(0, 100, reached); }, 1 * mib);
    EXPECT_EQ(reached, 100);
    EXPECT_GE(result, 100);
}

TEST_F(stack_guard_test, guard_handled_inside) {
    auto result = run_with_stack_guard([] {
        std::size_t reached = 0;
        try {
            recurse(0, unbounded, reached);
        } catch (stack_guard_error const&) {
            return reached;
        }
        return std::size_t { 0 };
    }, 1 * mib);
    EXPECT_GT(result, 0);
}

TEST_F(stack_guard_test, stack_size) {
    auto small = guarded_depth(1 * mib, stack_guard_default_margin);
    auto large = guarded_depth(4 * mib, stack_guard_default_margin);
    EXPECT_GT(large, small);
}

TEST_F(stack_guard_test, margin) {
    auto small = guarded_depth(1 * mib, 64 * kib);
    auto large = guarded_depth(1 * mib, 512 * kib);
    EXPECT_GT(small, large);
}

TEST_F(stack_guard_test, invalid_size) {
    EXPECT_THROW(run_with_stack_guard([] {}, 256 * kib, 256 * kib), std::invalid_argument);
    EXPECT_THROW(run_with_stack_guard([] {}, 64 * kib), std::invalid_argument);
    EXPECT_THROW(run_with_stack_guard([] {}, 0, 0), std::invalid_argument);
    EXPECT_THROW(run_with_stack_guard([] {}, 1 * mib, 64 * kib - 1), std::invalid_argument);
    EXPECT_FALSE(is_stack_guard_active());
    EXPECT_EQ(run_with_stack_guard([] { return 1; }, 128 * kib, 64 * kib), 1);
}

TEST_F(stack_guard_test, nested) {
    auto* outer_frame = static_cast<char const*>(nullptr);
    auto* inner_frame = static_cast<char const*>(nullptr);
    bool inner_active = false;
    run_with_stack_guard([&] {
        outer_frame = static_cast<char const*>(__builtin_frame_address(0));
        run_with_stack_guard([&] {
            inner_frame = static_cast<char const*>(__builtin_frame_address(0));
            inner_active = is_stack_guard_active();
        });
        EXPECT_TRUE(is_stack_guard_active());
    });
    EXPECT_TRUE(inner_active);
    EXPECT_FALSE(is_stack_guard_active());
    // the inner function runs on the same stack, just below (or inlined into) the outer function
    ASSERT_LE(inner_frame, outer_frame);
    EXPECT_LT(static_cast<std::size_t>(outer_frame - inner_frame), 64 * kib);
}

TEST_F(stack_guard_test, nested_uses_outer_stack) {
    char const* outer_frame = nullptr;
    char const* lowest = nullptr;
    EXPECT_THROW(
            run_with_stack_guard([&] {
                outer_frame = static_cast<char const*>(__builtin_frame_address(0));
                // the inner stack size is not used: the guard is raised in the outer 1MB stack
                run_with_stack_guard([&] { recurse_frame(0, lowest); }, 64 * mib);
            }, 1 * mib),
            stack_guard_error);
    ASSERT_NE(outer_frame, nullptr);
    ASSERT_NE(lowest, nullptr);
    ASSERT_LE(lowest, outer_frame);
    EXPECT_LT(static_cast<std::size_t>(outer_frame - lowest), 1 * mib);
}

TEST_F(stack_guard_test, nested_rethrow) {
    int value = run_with_stack_guard([] {
        try {
            run_with_stack_guard([] { throw custom_error { "inner" }; });
        } catch (custom_error const&) {
            return 1;
        }
        return 0;
    });
    EXPECT_EQ(value, 1);
}

TEST_F(stack_guard_test, other_thread) {
    bool other_active = true;
    run_with_stack_guard([&] {
        std::thread t { [&] { other_active = is_stack_guard_active(); } };
        t.join();
    });
    EXPECT_FALSE(other_active);
}

TEST_F(stack_guard_test, same_thread) {
    thread_local int marker = 0;
    marker = 1;
    auto const outer_id = std::this_thread::get_id();
    int const* outer_address = &marker;
    std::thread::id inner_id {};
    int const* inner_address = nullptr;
    int inner_value = 0;
    run_with_stack_guard([&] {
        inner_id = std::this_thread::get_id();
        inner_address = &marker;
        inner_value = marker;
        marker = 2;
    });
    EXPECT_EQ(inner_id, outer_id);
    EXPECT_EQ(inner_address, outer_address);
    EXPECT_EQ(inner_value, 1);
    EXPECT_EQ(marker, 2);
}

TEST_F(stack_guard_test, nested_invalid_size) {
    bool active = false;
    run_with_stack_guard([&] {
        EXPECT_THROW(run_with_stack_guard([] {}, 256 * kib, 256 * kib), std::invalid_argument);
        EXPECT_THROW(run_with_stack_guard([] {}, 2 * 1024 * mib + 1), std::invalid_argument);
        active = is_stack_guard_active();
    });
    EXPECT_TRUE(active);
    EXPECT_FALSE(is_stack_guard_active());
}

TEST_F(stack_guard_test, invoked_as_lvalue) {
    // the two overloads return different types, so that invoking as an rvalue does not compile
    struct lvalue_result {
        int value;
    };
    struct rvalue_result {};
    struct function_object {
        lvalue_result operator()() & {
            return { 1 };
        }
        rvalue_result operator()() && {
            return {};
        }
    };
    function_object f {};
    auto r1 = run_with_stack_guard(f);
    auto r2 = run_with_stack_guard(function_object {});
    static_assert(std::is_same_v<decltype(r1), lvalue_result>);
    static_assert(std::is_same_v<decltype(r2), lvalue_result>);
    EXPECT_EQ(r1.value, 1);
    EXPECT_EQ(r2.value, 1);
}

TEST_F(stack_guard_test, run_value_not_default_constructible) {
    struct value {
        explicit value(int v) : v_ { v } {}
        int v_; // NOLINT
    };
    auto result = run_with_stack_guard([] { return value { 100 }; });
    EXPECT_EQ(result.v_, 100);
}

TEST_F(stack_guard_test, result_destroyed_outside) {
    class probe {
    public:
        explicit probe(bool* active_on_destroy) noexcept : active_on_destroy_ { active_on_destroy } {}
        probe(probe const&) = delete;
        probe(probe&& other) noexcept : active_on_destroy_ { std::exchange(other.active_on_destroy_, nullptr) } {}
        probe& operator=(probe const&) = delete;
        probe& operator=(probe&&) = delete;
        ~probe() {
            if (active_on_destroy_ != nullptr) {
                *active_on_destroy_ = is_stack_guard_active();
            }
        }
    private:
        bool* active_on_destroy_;
    };
    bool active = true;
    {
        auto result = run_with_stack_guard([&] { return probe { &active }; });
        (void) result;
    }
    EXPECT_FALSE(active);
}

TEST_F(stack_guard_test, rethrow_outside) {
    bool active = true;
    try {
        run_with_stack_guard([] { throw custom_error { "testing" }; });
        FAIL();
    } catch (custom_error const&) {
        active = is_stack_guard_active();
    }
    EXPECT_FALSE(active);
}

TEST_F(stack_guard_test, too_large) {
    EXPECT_THROW(run_with_stack_guard([] {}, 2 * 1024 * mib + 1), std::invalid_argument);
    EXPECT_FALSE(is_stack_guard_active());
}

#if defined(TAKATORI_TESTING_ASAN)
TEST_F(stack_guard_test, no_poison_after_release) {
    // ASan must not keep the poison on the released stack: otherwise, it reports the memory mapped later
    // at the same address (functions that switch away without returning leave their poison).
    // This poisons an unused part of the stack instead of relying on such functions,
    // and fails only if ASan keeps the poison after unmapping (e.g. GCC 11); other versions clear it by themselves.
    constexpr std::size_t poison_size = 64;
    char* poisoned = nullptr;
    run_with_stack_guard([&] {
        // below the current frame: not used by the functions which return normally
        poisoned = static_cast<char*>(__builtin_frame_address(0)) - 16 * kib; // NOLINT(cppcoreguidelines-pro-bounds-pointer-arithmetic)
        ::__asan_poison_memory_region(poisoned, poison_size);
    });
    auto page = static_cast<std::uintptr_t>(::sysconf(_SC_PAGESIZE));
    auto* page_begin = reinterpret_cast<void*>(reinterpret_cast<std::uintptr_t>(poisoned) & ~(page - 1)); // NOLINT
    // Linux: msync() fails with ENOMEM if the page is not mapped
    if (::msync(page_begin, page, MS_ASYNC) == 0 || errno != ENOMEM) {
        GTEST_SKIP() << "the address of the released stack is already mapped again";
    }
    EXPECT_EQ(::__asan_region_is_poisoned(poisoned, poison_size), nullptr);
}
#endif

} // namespace takatori::util
