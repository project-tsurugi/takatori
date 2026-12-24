#include <takatori/serializer/json_printer.h>

#include <memory>
#include <optional>
#include <ostream>
#include <streambuf>
#include <string>
#include <string_view>
#include <vector>
#include <unordered_map>

#include <cstddef>
#include <cstdint>

#include <takatori/util/exception.h>

namespace takatori::serializer {

using ::takatori::util::throw_exception;

namespace {

enum class json_location {
    input,
    struct_,
    array,
    property,
};

class json_state {
public:
    constexpr json_state() = default;

    constexpr json_state(json_location location) noexcept // NOLINT
        : location_(location)
    {}

    constexpr json_state(std::string_view name) noexcept // NOLINT
        : location_(json_location::property)
        , property_name_(name)
    {}

    [[nodiscard]] constexpr json_location location() const noexcept {
        return location_;
    }

    [[nodiscard]] constexpr std::string_view property_name() const noexcept {
        return property_name_;
    }

    [[nodiscard]] constexpr bool empty() const noexcept {
        return entry_count_ == 0;
    }

    constexpr void increment_entry() noexcept {
        ++entry_count_;
    }

private:
    json_location location_ { json_location::input };
    std::string_view property_name_ {};
    std::size_t entry_count_ {};
};

struct utf8_character {
    std::uint32_t code_point {};
    std::size_t length {};
};

// decodes the first character of the non-empty string,
// or returns length = 0 if the string does not start with a valid UTF-8 sequence (RFC 3629).
constexpr utf8_character decode_utf8(std::string_view value) noexcept {
    auto head = static_cast<unsigned char>(value.front());
    if (head < 0x80U) {
        return { head, 1 };
    }

    utf8_character result {};
    std::uint32_t min_code_point {}; // to reject overlong sequences
    if ((head & 0xe0U) == 0xc0U) {
        result = { head & 0x1fU, 2 };
        min_code_point = 0x80U;
    } else if ((head & 0xf0U) == 0xe0U) {
        result = { head & 0x0fU, 3 };
        min_code_point = 0x800U;
    } else if ((head & 0xf8U) == 0xf0U) {
        result = { head & 0x07U, 4 };
        min_code_point = 0x1'0000U;
    } else {
        return {};
    }

    if (value.size() < result.length) {
        return {};
    }
    for (auto c : value.substr(1, result.length - 1)) {
        auto uc = static_cast<unsigned char>(c);
        if ((uc & 0xc0U) != 0x80U) {
            return {};
        }
        result.code_point = (result.code_point << 6U) | (uc & 0x3fU);
    }

    bool surrogate = 0xd800U <= result.code_point && result.code_point <= 0xdfffU;
    if (result.code_point < min_code_point || result.code_point > 0x10'ffffU || surrogate) {
        return {};
    }
    return result;
}

constexpr bool is_plain(std::uint32_t code_point) noexcept {
    bool control = code_point < 0x20U || (0x7fU <= code_point && code_point <= 0x9fU);
    return !control && code_point != '"' && code_point != '\\';
}

// Forwards the output to the destination, and throws json_printer_limit_error instead of exceeding the maximum size.
// The destination reports its own failures (by its state, or exceptions if enabled),
// in the same way as printing to it directly.
class limited_streambuf : public std::streambuf {
public:
    explicit limited_streambuf(std::ostream& destination, std::size_t max_output_size) noexcept :
        destination_ { destination },
        max_output_size_ { max_output_size },
        rest_ { max_output_size }
    {}

protected:
    std::streamsize xsputn(char const* data, std::streamsize size) override {
        consume(static_cast<std::size_t>(size));
        destination_.write(data, size);
        return size;
    }

    int_type overflow(int_type c) override {
        if (!traits_type::eq_int_type(c, traits_type::eof())) {
            consume(1);
            destination_.put(traits_type::to_char_type(c));
        }
        return traits_type::not_eof(c);
    }

private:
    std::ostream& destination_;
    std::size_t max_output_size_;
    std::size_t rest_;

    void consume(std::size_t size) {
        if (size > rest_) {
            throw_exception(json_printer_limit_error(
                    "JSON output exceeds the maximum size: " + std::to_string(max_output_size_) + " bytes"));
        }
        rest_ -= size;
    }
};

// Owns an output stream which prints to the destination through limited_streambuf.
class limited_ostream_holder {
public:
    explicit limited_ostream_holder(std::ostream& destination, std::size_t max_output_size) :
        buffer_ { destination, max_output_size },
        stream_ { &buffer_ }
    {
        stream_.copyfmt(destination);
        // otherwise, the stream discards the exceptions from the buffer
        stream_.exceptions(std::ios_base::badbit);
    }

    [[nodiscard]] std::ostream& stream() noexcept {
        return stream_;
    }

private:
    limited_streambuf buffer_;
    std::ostream stream_;
};

} // namespace

class json_printer::impl {
public:
    explicit impl(std::ostream& out, std::optional<size_type> max_output_size) :
        limited_out_ { max_output_size ? std::make_unique<limited_ostream_holder>(out, *max_output_size) : nullptr },
        out_ { limited_out_ ? limited_out_->stream() : out }
    {
        state_stack_.emplace_back();
    }

    void string(std::string_view value) {
        do_start_object();
        print_string(value);
        do_end_object();
    }

    template<class T>
    void raw(T value) {
        do_start_object();
        out_ << value;
        do_end_object();
    }

    void boolean(bool value) {
        do_start_object();
        if (value) {
            out_ << "true";
        } else {
            out_ << "false";
        }
        do_end_object();
    }

    void pointer(void const* value) {
        do_start_object();
        if (enable_pointer_table_) {
            auto [it, success] = pointers_.emplace(value, pointers_.size() + 1);
            (void) success;
            out_ << "\"@" << it->second << "\"";
        } else {
            out_ << '"' << value << '"';
        }
        do_end_object();
    }

    void struct_begin() {
        do_start_block(json_location::struct_);
        out_ << '{';
    }

    void struct_end() {
        out_ << '}';
        do_end_block(json_location::struct_);
    }

    void array_begin() {
        do_start_block(json_location::array);
        out_ << '[';
    }

    void array_end() {
        out_ << ']';
        do_end_block(json_location::array);
    }

    void property_begin(std::string_view value) {
        auto&& top = state_stack_.back();
        if (top.location() != json_location::struct_) {
            throw_exception(std::domain_error("property only can appear in structs directly"));
        }
        state_stack_.emplace_back(value);
    }

    void property_end() {
        auto&& top = validate_location(json_location::property);
        bool empty = top.empty();
        if (empty && enable_null_if_absent_) {
            // insert null as a value
            do_start_object();
            out_ << "null";
            empty = false;
        }
        state_stack_.pop_back();
        if (!empty) {
            state_stack_.back().increment_entry();
        }
    }

    void enable_null_if_absent(bool enable) noexcept {
        enable_null_if_absent_ = enable;
    }

    void enable_pointer_index(bool enable) noexcept {
        enable_pointer_table_ = enable;
    }

    [[nodiscard]] std::size_t depth() const noexcept {
        return state_stack_.size() - 1;
    }

private:
    std::unique_ptr<limited_ostream_holder> limited_out_; // empty if the output size is unlimited
    std::ostream& out_;
    std::unordered_map<void const*, std::size_t> pointers_;
    std::vector<json_state> state_stack_;
    bool enable_null_if_absent_ { false };
    bool enable_pointer_table_ { true };

    void separate_if_continue(json_state const& state) {
        if (!state.empty()) {
            switch (state.location()) {
                case json_location::input:
                    out_ << '\n';
                    break;
                case json_location::struct_:
                case json_location::array:
                    out_ << ',';
                    break;
                case json_location::property:
                    throw_exception(std::domain_error("json property can have upto only one value"));
            }
        }
    }

    void do_start_object() {
        auto&& top = state_stack_.back();
        if (top.location() == json_location::struct_) {
            throw_exception(std::domain_error("struct can not include values directly"));
        }
        separate_if_continue(top);

        // actually starts the property when property value was present
        if (top.location() == json_location::property) {
            auto&& container = state_stack_[state_stack_.size() - 2];
            separate_if_continue(container);
            print_string(top.property_name());
            out_ << ':';
        }
    }

    void do_end_object() {
        state_stack_.back().increment_entry();
    }


    json_state& validate_location(json_location location) {
        auto&& top = state_stack_.back();
        if (top.location() != location) {
            throw_exception(std::domain_error("invalid JSON structure"));
        }
        return top;
    }

    void do_start_block(json_location location) {
        do_start_object();
        state_stack_.emplace_back(location);
    }

    void do_end_block(json_location location) {
        validate_location(location);
        state_stack_.pop_back();
        do_end_object();
    }

    void print_string(std::string_view value) {
        out_ << '"';
        std::size_t plain_size = 0; // the number of leading bytes which can be printed as is
        while (plain_size < value.size()) {
            auto [code_point, length] = decode_utf8(value.substr(plain_size));
            if (length != 0 && is_plain(code_point)) {
                plain_size += length;
                continue;
            }

            out_ << value.substr(0, plain_size);
            value.remove_prefix(plain_size);
            plain_size = 0;
            if (length != 0) {
                print_escaped_character(code_point);
                value.remove_prefix(length);
            } else {
                print_invalid_byte(value.front());
                value.remove_prefix(1);
            }
        }
        out_ << value << '"';
    }

    void print_escaped_character(std::uint32_t code_point) {
        switch (code_point) {
            case '\n': out_ << "\\n"; break;
            case '\r': out_ << "\\r"; break;
            case '\t': out_ << "\\t"; break;
            case '\\': out_ << "\\\\"; break;
            case '"': out_ << "\\\""; break;
            default:
                // only control characters (up to U+009F) reach here: the others are printed as is
                out_ << "\\u";
                print_hex(code_point, 4);
                break;
        }
    }

    void print_invalid_byte(char c) {
        // escapes the backslash too, because JSON has no escape sequences for bytes
        out_ << "\\\\x";
        print_hex(static_cast<unsigned char>(c), 2);
    }

    void print_hex(std::uint32_t value, std::size_t width) {
        constexpr std::string_view digits { "0123456789abcdef" };
        for (std::size_t i = width; i > 0; --i) {
            out_ << digits[(value >> ((i - 1) * 4U)) & 0x0fU];
        }
    }
};

json_printer::json_printer(std::ostream& out, std::optional<size_type> max_output_size) :
    impl_ { std::allocate_shared<impl>(std::allocator<impl> {}, out, max_output_size) }
{}

void json_printer::string(std::string_view value) {
    impl_->string(value);
}

void json_printer::integer(std::int64_t value) {
    impl_->raw(value);
}

void json_printer::unsigned_integer(std::uint64_t  value) {
    impl_->raw(value);
}

void json_printer::binary_float(double value) {
    impl_->raw(value);
}

void json_printer::number(decimal::triple value) {
    impl_->raw(value);
}

void json_printer::boolean(bool value) {
    impl_->boolean(value);
}

void json_printer::pointer(void const* value) {
    impl_->pointer(value);
}

void json_printer::struct_begin() {
    impl_->struct_begin();
}

void json_printer::struct_end() {
    impl_->struct_end();
}

void json_printer::array_begin() {
    impl_->array_begin();
}

void json_printer::array_end() {
    impl_->array_end();
}

void json_printer::property_begin(std::string_view value) {
    impl_->property_begin(value);
}

void json_printer::property_end() {
    impl_->property_end();
}

json_printer& json_printer::enable_null_if_absent(bool enable) noexcept {
    impl_->enable_null_if_absent(enable);
    return *this;
}

json_printer& json_printer::enable_pointer_index(bool enable) noexcept {
    impl_->enable_pointer_index(enable);
    return *this;
}

json_printer::size_type json_printer::depth() const noexcept {
    return impl_->depth();
}

} // namespace takatori::serializer
