#pragma once

#include <ostream>
#include <variant>

#include <takatori/descriptor/relation.h>

#include <takatori/util/optional_ptr.h>

#include "join_hint_index_kind.h"
#include "join_hint_kind.h"

namespace takatori::relation::intermediate {

/**
 * @brief represents an optimizer hint to choose the join method.
 * @details The hints never change the result of the join operation.
 *      The compiler may ignore any hints, and then it chooses the join method as if the hints are not specified.
 */
class join_hint {
public:
    /// @brief the hint kind type.
    using kind_type = join_hint_kind;

    /// @brief the index kind type.
    using index_kind_type = join_hint_index_kind;

    /// @brief represents the primary index of the target table.
    struct primary_index_t {};

    /// @brief the index specification type.
    using index_type = std::variant<
            std::monostate, // any
            primary_index_t, // primary
            descriptor::relation>; // specified

    /**
     * @brief creates a new instance.
     * @param kind the hint kind
     * @param index the index to search, which has no effect if the hint kind does not use indices
     */
    explicit join_hint(kind_type kind, index_type index = {}) noexcept;

    /**
     * @brief returns the hint kind.
     * @return the hint kind
     */
    [[nodiscard]] kind_type kind() const noexcept;

    /**
     * @brief returns how this specifies the index to search.
     * @return the index kind
     */
    [[nodiscard]] index_kind_type index_kind() const noexcept;

    /**
     * @brief returns the specified index to search.
     * @return the specified index
     * @return empty if index_kind() is not join_hint_index_kind::specified
     */
    [[nodiscard]] util::optional_ptr<descriptor::relation const> index() const noexcept;

    /**
     * @brief returns whether or not the two hints are equivalent.
     * @param a the first element
     * @param b the second element
     * @return true if a == b
     * @return false otherwise
     */
    friend bool operator==(join_hint const& a, join_hint const& b) noexcept;

    /**
     * @brief returns whether or not the two hints are different.
     * @param a the first element
     * @param b the second element
     * @return true if a != b
     * @return false otherwise
     */
    friend bool operator!=(join_hint const& a, join_hint const& b) noexcept;

    /**
     * @brief appends string representation of the given value.
     * @param out the target output
     * @param value the target value
     * @return the output
     */
    friend std::ostream& operator<<(std::ostream& out, join_hint const& value);

private:
    kind_type kind_;
    index_type index_;
};

} // namespace takatori::relation::intermediate
