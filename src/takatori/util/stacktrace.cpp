#include <takatori/util/stacktrace.h>

#include <cstddef>
#include <mutex>
#include <utility>

namespace takatori::util {

stacktrace::stacktrace(::boost::stacktrace::stacktrace native) noexcept :
    native_ { std::move(native) }
{}

::boost::stacktrace::stacktrace const& stacktrace::native() const noexcept {
    return native_;
}

bool stacktrace::empty() const noexcept {
    return native_.empty();
}

std::string stacktrace::to_string() const {
    if (native_.empty()) {
        return {};
    }
    // libbacktrace loads the debug information of each part of the code when it first appears in a stacktrace,
    // and if threads load the same part at the same time, it leaks all copies but one
    static std::mutex mutex {};
    std::scoped_lock lock { mutex };
    return ::boost::stacktrace::to_string(native_);
}

std::ostream& operator<<(std::ostream& out, stacktrace const& value) {
    return out << value.to_string();
}

stacktrace current_stacktrace() {
    // skip this function itself
    return stacktrace { ::boost::stacktrace::stacktrace { 1, static_cast<std::size_t>(-1) } };
}

} // namespace takatori::util
