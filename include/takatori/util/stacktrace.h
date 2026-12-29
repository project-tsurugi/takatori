#pragma once

// FIXME: move to common core module

#if defined(BOOST_STACKTRACE_USE_BACKTRACE) \
        && !defined(BOOST_STACKTRACE_BACKTRACE_INCLUDE_FILE) \
        && !__has_include(<backtrace.h>)

// NOTE: clang-tidy cannot detect <backtrace.h>
#undef BOOST_STACKTRACE_USE_BACKTRACE

#endif

#include <ostream>
#include <string>

// NOTE: stacktrace.hpp of older Boost (e.g. 1.74) does not include the definitions in frame.hpp
#include <boost/stacktrace/frame.hpp>
#include <boost/stacktrace/stacktrace.hpp>

namespace takatori::util {

/**
 * @brief a captured stacktrace.
 * @details Converting stacktraces into strings loads the debug information of the code which appears in them.
 *      This class converts them one at a time in the process,
 *      because the loaded information is duplicated and leaked if threads load it at the same time.
 */
class stacktrace {
public:
    /**
     * @brief creates a new empty instance.
     */
    stacktrace() = default;

    /**
     * @brief creates a new instance.
     * @param native the captured stacktrace
     */
    explicit stacktrace(::boost::stacktrace::stacktrace native) noexcept;

    /**
     * @brief returns the captured stacktrace.
     * @return the captured stacktrace
     * @note Do not write the returned object into output streams directly:
     *      it is converted without waiting for the conversions in the other threads.
     *      Use to_string() or operator<<() of this class instead.
     */
    [[nodiscard]] ::boost::stacktrace::stacktrace const& native() const noexcept;

    /**
     * @brief returns whether or not this is empty.
     * @return true if this is empty
     */
    [[nodiscard]] bool empty() const noexcept;

    /**
     * @brief returns a human readable string of this stacktrace.
     * @details This can be called from any thread.
     *      Only one thread converts a stacktrace at a time, and the others wait for it.
     *      It may take long (e.g. hundreds of milliseconds) to load the debug information of the code
     *      which has not appeared in stacktraces yet.
     * @return the string
     * @return empty string if this is empty
     * @warning This is not async-signal-safe: do not call this (or operator<<()) from signal handlers.
     */
    [[nodiscard]] std::string to_string() const;

private:
    // NOTE: { 0, 0 } (skip 0, max depth 0) makes it empty; `{}` would capture the current stack
    ::boost::stacktrace::stacktrace native_ { 0, 0 };
};

/**
 * @brief appends a human readable string of the given stacktrace into the output stream.
 * @details This writes the result of stacktrace::to_string().
 * @param out the output stream
 * @param value the target stacktrace
 * @return the output stream
 * @warning This is not async-signal-safe: do not call this from signal handlers.
 */
std::ostream& operator<<(std::ostream& out, stacktrace const& value);

/**
 * @brief captures the current stacktrace.
 * @return the captured stacktrace
 */
[[nodiscard]] stacktrace current_stacktrace();

} // namespace takatori::util
