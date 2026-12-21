#include <takatori/plan/dispatch.h>

#include <cstddef>

#include <gtest/gtest.h>

#include <takatori/util/stack_guard.h>

namespace takatori::plan {

class plan_dispatch_test : public ::testing::Test {};

TEST_F(plan_dispatch_test, simple) {
    struct cb {
        int operator()(forward const& op) { return static_cast<int>(op.row_slice().count().immediate()); }
        int operator()(step const&) { return 0; }
    };
    forward e { { 0, 100 } };
    auto r = dispatch(cb {}, e);
    EXPECT_EQ(r, 100);
}

TEST_F(plan_dispatch_test, switch) {
    struct cb {
        int operator()(process const&) { return 1; }
        int operator()(forward const&) { return 2; }
        int operator()(broadcast const&) { return 3; }
        int operator()(step const&) { return -1; }
    };
    EXPECT_EQ(dispatch(cb {}, process {}), 1);
    EXPECT_EQ(dispatch(cb {}, forward {}), 2);
    EXPECT_EQ(dispatch(cb {}, broadcast{}), 3);
    EXPECT_EQ(dispatch(cb {}, discard {}), -1);
}

TEST_F(plan_dispatch_test, stack_guard) {
    // dispatches the same object again, so that the recursion goes only through dispatch()
    struct cb {
        std::size_t operator()(step const& object) { // NOLINT(misc-no-recursion)
            // keeps a frame for each level, so that the recursion is not optimized into a loop
            volatile char frame[64] {}; // NOLINT(*-avoid-c-arrays)
            frame[0] = 1;
            return dispatch(*this, object) + static_cast<std::size_t>(frame[0]);
        }
    };
    if (!util::run_with_stack_guard([] { return util::is_stack_guard_active(); })) {
        GTEST_SKIP() << "the stack guard is disabled (ENABLE_STACK_GUARD=OFF)";
    }
    forward object {};
    EXPECT_THROW(
            util::run_with_stack_guard([&] { return dispatch(cb {}, object); }, 256UL * 1024UL, 64UL * 1024UL),
            util::stack_guard_error);
}

} // namespace takatori::plan
