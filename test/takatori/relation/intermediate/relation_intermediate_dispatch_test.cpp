#include <takatori/relation/intermediate/dispatch.h>

#include <cstddef>

#include <gtest/gtest.h>

#include <takatori/util/stack_guard.h>

#include <takatori/relation/test_utils.h>

#include <takatori/relation/step/flatten.h>

namespace takatori::relation::intermediate {

class relation_intermediate_dispatch_test : public ::testing::Test {};

TEST_F(relation_intermediate_dispatch_test, simple) {
    struct cb {
        int operator()(distinct const& op) { return value_of<int>(op.group_keys()[0]); }
        int operator()(expression const&) { return 0; }
    };
    distinct e { vardesc(1) };
    auto r = dispatch(cb {}, e);
    EXPECT_EQ(r, 1);
}

TEST_F(relation_intermediate_dispatch_test, common) {
    struct cb {
        int operator()(filter const& op) { return value_of<value::int4>(op.condition()); }
        int operator()(expression const&) { return 0; }
    };
    filter e { constant(100) };
    auto r = dispatch(cb {}, e);
    EXPECT_EQ(r, 100);
}

TEST_F(relation_intermediate_dispatch_test, switch) {
    struct cb {
        int operator()(distinct const&) { return 1; }
        int operator()(intersection const&) { return 2; }
        int operator()(difference const&) { return 3; }
        int operator()(expression const&) { return -1; }
    };
    EXPECT_EQ(dispatch(cb {}, distinct { vardesc(1) }), 1);
    EXPECT_EQ(dispatch(cb {}, intersection { { vardesc(1), vardesc(2) } }), 2);
    EXPECT_EQ(dispatch(cb {}, difference { { vardesc(1), vardesc(2) } }), 3);
    EXPECT_EQ(dispatch(cb {}, limit {}), -1);
}

TEST_F(relation_intermediate_dispatch_test, unsupported) {
    struct cb {
        int operator()(expression const&) { return 0; }
    };
    step::flatten e;
    EXPECT_THROW(dispatch(cb {}, e), std::invalid_argument);
}

TEST_F(relation_intermediate_dispatch_test, stack_guard) {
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
    filter object { constant(1) };
    EXPECT_THROW(
            util::run_with_stack_guard([&] { return dispatch(cb {}, object); }, 256UL * 1024UL, 64UL * 1024UL),
            util::stack_guard_error);
}

} // namespace takatori::relation::intermediate
