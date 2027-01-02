#pragma once

#include <ostream>
#include <string>
#include <string_view>

#include <cstdlib>

namespace takatori::relation::intermediate {

/**
 * @brief represents a kind of join_hint.
 */
enum class join_hint_kind {
    /// @brief joins the right input by shuffling both inputs, without searching its indices.
    shuffle_join,

    /// @brief joins the right input by searching its index for each row of the left input.
    index_join,
};

/**
 * @brief returns string representation of the value.
 * @param value the target value
 * @return the corresponded string representation
 */
inline constexpr std::string_view to_string_view(join_hint_kind value) noexcept {
    using namespace std::string_view_literals;
    using kind = join_hint_kind;
    switch (value) {
        case kind::shuffle_join: return "shuffle_join"sv;
        case kind::index_join: return "index_join"sv;
    }
    std::abort();
}

/**
 * @brief appends string representation of the given value.
 * @param out the target output
 * @param value the target value
 * @return the output
 */
inline std::ostream& operator<<(std::ostream& out, join_hint_kind value) {
    return out << to_string_view(value);
}

} // namespace takatori::relation::intermediate
