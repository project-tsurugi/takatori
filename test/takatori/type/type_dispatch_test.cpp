#include <takatori/type/dispatch.h>

#include <cstddef>

#include <gtest/gtest.h>

#include <takatori/util/stack_guard.h>

namespace takatori::type {

class type_dispatch_test : public ::testing::Test {};

TEST_F(type_dispatch_test, switch) {
    struct cb {
        int operator()(int1 const&) { return 1; }
        int operator()(int2 const&) { return 2; }
        int operator()(int4 const&) { return 4; }
        int operator()(int8 const&) { return 8; }
        int operator()(data const&) { throw std::domain_error("default"); }
    };
    EXPECT_EQ(dispatch(cb {}, int1()), 1);
    EXPECT_EQ(dispatch(cb {}, int2()), 2);
    EXPECT_EQ(dispatch(cb {}, int4()), 4);
    EXPECT_EQ(dispatch(cb {}, int8()), 8);
    EXPECT_THROW(dispatch(cb {}, unknown()), std::domain_error);
}

TEST_F(type_dispatch_test, stack_guard) {
    // dispatches the same object again, so that the recursion goes only through dispatch()
    struct cb {
        std::size_t operator()(data const& object) { // NOLINT(misc-no-recursion)
            // keeps a frame for each level, so that the recursion is not optimized into a loop
            volatile char frame[64] {}; // NOLINT(*-avoid-c-arrays)
            frame[0] = 1;
            return dispatch(*this, object) + static_cast<std::size_t>(frame[0]);
        }
    };
    if (!util::run_with_stack_guard([] { return util::is_stack_guard_active(); })) {
        GTEST_SKIP() << "the stack guard is disabled (ENABLE_STACK_GUARD=OFF)";
    }
    int4 object {};
    EXPECT_THROW(
            util::run_with_stack_guard([&] { return dispatch(cb {}, object); }, 256UL * 1024UL, 64UL * 1024UL),
            util::stack_guard_error);
}

} // namespace takatori::type
