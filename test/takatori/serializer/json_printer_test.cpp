#include <takatori/serializer/json_printer.h>

#include <functional>
#include <iomanip>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

namespace takatori::serializer {

class json_printer_test : public ::testing::Test {
protected:
    std::ostringstream buf;
};

TEST_F(json_printer_test, integer) {
    json_printer printer { buf };
    printer.integer(1);
    EXPECT_EQ(buf.str(), "1");
}

TEST_F(json_printer_test, unsigned_integer) {
    json_printer printer { buf };
    printer.unsigned_integer(1);
    EXPECT_EQ(buf.str(), "1");
}

TEST_F(json_printer_test, binary_float) {
    json_printer printer { buf };
    printer.binary_float(1.25);
    EXPECT_EQ(buf.str(), "1.25");
}

TEST_F(json_printer_test, number) {
    json_printer printer { buf };
    printer.number(decimal::triple { "1.25" });
    EXPECT_EQ(buf.str(), "1.25");
}

TEST_F(json_printer_test, string) {
    json_printer printer { buf };
    printer.string("Hello");
    EXPECT_EQ(buf.str(), "\"Hello\"");
}

TEST_F(json_printer_test, string_escape) {
    json_printer printer { buf };
    printer.string("\r\n\t\"\\");
    EXPECT_EQ(buf.str(), "\"\\r\\n\\t\\\"\\\\\"");
}

TEST_F(json_printer_test, string_multibyte) {
    json_printer printer { buf };
    printer.string("\u3042");
    EXPECT_EQ(buf.str(), "\"\u3042\"");
}

TEST_F(json_printer_test, string_control_c0) {
    json_printer printer { buf };
    printer.string({ "\x00\x01\x1f", 3 });
    EXPECT_EQ(buf.str(), R"("\u0000\u0001\u001f")");
}

TEST_F(json_printer_test, string_control_del) {
    json_printer printer { buf };
    printer.string("\x7e\x7f");
    EXPECT_EQ(buf.str(), R"("~\u007f")");
}

TEST_F(json_printer_test, string_control_c1) {
    json_printer printer { buf };
    // U+0080, U+0085, U+009F
    printer.string("\xc2\x80" "\xc2\x85" "\xc2\x9f");
    EXPECT_EQ(buf.str(), R"("\u0080\u0085\u009f")");
}

TEST_F(json_printer_test, string_multibyte_boundary) {
    // both ends of each sequence length, and around the surrogates
    for (std::string s : {
            "\xc2\xa0", // U+00A0: next to C1 control characters
            "\xdf\xbf", // U+07FF
            "\xe0\xa0\x80", // U+0800
            "\xed\x9f\xbf", // U+D7FF
            "\xee\x80\x80", // U+E000
            "\xef\xbf\xbf", // U+FFFF
            "\xf0\x90\x80\x80", // U+10000
            "\xf4\x8f\xbf\xbf", // U+10FFFF
    }) {
        std::ostringstream out;
        json_printer printer { out };
        printer.string(s);
        EXPECT_EQ(out.str(), "\"" + s + "\"");
    }
}

TEST_F(json_printer_test, string_invalid_utf8) {
    using namespace std::string_literals;
    for (auto&& [input, expected] : std::vector<std::pair<std::string, std::string>> {
            // continuation byte without head
            { "a\x81" "b"s, R"("a\\x81b")" },
            // never appear in UTF-8
            { "a\xff" "b"s, R"("a\\xffb")" },
            // truncated by the end of string
            { "a\xe3\x81"s, R"("a\\xe3\\x81")" },
            // truncated by the following character
            { "\xe3\x81" "b"s, R"("\\xe3\\x81b")" },
            { "\xe3\xe3\x81\x82"s, "\"\\\\xe3\xe3\x81\x82\"" },
            // overlong
            { "\xc0\x80"s, R"("\\xc0\\x80")" },
            { "\xe0\x80\x80"s, R"("\\xe0\\x80\\x80")" },
            { "\xf0\x80\x80\x80"s, R"("\\xf0\\x80\\x80\\x80")" },
            // surrogate
            { "\xed\xa0\x80"s, R"("\\xed\\xa0\\x80")" },
            { "\xed\xbf\xbf"s, R"("\\xed\\xbf\\xbf")" },
            // exceeds U+10FFFF
            { "\xf4\x90\x80\x80"s, R"("\\xf4\\x90\\x80\\x80")" },
    }) {
        std::ostringstream out;
        json_printer printer { out };
        printer.string(input);
        EXPECT_EQ(out.str(), expected);
    }
}

TEST_F(json_printer_test, property_name_escape) {
    json_printer printer { buf };
    printer.struct_begin();
    printer.property_begin("\x7f");
    printer.integer(1);
    printer.property_end();
    printer.struct_end();
    EXPECT_EQ(buf.str(), R"({"\u007f":1})");
}

TEST_F(json_printer_test, boolean) {
    json_printer printer { buf };
    printer.boolean(true);
    EXPECT_EQ(buf.str(), "true");
}

TEST_F(json_printer_test, pointer) {
    json_printer printer { buf };
    printer.pointer(nullptr);
    EXPECT_EQ(buf.str(), "\"@1\"");
}

TEST_F(json_printer_test, pointer_disable_index) {
    json_printer printer { buf };
    printer.enable_pointer_index(false);

    printer.pointer(&printer);
    auto s = buf.str();
    EXPECT_EQ(s.find("\"0x"), 0);
    EXPECT_EQ(s.rfind('"'), s.size() - 1);
}

TEST_F(json_printer_test, struct_empty) {
    json_printer printer { buf };
    printer.struct_begin();
    printer.struct_end();
    EXPECT_EQ(buf.str(), "{}");
}

TEST_F(json_printer_test, struct_property) {
    json_printer printer { buf };
    printer.struct_begin();

    printer.property_begin("value");
    printer.integer(1);
    printer.property_end();

    printer.struct_end();
    EXPECT_EQ(buf.str(), "{\"value\":1}");
}

TEST_F(json_printer_test, struct_property_multiple) {
    json_printer printer { buf };
    printer.struct_begin();

    printer.property_begin("a");
    printer.integer(1);
    printer.property_end();

    printer.property_begin("b");
    printer.integer(2);
    printer.property_end();

    printer.property_begin("c");
    printer.integer(3);
    printer.property_end();

    printer.struct_end();
    EXPECT_EQ(buf.str(), "{\"a\":1,\"b\":2,\"c\":3}");
}

TEST_F(json_printer_test, struct_property_absent) {
    json_printer printer { buf };
    printer.struct_begin();

    printer.property_begin("a");
    printer.integer(1);
    printer.property_end();

    printer.property_begin("b");
    printer.property_end();

    printer.property_begin("c");
    printer.integer(3);
    printer.property_end();

    printer.struct_end();
    EXPECT_EQ(buf.str(), "{\"a\":1,\"c\":3}");
}

TEST_F(json_printer_test, struct_property_null) {
    json_printer printer { buf };
    printer.enable_null_if_absent(true);

    printer.struct_begin();

    printer.property_begin("a");
    printer.integer(1);
    printer.property_end();

    printer.property_begin("b");
    printer.property_end();

    printer.property_begin("c");
    printer.integer(3);
    printer.property_end();

    printer.struct_end();
    EXPECT_EQ(buf.str(), "{\"a\":1,\"b\":null,\"c\":3}");
}

TEST_F(json_printer_test, array_empty) {
    json_printer printer { buf };
    printer.array_begin();
    printer.array_end();
    EXPECT_EQ(buf.str(), "[]");
}

TEST_F(json_printer_test, array_value) {
    json_printer printer { buf };
    printer.array_begin();
    printer.integer(1);
    printer.array_end();
    EXPECT_EQ(buf.str(), "[1]");
}

TEST_F(json_printer_test, array_value_multiple) {
    json_printer printer { buf };
    printer.array_begin();
    printer.integer(1);
    printer.integer(2);
    printer.integer(3);
    printer.array_end();
    EXPECT_EQ(buf.str(), "[1,2,3]");
}

TEST_F(json_printer_test, max_output_size) {
    // each output is accepted just at its size, and rejected at any smaller size
    for (auto&& print : std::vector<std::function<void(json_printer&)>> {
            [](auto& p) { p.string("Hello"); },
            [](auto& p) { p.string("\"\n\x7f\u3042\xff"); },
            [](auto& p) { p.integer(-100); },
            [](auto& p) { p.unsigned_integer(100); },
            [](auto& p) { p.binary_float(1.25); },
            [](auto& p) { p.number(decimal::triple { "1.25" }); },
            [](auto& p) { p.boolean(true); },
            [](auto& p) { p.boolean(false); },
            [](auto& p) { p.pointer(nullptr); },
            [](auto& p) { static int target; p.enable_pointer_index(false); p.pointer(&target); },
            [](auto& p) { p.struct_begin(); p.struct_end(); },
            [](auto& p) { p.array_begin(); p.integer(1); p.integer(2); p.array_end(); },
            [](auto& p) {
                p.enable_null_if_absent(true);
                p.struct_begin();
                p.property_begin("a");
                p.integer(1);
                p.property_end();
                p.property_begin("b");
                p.property_end();
                p.struct_end();
            },
            // the size is the total of the top level values
            [](auto& p) { p.integer(1); p.integer(2); },
    }) {
        std::ostringstream unlimited;
        json_printer p0 { unlimited };
        print(p0);
        auto size = unlimited.str().size();

        std::ostringstream enough;
        json_printer p1 { enough, size };
        EXPECT_NO_THROW(print(p1)) << unlimited.str();
        EXPECT_EQ(enough.str(), unlimited.str());

        for (std::size_t limit = 0; limit < size; ++limit) {
            std::ostringstream less;
            json_printer p2 { less, limit };
            EXPECT_THROW(print(p2), json_printer_limit_error) << unlimited.str() << " limit=" << limit;
        }
    }
}

TEST_F(json_printer_test, max_output_size_existing_contents) {
    // only the output of the printer is counted
    buf << "0123456789";
    json_printer printer { buf, 1 };
    EXPECT_NO_THROW(printer.integer(1));
    EXPECT_EQ(buf.str(), "01234567891");
}

TEST_F(json_printer_test, max_output_size_stream_exceptions) {
    // the exception is the same even if the printing target enables its own exceptions
    buf.exceptions(std::ios_base::badbit | std::ios_base::failbit);
    json_printer printer { buf, 1 };
    EXPECT_NO_THROW(printer.integer(1));
    EXPECT_THROW(printer.integer(2), json_printer_limit_error);
}

TEST_F(json_printer_test, max_output_size_same_format) {
    // the limit does not change the format
    std::ostringstream unlimited;
    unlimited << std::setprecision(12);
    json_printer { unlimited }.binary_float(1.23456789);

    buf << std::setprecision(12);
    json_printer { buf, 100 }.binary_float(1.23456789);
    EXPECT_EQ(buf.str(), unlimited.str());
}

TEST_F(json_printer_test, top_value_multiple) {
    json_printer printer { buf };
    printer.integer(1);
    printer.integer(2);
    printer.integer(3);
    EXPECT_EQ(buf.str(), "1\n2\n3");
}

} // namespace takatori::serializer
