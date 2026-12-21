#pragma once

#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <stdexcept>
#include <type_traits>
#include <utility>

/*
 * stack guard: turns stack exhaustion in deep recursion into an exception.
 *
 * run_with_stack_guard() invokes a function on a guarded stack, and check_stack_guard() throws stack_guard_error
 * if the remaining guarded stack is less than the margin.
 * Recursive functions call check_stack_guard() at the top of each level.
 *
 * If takatori is built without the stack guard (ENABLE_STACK_GUARD=OFF, or Boost is older than 1.67),
 * run_with_stack_guard() just invokes the function on the current stack, is_stack_guard_active() always returns false,
 * and check_stack_guard() does nothing.
 */

namespace takatori::util {

/**
 * @brief an exception which represents the remaining guarded stack is less than the margin.
 * @see check_stack_guard()
 */
class stack_guard_error : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

/**
 * @brief the default size of isolated stack, in bytes.
 * @details This is the same as the default stack size of threads on Linux (8 MiB),
 *      and is enough for processing typical SQL statements.
 *      If a deeper recursion exhausts it, the stack guard reports an error instead of crashing,
 *      as long as the recursion calls check_stack_guard().
 */
constexpr std::size_t stack_guard_default_size = 8UL * 1024UL * 1024UL;

/**
 * @brief the default margin of isolated stack, in bytes.
 * @details check_stack_guard() throws stack_guard_error if the remaining stack is less than this.
 *      The margin must be large enough for the code which runs after the last check,
 *      including unwinding the stack.
 */
constexpr std::size_t stack_guard_default_margin = 256UL * 1024UL;

/// @cond IMPL_DEFS
namespace impl {

/**
 * @brief validates the arguments of run_with_stack_guard().
 * @param stack_size the stack size
 * @param margin the margin
 * @throws std::invalid_argument if margin is too small, stack_size is not greater than margin,
 *      or stack_size is too large
 */
void validate_stack_guard_arguments(std::size_t stack_size, std::size_t margin);

/**
 * @brief invokes the entry on a newly allocated isolated stack.
 * @param stack_size the usable stack size in bytes, must be already validated
 * @param margin the margin in bytes
 * @param entry the function to invoke
 * @param context the argument of the entry
 * @throws std::bad_alloc if failed to allocate the isolated stack
 * @throws any exception thrown from the entry (rethrown on the caller's stack)
 */
void run_with_stack_guard(std::size_t stack_size, std::size_t margin, void (*entry)(void*), void* context);

} // namespace impl
/// @endcond

/**
 * @brief returns whether or not the stack guard is active on the current thread.
 * @details The stack guard is active while the current thread is running on a guarded stack,
 *      that is, inside run_with_stack_guard().
 *      This always returns false if takatori is built without the stack guard.
 * @return true if the stack guard is active
 * @return false otherwise
 */
[[nodiscard]] bool is_stack_guard_active() noexcept;

/**
 * @brief throws stack_guard_error if the remaining guarded stack is less than the margin.
 * @details This does nothing if the stack guard is not active on the current thread.
 *      As this may throw, do not call this from destructors or other noexcept functions.
 * @throws stack_guard_error if the remaining stack is less than the margin
 * @see is_stack_guard_active()
 * @see run_with_stack_guard()
 */
void check_stack_guard();

/**
 * @brief invokes the function on an isolated stack, and returns its result.
 * @details
 *      If the stack guard is not active on the current thread, this allocates a fresh isolated stack
 *      of stack_size bytes, invokes the function on it, and releases the stack before returning.
 *      Semantically, this is just a function call: the function runs to completion on the current OS thread
 *      before this returns, without yielding, and shares thread_local variables with the caller.
 *      For debuggers and profilers (gdb, perf, ...), the isolated stack looks like a stackful coroutine:
 *      call stacks taken inside it end at the entry of the isolated stack, and do not include the frames
 *      of the caller.
 *
 *      If the stack guard is already active on the current thread (see is_stack_guard_active()),
 *      this does not allocate another stack: it just invokes the function on the current stack,
 *      and the function can use only the rest of that stack.
 *      In that case, stack_size and margin are validated but not used.
 *      Therefore, the outermost caller decides the stack size and the margin for everything
 *      which runs inside it.
 *
 *      While the function runs, check_stack_guard() throws stack_guard_error
 *      if the remaining stack is less than the margin.
 *      It protects only the code which calls check_stack_guard(): stack_size must be large enough
 *      for everything which runs in the function, including the code which does not call it.
 *
 *      The function is invoked as an lvalue. It must return void or a move constructible object type.
 *      The result is destroyed by the caller, outside of the isolated stack.
 *      Exceptions thrown from the function are rethrown on the caller's stack, after leaving the isolated stack.
 * @tparam F the function type
 * @param function the function to invoke
 * @param stack_size the usable size of the isolated stack in bytes.
 *      This is not used if the stack guard is already active.
 * @param margin the size in bytes which check_stack_guard() keeps unused at the end of the stack.
 *      It must be at least 64 KiB.
 *      This is not used if the stack guard is already active: the margin of the outermost call is used.
 * @return the result of the function
 * @throws std::invalid_argument if margin is less than 64 KiB, stack_size is not greater than margin,
 *      or stack_size is greater than 2 GiB
 * @throws std::bad_alloc if failed to allocate the isolated stack
 *      (never thrown if the stack guard is already active)
 * @throws stack_guard_error if the function exhausted the stack, and did not handle it
 * @throws any exception thrown from the function
 * @see is_stack_guard_active()
 * @see check_stack_guard()
 */
template<class F>
std::invoke_result_t<F&> run_with_stack_guard(
        F&& function,
        std::size_t stack_size = stack_guard_default_size,
        std::size_t margin = stack_guard_default_margin) {
    using result_type = std::invoke_result_t<F&>;
    static_assert(
            std::is_void_v<result_type> || (std::is_object_v<result_type> && std::is_move_constructible_v<result_type>),
            "the function must return void or a move constructible object");
    using function_type = std::remove_reference_t<F>;
    impl::validate_stack_guard_arguments(stack_size, margin);
    if (is_stack_guard_active()) {
        return std::invoke(function);
    }
    if constexpr (std::is_void_v<result_type>) {
        struct context_type {
            function_type* function;
        };
        context_type context { std::addressof(function) };
        impl::run_with_stack_guard(
                stack_size,
                margin,
                [](void* context) {
                    std::invoke(*static_cast<context_type*>(context)->function);
                },
                std::addressof(context));
    } else {
        struct context_type {
            function_type* function;
            std::optional<result_type>* result;
        };
        std::optional<result_type> result {};
        context_type context { std::addressof(function), std::addressof(result) };
        impl::run_with_stack_guard(
                stack_size,
                margin,
                [](void* context) {
                    auto* c = static_cast<context_type*>(context);
                    c->result->emplace(std::invoke(*c->function));
                },
                std::addressof(context));
        return std::move(*result); // NOLINT(bugprone-unchecked-optional-access)
    }
}

} // namespace takatori::util
