#include <takatori/util/fail.h>

#include <iostream>
#include <takatori/util/stacktrace.h>

namespace takatori::util {

void fail(std::string_view message) noexcept {
    if (!message.empty()) {
        std::cerr << message << '\n';
    }
    // NOTE: does not use takatori::util::stacktrace, not to wait for the other threads just before aborting
    std::cerr << ::boost::stacktrace::stacktrace {}
              << '\n'
              << std::flush;
    std::abort();
}

} // namespace takatori::util
