#include <takatori/util/stack_guard.h>

#include <stdexcept>
#include <string>

#ifdef TAKATORI_ENABLE_STACK_GUARD

#include <cstdlib>
#include <exception>
#include <memory>
#include <utility>

#include <boost/context/fiber.hpp>
#include <boost/context/preallocated.hpp>
#include <boost/context/protected_fixedsize_stack.hpp>
#include <boost/context/stack_traits.hpp>

// AddressSanitizer annotations (fiber switching and unpoisoning), only if its public headers are available.
// The functions are weak references, so that they are called only if the ASan runtime is in the process,
// even if this library itself is not built with ASan.
// Without the headers (e.g. clang without compiler-rt), the compiler cannot build ASan programs,
// so the annotations are just omitted.
#if defined(__has_include)
#if __has_include(<sanitizer/common_interface_defs.h>) && __has_include(<sanitizer/asan_interface.h>)
#include <sanitizer/asan_interface.h>
#include <sanitizer/common_interface_defs.h>
#pragma weak __asan_unpoison_memory_region
#pragma weak __sanitizer_start_switch_fiber
#pragma weak __sanitizer_finish_switch_fiber
#define TAKATORI_STACK_GUARD_ASAN_ANNOTATIONS
#endif
#endif

#endif // TAKATORI_ENABLE_STACK_GUARD

namespace takatori::util {

namespace {

/// @brief the minimum margin, in bytes.
constexpr std::size_t min_margin = 64UL * 1024UL;

/// @brief the maximum stack size, in bytes.
constexpr std::size_t max_stack_size = 2UL * 1024UL * 1024UL * 1024UL;

/**
 * @brief the lowest permitted address of the stack which the current thread is running on,
 *      or nullptr if the stack guard is not active.
 * @details This is the lowest usable address of the guarded stack plus the margin.
 *      The code which switches stacks must update this on every switch.
 */
thread_local char const* stack_guard_limit = nullptr; // NOLINT(cppcoreguidelines-avoid-non-const-global-variables)

#ifdef TAKATORI_ENABLE_STACK_GUARD

namespace ctx = ::boost::context;

/**
 * @brief tells ASan (if present) that we are about to switch to the given stack.
 * @param fake_stack_save where to save the fake stack of the current context, or nullptr if it will never come back
 * @param bottom the lowest address of the destination stack
 * @param size the size of the destination stack
 * @note This is not instrumented by ASan, like stack_entry::operator().
 */
[[gnu::no_sanitize_address]]
void start_switch_stack(
        [[maybe_unused]] void** fake_stack_save,
        [[maybe_unused]] void const* bottom,
        [[maybe_unused]] std::size_t size) noexcept {
#if defined(TAKATORI_STACK_GUARD_ASAN_ANNOTATIONS)
    if (&::__sanitizer_start_switch_fiber != nullptr) {
        ::__sanitizer_start_switch_fiber(fake_stack_save, bottom, size);
    }
#endif
}

/**
 * @brief tells ASan (if present) that we have switched to another stack.
 * @param fake_stack_save the fake stack saved when leaving the current context, or nullptr if it is new
 * @param bottom_old where to store the lowest address of the previous stack, or nullptr
 * @param size_old where to store the size of the previous stack, or nullptr
 * @note This is not instrumented by ASan, like stack_entry::operator().
 */
[[gnu::no_sanitize_address]]
void finish_switch_stack(
        [[maybe_unused]] void* fake_stack_save,
        [[maybe_unused]] void const** bottom_old,
        [[maybe_unused]] std::size_t* size_old) noexcept {
#if defined(TAKATORI_STACK_GUARD_ASAN_ANNOTATIONS)
    if (&::__sanitizer_finish_switch_fiber != nullptr) {
        ::__sanitizer_finish_switch_fiber(fake_stack_save, bottom_old, size_old);
    }
#endif
}

/**
 * @brief clears the ASan poison (if present) on the given stack, after the stack is no longer used.
 * @details The functions that switch away without returning (e.g. the entry frames of the fiber)
 *      never clear the poison of their local variables, and some versions of ASan (e.g. GCC 11)
 *      keep it even after the stack is unmapped.
 *      Then, other memory mapped later at the same address is reported as a stack buffer underflow.
 * @param bottom the lowest address of the stack
 * @param size the size of the stack
 * @note This is not instrumented by ASan, like the other annotation functions.
 */
[[gnu::no_sanitize_address]]
void clear_stack_poison(
        [[maybe_unused]] void const* bottom,
        [[maybe_unused]] std::size_t size) noexcept {
#if defined(TAKATORI_STACK_GUARD_ASAN_ANNOTATIONS)
    if (&::__asan_unpoison_memory_region != nullptr) {
        ::__asan_unpoison_memory_region(bottom, size);
    }
#endif
}

/**
 * @brief the entry of the guarded stack.
 * @details This is not instrumented by ASan: this releases the fake stack of ASan for the guarded stack
 *      before the final switch, and then the local variables on it must not be touched.
 */
class stack_entry {
public:
    stack_entry(void (*entry)(void*), void* context, std::exception_ptr* exception, bool* finished) noexcept :
        entry_ { entry },
        context_ { context },
        exception_ { exception },
        finished_ { finished }
    {}

    [[gnu::no_sanitize_address]]
    ctx::fiber operator()(ctx::fiber&& caller) {
        void const* caller_stack_bottom {};
        std::size_t caller_stack_size {};
        // (2) now on the guarded stack: remember the caller's stack for the switch back
        finish_switch_stack(nullptr, &caller_stack_bottom, &caller_stack_size);
        try {
            entry_(context_);
        } catch (ctx::detail::forced_unwind const&) {
            throw;
        } catch (...) {
            // never let exceptions cross the stack boundary
            *exception_ = std::current_exception();
        }
        *finished_ = true;
        // (3) the final switch back to the caller: nullptr as this stack is never resumed again
        start_switch_stack(nullptr, caller_stack_bottom, caller_stack_size);
        return std::move(caller);
    }

private:
    void (*entry_)(void*);
    void* context_;
    std::exception_ptr* exception_;
    bool* finished_;
};

/**
 * @brief a stack allocator for preallocated stacks: the caller owns the stack.
 */
class borrowed_stack_allocator {
public:
    ctx::stack_context allocate() {
        // never called, as the fiber is created with ctx::preallocated
        std::abort();
    }

    void deallocate(ctx::stack_context&) noexcept {}
};

/**
 * @brief sets the stack limit while the current thread runs on a guarded stack (including errors).
 */
class limit_scope {
public:
    explicit limit_scope(char const* limit) noexcept {
        stack_guard_limit = limit;
    }
    ~limit_scope() {
        stack_guard_limit = nullptr;
    }
    limit_scope(limit_scope const&) = delete;
    limit_scope(limit_scope&&) = delete;
    limit_scope& operator=(limit_scope const&) = delete;
    limit_scope& operator=(limit_scope&&) = delete;
};

/**
 * @brief invokes the entry on the given stack, and does not release the stack.
 * @param stack the stack, whose lowest page is a guard page
 * @param margin the margin in bytes
 * @param entry the function to invoke
 * @param context the argument of the entry
 * @throws any exception thrown from the entry (rethrown on the caller's stack)
 */
void run_on_stack(ctx::stack_context const& stack, std::size_t margin, void (*entry)(void*), void* context) {
    auto page = ctx::stack_traits::page_size();
    auto* bottom = static_cast<char*>(stack.sp) - stack.size;
    std::exception_ptr exception {};
    bool finished = false;
    void* caller_fake_stack {};
    ctx::fiber callee {
            std::allocator_arg,
            ctx::preallocated { stack.sp, stack.size, stack },
            borrowed_stack_allocator {},
            stack_entry { entry, context, &exception, &finished },
    };
    {
        // [bottom, bottom + page) is the guard page
        limit_scope scope { bottom + page + margin };
        // (1) switch to the guarded stack (whole mapping, including the guard page)
        start_switch_stack(&caller_fake_stack, bottom, stack.size);
        std::move(callee).resume();
        // (4) back on the caller's stack
        finish_switch_stack(caller_fake_stack, nullptr, nullptr);
        // (5) the guarded stack is no longer used: it may be released or reused
        clear_stack_poison(bottom, stack.size);
    }
    if (exception) {
        std::rethrow_exception(exception);
    }
    if (!finished) {
        // the stack was unwound by Boost.Context (forced_unwind) before the entry finished: never happens,
        // as the fiber always runs to completion, but the caller must not see a missing result
        throw std::logic_error { "stack guard: the guarded stack was unwound before the function finished" };
    }
}

/**
 * @brief releases the stack at the end of the scope.
 */
class stack_holder {
public:
    explicit stack_holder(std::size_t stack_size) :
        allocator_ { stack_size },
        stack_ { allocator_.allocate() }
    {}
    ~stack_holder() {
        allocator_.deallocate(stack_);
    }
    stack_holder(stack_holder const&) = delete;
    stack_holder(stack_holder&&) = delete;
    stack_holder& operator=(stack_holder const&) = delete;
    stack_holder& operator=(stack_holder&&) = delete;

    [[nodiscard]] ctx::stack_context const& get() const noexcept {
        return stack_;
    }

private:
    ctx::protected_fixedsize_stack allocator_;
    ctx::stack_context stack_;
};

#endif // TAKATORI_ENABLE_STACK_GUARD

} // namespace

namespace impl {

void validate_stack_guard_arguments(std::size_t stack_size, std::size_t margin) {
    if (margin < min_margin || stack_size <= margin || stack_size > max_stack_size) {
        throw std::invalid_argument {
                "stack guard: the margin (" + std::to_string(margin)
                        + ") must be at least " + std::to_string(min_margin)
                        + ", and the stack size (" + std::to_string(stack_size)
                        + ") must be greater than the margin and must not exceed " + std::to_string(max_stack_size) };
    }
}

void run_with_stack_guard(std::size_t stack_size, std::size_t margin, void (*entry)(void*), void* context) {
#ifdef TAKATORI_ENABLE_STACK_GUARD
    auto page = ctx::stack_traits::page_size();
    stack_size = (stack_size + page - 1) / page * page;
    stack_holder stack { stack_size };
    run_on_stack(stack.get(), margin, entry, context);
#else
    // the stack guard is disabled when building takatori: just invoke the function on the current stack
    (void) stack_size;
    (void) margin;
    entry(context);
#endif
}

} // namespace impl

bool is_stack_guard_active() noexcept {
    return stack_guard_limit != nullptr;
}

void check_stack_guard() {
#ifdef TAKATORI_ENABLE_STACK_GUARD
    char const* limit = stack_guard_limit;
    if (limit != nullptr) {
        // NOTE: not the address of a local variable, which may be on the fake stack of ASan
        auto const* current = static_cast<char const*>(__builtin_frame_address(0));
        if (current < limit) {
            // NOTE: don't attach stacktrace here, the stack is nearly exhausted
            throw stack_guard_error { "stack guard: remaining stack is less than the margin" };
        }
    }
#endif
}

} // namespace takatori::util
