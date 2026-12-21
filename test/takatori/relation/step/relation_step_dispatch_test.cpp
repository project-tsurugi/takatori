#include <takatori/relation/step/dispatch.h>

#include <cstddef>

#include <gtest/gtest.h>

#include <takatori/util/stack_guard.h>

#include <takatori/relation/test_utils.h>

#include <takatori/relation/intermediate/distinct.h>

namespace takatori::relation::step {

class relation_step_dispatch_test : public ::testing::Test {};

TEST_F(relation_step_dispatch_test, simple) {
    struct cb {
        int operator()(flatten const&) { return 1; }
        int operator()(expression const&) { return 0; }
    };
    flatten e;
    auto r = dispatch(cb {}, e);
    EXPECT_EQ(r, 1);
}

TEST_F(relation_step_dispatch_test, common) {
    struct cb {
        int operator()(filter const& op) { return value_of<value::int4>(op.condition()); }
        int operator()(expression const&) { return 0; }
    };
    filter e { constant(100) };
    auto r = dispatch(cb {}, e);
    EXPECT_EQ(r, 100);
}

TEST_F(relation_step_dispatch_test, switch) {
    struct cb {
        int operator()(flatten const&) { return 1; }
        int operator()(intersection const&) { return 2; }
        int operator()(difference const&) { return 3; }
        int operator()(expression const&) { return -1; }
    };
    EXPECT_EQ(dispatch(cb {}, flatten {}), 1);
    EXPECT_EQ(dispatch(cb {}, intersection {}), 2);
    EXPECT_EQ(dispatch(cb {}, difference {}), 3);
    EXPECT_EQ(dispatch(cb {}, buffer { 2 }), -1);
}

TEST_F(relation_step_dispatch_test, unsupported) {
    struct cb {
        int operator()(expression const&) { return 0; }
    };
    intermediate::distinct e { vardesc(1) };
    EXPECT_THROW(dispatch(cb {}, e), std::invalid_argument);
}

TEST_F(relation_step_dispatch_test, stack_guard) {
    // dispatches the same object again, so that the recursion goes only through dispatch()
    struct cb {
        std::size_t operator()(relation::expression const& object) { // NOLINT(misc-no-recursion)
            // keeps a frame for each level, so that the recursion is not optimized into a loop
            volatile char frame[64] {}; // NOLINT(*-avoid-c-arrays)
            frame[0] = 1;
            return dispatch(*this, object) + static_cast<std::size_t>(frame[0]);
        }
    };
    if (!util::run_with_stack_guard([] { return util::is_stack_guard_active(); })) {
        GTEST_SKIP() << "the stack guard is disabled (ENABLE_STACK_GUARD=OFF)";
    }
    flatten object {};
    EXPECT_THROW(
            util::run_with_stack_guard([&] { return dispatch(cb {}, object); }, 256UL * 1024UL, 64UL * 1024UL),
            util::stack_guard_error);
}

} // namespace takatori::relation::step
