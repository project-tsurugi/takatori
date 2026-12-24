#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <ostream>
#include <stdexcept>

#include "object_acceptor.h"

namespace takatori::serializer {

/**
 * @brief an exception thrown when the output of json_printer exceeds its maximum size.
 * @see json_printer
 */
class json_printer_limit_error : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

/**
 * @brief an implementation of object_acceptor that print data as JSON format.
 * @details If multiple values are passed to top level input,
 *      this will separate with a LF character.
 *
 *      The strings (including property names) are treated as UTF-8, and always printed as valid JSON strings.
 *      Control characters (U+0000-U+001F and U+007F-U+009F) are escaped.
 *      Each byte which is not a part of valid UTF-8 sequences is printed as `\\xHH` (`HH` is its hexadecimal value),
 *      which JSON parsers read as the 4 characters `\xHH`.
 * @note This is designed for debugging.
 *      No pretty printing feature is provided, please use other JSON pretty printing tools.
 */
class json_printer final : public object_acceptor {
public:
    /// @brief the size type.
    using size_type = std::size_t;

    /**
     * @brief creates a new instance.
     * @details If the maximum output size is specified, the operations of this object throw json_printer_limit_error
     *      when the total output size of this object exceeds it.
     *      After that, what this object has printed is unspecified (it may not even be a prefix of the JSON),
     *      and this object must not be used anymore.
     * @note If the maximum output size is specified, the format settings of the printing target (e.g. precision)
     *      are copied in the constructor, and are not synchronized with the target after that.
     * @param out the printing target
     * @param max_output_size the maximum output size in bytes (0 allows no output), or empty if it is unlimited
     */
    explicit json_printer(std::ostream& out, std::optional<size_type> max_output_size = std::nullopt);

    void string(std::string_view value) override;
    void integer(std::int64_t value) override;
    void unsigned_integer(std::uint64_t value) override;
    void binary_float(double value) override;
    void number(decimal::triple value) override;
    void boolean(bool value) override;
    void pointer(void const* value) override;
    void struct_begin() override;
    void struct_end() override;
    void array_begin() override;
    void array_end() override;
    void property_begin(std::string_view value) override;
    void property_end() override;

    /**
     * @brief sets whether or not place `null` to absent properties.
     * @param enable whether or not the feature is enabled, the default value is `false`
     * @return this
     */
    json_printer& enable_null_if_absent(bool enable) noexcept;

    /**
     * @brief sets whether or not replace pointer() with its occurrence index.
     * @details If this feature is disabled,
     * @param enable whether or not the feature is enabled, the default value is `true`
     * @return this
     */
    json_printer& enable_pointer_index(bool enable) noexcept;

    /**
     * @brief returns the current JSON depth.
     * @note this is mainly designed for testing.
     * @return 0 if this is on top level
     * @return the JSON depth
     */
    [[nodiscard]] size_type depth() const noexcept;

private:
    class impl;
    std::shared_ptr<impl> impl_;
};

} // namespace takatori::serializer
