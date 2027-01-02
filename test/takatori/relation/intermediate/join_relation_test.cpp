#include <takatori/relation/intermediate/join.h>

#include <type_traits>

#include <gtest/gtest.h>

#include <takatori/relation/test_utils.h>

#include <takatori/util/clonable.h>

namespace takatori::relation::intermediate {

class join_relation_test : public ::testing::Test {};

static_assert(join::tag == expression_kind::join_relation);
static_assert(std::is_same_v<type_of_t<join::tag>, join>);
static_assert(is_available_in_intermediate_plan(join::tag));
static_assert(!is_available_in_step_plan(join::tag));

TEST_F(join_relation_test, simple) {
    join expr {
        join_kind::full_outer,
        constant(1),
    };

    EXPECT_EQ(&expr.left().owner(), &expr);
    EXPECT_EQ(&expr.right().owner(), &expr);
    EXPECT_EQ(&expr.output().owner(), &expr);

    EXPECT_EQ(expr.operator_kind(), join_kind::full_outer);
    EXPECT_EQ(expr.condition(), constant(1));
    EXPECT_EQ(expr.condition()->parent_element(), &expr);

    {
        auto p = expr.input_ports();
        ASSERT_EQ(p.size(), 2);
        EXPECT_EQ(&p[0], &expr.left());
        EXPECT_EQ(&p[1], &expr.right());
        EXPECT_TRUE(is_valid_port_list(p));
    }
    {
        auto p = expr.output_ports();
        ASSERT_EQ(p.size(), 1);
        EXPECT_EQ(&p[0], &expr.output());
        EXPECT_TRUE(is_valid_port_list(p));
    }
}

TEST_F(join_relation_test, cross) {
    join expr {
        join_kind::inner,
    };

    EXPECT_EQ(&expr.left().owner(), &expr);
    EXPECT_EQ(&expr.right().owner(), &expr);
    EXPECT_EQ(&expr.output().owner(), &expr);

    EXPECT_EQ(expr.operator_kind(), join_kind::inner);
    EXPECT_FALSE(expr.condition());
}

TEST_F(join_relation_test, clone) {
    join expr {
            join_kind::full_outer,
            constant(1),
    };

    auto copy = util::clone_unique(expr);
    EXPECT_EQ(expr, *copy);
    EXPECT_NE(std::addressof(expr), copy.get());
}

TEST_F(join_relation_test, clone_move) {
    join expr {
            join_kind::full_outer,
            constant(1),
    };

    auto copy = util::clone_unique(expr);
    EXPECT_EQ(expr, *copy);
    EXPECT_NE(std::addressof(expr), copy.get());

    auto move = util::clone_unique(std::move(expr));
    EXPECT_NE(std::addressof(expr), move.get());
    EXPECT_EQ(*copy, *move);
}

TEST_F(join_relation_test, hint) {
    join expr {
            join_kind::inner,
            constant(1),
    };
    EXPECT_FALSE(expr.hint());

    expr.hint() = join_hint { join_hint_kind::shuffle_join };
    ASSERT_TRUE(expr.hint());
    EXPECT_EQ(expr.hint()->kind(), join_hint_kind::shuffle_join);
    EXPECT_EQ(expr.hint()->index_kind(), join_hint_index_kind::any);
    EXPECT_FALSE(expr.hint()->index());

    expr.hint() = join_hint { join_hint_kind::index_join, join_hint::primary_index_t {} };
    EXPECT_EQ(expr.hint()->kind(), join_hint_kind::index_join);
    EXPECT_EQ(expr.hint()->index_kind(), join_hint_index_kind::primary);
    EXPECT_FALSE(expr.hint()->index());

    expr.hint() = join_hint { join_hint_kind::index_join, tabledesc("I0") };
    EXPECT_EQ(expr.hint()->kind(), join_hint_kind::index_join);
    EXPECT_EQ(expr.hint()->index_kind(), join_hint_index_kind::specified);
    EXPECT_EQ(expr.hint()->index(), tabledesc("I0"));
}

TEST_F(join_relation_test, hint_constructor) {
    join_hint hint { join_hint_kind::shuffle_join };
    EXPECT_EQ((join { join_kind::inner, constant(1), hint }).hint(), hint);
    EXPECT_EQ((join { join_kind::inner, util::clone_unique(constant(1)), hint }).hint(), hint);
    EXPECT_EQ((join { join_kind::inner, std::unique_ptr<scalar::expression> {}, hint }).hint(), hint);
    EXPECT_EQ((join { join_kind::inner, join::endpoint {}, join::endpoint {}, nullptr, hint }).hint(), hint);
}

TEST_F(join_relation_test, hint_clone) {
    join expr {
            join_kind::inner,
            constant(1),
            join_hint { join_hint_kind::index_join, tabledesc("I0") },
    };

    auto copy = util::clone_unique(expr);
    EXPECT_EQ(expr, *copy);
    EXPECT_EQ(copy->hint(), (join_hint { join_hint_kind::index_join, tabledesc("I0") }));

    auto move = util::clone_unique(std::move(expr));
    EXPECT_EQ(*copy, *move);
    EXPECT_EQ(move->hint(), (join_hint { join_hint_kind::index_join, tabledesc("I0") }));
}

TEST_F(join_relation_test, hint_compare) {
    join a { join_kind::inner };
    join b { join_kind::inner };
    EXPECT_EQ(a, b);

    a.hint() = join_hint { join_hint_kind::index_join };
    EXPECT_NE(a, b);

    b.hint() = join_hint { join_hint_kind::index_join, join_hint::primary_index_t {} };
    EXPECT_NE(a, b);

    b.hint() = join_hint { join_hint_kind::index_join, tabledesc("I0") };
    EXPECT_NE(a, b);

    b.hint() = join_hint { join_hint_kind::index_join };
    EXPECT_EQ(a, b);
}

TEST_F(join_relation_test, output) {
    join expr {
            join_kind::full_outer,
            constant(1),
    };

    std::cout << expr << std::endl;
}

} // namespace takatori::relation::intermediate
