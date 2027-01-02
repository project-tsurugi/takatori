#pragma once

#include <ostream>
#include <string>
#include <string_view>

#include <cstdlib>

namespace takatori::relation::intermediate {

/**
 * @brief represents how join_hint specifies the index to search.
 */
enum class join_hint_index_kind {
    /// @brief the compiler can choose any index.
    any,

    /// @brief the primary index of the target table.
    primary,

    /// @brief the index which join_hint::index() returns.
    specified,
};

/**
 * @brief returns string representation of the value.
 * @param value the target value
 * @return the corresponded string representation
 */
inline constexpr std::string_view to_string_view(join_hint_index_kind value) noexcept {
    using namespace std::string_view_literals;
    using kind = join_hint_index_kind;
    switch (value) {
        case kind::any: return "any"sv;
        case kind::primary: return "primary"sv;
        case kind::specified: return "specified"sv;
    }
    std::abort();
}

/**
 * @brief appends string representation of the given value.
 * @param out the target output
 * @param value the target value
 * @return the output
 */
inline std::ostream& operator<<(std::ostream& out, join_hint_index_kind value) {
    return out << to_string_view(value);
}

} // namespace takatori::relation::intermediate
