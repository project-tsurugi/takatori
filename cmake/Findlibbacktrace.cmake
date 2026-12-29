# Finds libbacktrace bundled with the compiler (e.g. GCC's libbacktrace.a and backtrace.h).
#
# This only looks into the compiler's implicit link and include directories,
# so that `-lbacktrace` works without any extra search paths, also in downstream projects.
#
# Result variables:
#   libbacktrace_FOUND - whether or not libbacktrace is available
#   libbacktrace_LIBRARY - the library file (for information only: link it by the name `backtrace`)
#   libbacktrace_INCLUDE_DIR - the directory of backtrace.h (for information only)

find_library(libbacktrace_LIBRARY
    NAMES backtrace
    PATHS ${CMAKE_CXX_IMPLICIT_LINK_DIRECTORIES}
    NO_DEFAULT_PATH)
find_path(libbacktrace_INCLUDE_DIR
    NAMES backtrace.h
    PATHS ${CMAKE_CXX_IMPLICIT_INCLUDE_DIRECTORIES}
    NO_DEFAULT_PATH)

include(FindPackageHandleStandardArgs)
find_package_handle_standard_args(libbacktrace DEFAULT_MSG
    libbacktrace_LIBRARY
    libbacktrace_INCLUDE_DIR)

mark_as_advanced(
    libbacktrace_LIBRARY
    libbacktrace_INCLUDE_DIR)
