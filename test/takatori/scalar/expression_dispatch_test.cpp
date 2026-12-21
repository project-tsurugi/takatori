#include <takatori/scalar/dispatch.h>

#include <cstddef>

#include <gtest/gtest.h>

#include <takatori/util/stack_guard.h>

#include "test_utils.h"

namespace takatori::scalar {

class expression_dispatch_test : public ::testing::Test {};

TEST_F(expression_dispatch_test, simple) {
    struct cb {
        int operator()(expression const&) { std::abort(); }
        int operator()(immediate const& expr) {
            return util::downcast<value::int4>(expr.value()).get();
        }
    };

    auto v = dispatch(cb {}, constant(100));
    EXPECT_EQ(v, 100);
}

TEST_F(expression_dispatch_test, switch) {
    struct cb {
        int operator()(expression const&) { throw std::domain_error("default"); }
        int operator()(immediate const&) {
            return 1;
        }
        int operator()(variable_reference const&) {
            return 2;
        }
    };

    EXPECT_EQ(dispatch(cb {}, constant(0)), 1);
    EXPECT_EQ(dispatch(cb {}, varref(0)), 2);
    EXPECT_THROW(dispatch(cb {}, unary(unary_operator::plus, constant(1))), std::domain_error);
}

TEST_F(expression_dispatch_test, void) {
    struct cb {
        void operator()(expression const&) { std::abort(); }
        void operator()(immediate const&) {
            r = 1;
        }
        void operator()(variable_reference const&) {
            r = 2;
        }
        int r {};
    };

    cb c;

    dispatch(c, constant(0));
    EXPECT_EQ(c.r, 1);

    dispatch(c, varref(0));
    EXPECT_EQ(c.r, 2);
}

TEST_F(expression_dispatch_test, stack_guard) {
    // dispatches the same object again, so that the recursion goes only through dispatch()
    struct cb {
        std::size_t operator()(expression const& object) { // NOLINT(misc-no-recursion)
            // keeps a frame for each level, so that the recursion is not optimized into a loop
            volatile char frame[64] {}; // NOLINT(*-avoid-c-arrays)
            frame[0] = 1;
            return dispatch(*this, object) + static_cast<std::size_t>(frame[0]);
        }
    };
    if (!util::run_with_stack_guard([] { return util::is_stack_guard_active(); })) {
        GTEST_SKIP() << "the stack guard is disabled (ENABLE_STACK_GUARD=OFF)";
    }
    auto object = constant(1);
    EXPECT_THROW(
            util::run_with_stack_guard([&] { return dispatch(cb {}, object); }, 256UL * 1024UL, 64UL * 1024UL),
            util::stack_guard_error);
}

} // namespace takatori::scalar
