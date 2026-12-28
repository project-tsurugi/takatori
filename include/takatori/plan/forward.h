#pragma once

#include <initializer_list>
#include <ostream>
#include <vector>

#include <takatori/relation/details/row_slice.h>

#include <takatori/util/clone_tag.h>

#include "exchange.h"
#include "forward_ordering.h"
#include "step_kind.h"

namespace takatori::plan {

/**
 * @brief exchange just the input data.
 */
class forward : public exchange {
public:
    /// @brief row slice type.
    using row_slice_type = relation::details::row_slice;

    /// @brief the ordering properties type.
    using ordering_type = forward_ordering_set;

    /// @brief the kind of this step.
    static constexpr step_kind tag = step_kind::forward;

    /**
     * @brief creates a new object.
     * @note the created object does not have any exchange columns, please define them using columns()
     */
    forward() = default;

    /**
     * @brief creates a new object.
     * @param row_slice the row slice: this operation will only keep the rows in the specified range of the relation
     * @param ordering the properties about the row order
     * @note the created object does not have any exchange columns, please define them using columns()
     */
    explicit forward(
            row_slice_type row_slice,
            ordering_type ordering = {}) noexcept;

    /**
     * @brief creates a new object.
     * @param columns the exchange columns
     * @param row_slice the row slice: this operation will only keep the rows in the specified range of the relation
     * @param ordering the properties about the row order
     */
    explicit forward(
            std::vector<descriptor::variable> columns,
            row_slice_type row_slice = {},
            ordering_type ordering = {}) noexcept;

    /**
     * @brief creates a new object.
     * @param columns the exchange columns
     * @param row_slice the row slice: this operation will only keep the rows in the specified range of the relation
     * @param ordering the properties about the row order
     */
    forward(
            std::initializer_list<descriptor::variable> columns,
            row_slice_type row_slice = {},
            ordering_type ordering = {}) noexcept;

    /**
     * @brief creates a new object.
     * @details the created object does not have upstream processes, nor downstream processes.
     * @param other the copy source
     */
    explicit forward(util::clone_tag_t, forward const& other);

    /**
     * @brief creates a new object.
     * @details the created object does not have upstream processes, nor downstream processes.
     * @param other the move source
     */
    explicit forward(util::clone_tag_t, forward&& other);

    [[nodiscard]] step_kind kind() const noexcept override;
    [[nodiscard]] forward* clone() const& override;
    [[nodiscard]] forward* clone() && override;

    [[nodiscard]] util::sequence_view<descriptor::variable const> input_columns() const noexcept override;
    [[nodiscard]] util::sequence_view<descriptor::variable const> output_columns() const noexcept override;

    /**
     * @brief returns the columns to exchange.
     * @return the columns to exchange
     */
    [[nodiscard]] std::vector<descriptor::variable>& columns() noexcept;

    /// @copydoc columns()
    [[nodiscard]] std::vector<descriptor::variable> const& columns() const noexcept;

    /**
     * @brief returns the row slice of this exchange.
     * @details This exchange only passes the rows in the slice of the whole input
     *      (the outputs of all upstream processes together) to the downstream.
     *      If ordering() contains forward_ordering::respect_input and the input relation is an ordered relation,
     *      the slice is taken in the order defined by the input relation.
     *      Otherwise, the input rows are not ordered: which rows are passed is not specified,
     *      and only the number of rows is defined.
     * @return the row slice
     * @see ordering()
     */
    [[nodiscard]] row_slice_type& row_slice() noexcept;

    /// @copydoc row_slice()
    [[nodiscard]] row_slice_type const& row_slice() const noexcept;

    /**
     * @brief returns the properties about the row order of this exchange.
     * @details Each property is effective only if the input relation is an ordered relation.
     *      If this is empty, this exchange does not consider the row order.
     *      Note that the concatenation of two or more input relations is not an ordered relation.
     * @return the ordering properties
     * @see forward_ordering
     */
    [[nodiscard]] ordering_type& ordering() noexcept;

    /// @copydoc ordering()
    [[nodiscard]] ordering_type const& ordering() const noexcept;

    /**
     * @brief returns whether or not this exchange blocks the downstream until all upstream processes are completed.
     * @details If this is `true`, the downstream processes never obtain any rows from this exchange
     *      until all upstream processes are completed, even if the rows in the slice are already available
     *      (see row_slice()).
     *      Otherwise, the downstream processes may start before the upstream processes are completed,
     *      and they may run concurrently.
     *      This does not affect the output relation of this exchange, including its row order (see ordering()).
     * @return true if this exchange blocks the downstream
     * @return false otherwise (default)
     */
    [[nodiscard]] bool blocking() const noexcept;

    /**
     * @brief sets whether or not this exchange blocks the downstream until all upstream processes are completed.
     * @param enabled true to block the downstream, otherwise false
     * @return this
     * @see blocking()
     */
    forward& blocking(bool enabled) noexcept;

    /**
     * @brief returns whether the two elements are equivalent.
     * @details this don't compare upstream processes nor downstream processes.
     * @details This operation does not consider which the input/output ports are connected to.
     * @param a the first element
     * @param b the second element
     * @return true if a == b
     * @return false otherwise
     */
    friend bool operator==(forward const& a, forward const& b) noexcept;

    /**
     * @brief returns whether the two elements are different.
     * @details this don't compare upstream processes nor downstream processes.
     * @details This operation does not consider which the input/output ports are connected to.
     * @param a the first element
     * @param b the second element
     * @return true if a != b
     * @return false otherwise
     */
    friend bool operator!=(forward const& a, forward const& b) noexcept;

    /**
     * @brief appends string representation of the given value.
     * @param out the target output
     * @param value the target value
     * @return the output
     */
    friend std::ostream& operator<<(std::ostream& out, forward const& value);

protected:
    [[nodiscard]] bool equals(step const& other) const noexcept override;
    std::ostream& print_to(std::ostream& out) const override;

private:
    std::vector<descriptor::variable> columns_ {};
    row_slice_type row_slice_;
    ordering_type ordering_ {};
    bool blocking_ { false };
};

} // namespace takatori::plan
