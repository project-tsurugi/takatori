#include <takatori/util/stacktrace.h>

#include <atomic>
#include <cstddef>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include <gtest/gtest.h>

#include <boost/exception/diagnostic_information.hpp>

#include <takatori/util/exception.h>

namespace takatori::util {

// NOTE: these tests do not pin the contents of human readable strings.

class stacktrace_test : public ::testing::Test {};

TEST_F(stacktrace_test, default_is_empty) {
    stacktrace trace {};
    EXPECT_TRUE(trace.empty());
    EXPECT_TRUE(trace.native().empty());
    EXPECT_TRUE(trace.to_string().empty());
}

TEST_F(stacktrace_test, current) {
    auto trace = current_stacktrace();
    EXPECT_FALSE(trace.empty());
    EXPECT_FALSE(trace.to_string().empty());
}

TEST_F(stacktrace_test, output_operator) {
    auto trace = current_stacktrace();
    std::ostringstream buf {};
    buf << trace;
    EXPECT_EQ(buf.str(), trace.to_string());
}

TEST_F(stacktrace_test, find_trace) {
    try {
        throw_exception(std::out_of_range { "testing" });
    } catch (std::out_of_range const& e) {
        auto const* trace = find_trace(e);
        ASSERT_NE(trace, nullptr);
        EXPECT_FALSE(trace->empty());
        EXPECT_FALSE(trace->to_string().empty());
    }
}

TEST_F(stacktrace_test, diagnostic_information) {
    // boost::diagnostic_information() prints the attached trace through takatori::util::stacktrace
    try {
        throw_exception(std::out_of_range { "testing" });
    } catch (std::out_of_range const& e) {
        auto const* trace = find_trace(e);
        ASSERT_NE(trace, nullptr);
        auto info = ::boost::diagnostic_information(e);
        EXPECT_NE(info.find(trace->to_string()), std::string::npos);
    }
}

TEST_F(stacktrace_test, concurrent) {
    constexpr std::size_t threads = 8;
    constexpr std::size_t iterations = 20;
    std::atomic_size_t failures { 0 };
    std::vector<std::thread> workers {};
    workers.reserve(threads);
    for (std::size_t i = 0; i < threads; ++i) {
        workers.emplace_back([&failures] {
            for (std::size_t j = 0; j < iterations; ++j) {
                if (current_stacktrace().to_string().empty()) {
                    failures.fetch_add(1);
                }
            }
        });
    }
    for (auto& worker : workers) {
        worker.join();
    }
    EXPECT_EQ(failures.load(), 0);
}

#if defined(BOOST_STACKTRACE_USE_BACKTRACE)
TEST_F(stacktrace_test, shared_symbolization_state) {
    // libbacktrace keeps one symbolization state in the process, instead of one for each thread
    // NOTE: this depends on the internals of Boost.Stacktrace, as there are no public ways to see the state
    auto state = [] {
        return ::boost::stacktrace::detail::construct_state(::boost::stacktrace::detail::program_location {});
    };
    auto* here = state();
    void* there = nullptr;
    std::thread worker { [&] { there = state(); } };
    worker.join();
    ASSERT_NE(here, nullptr);
    EXPECT_EQ(here, there);
}
#endif

} // namespace takatori::util
