#pragma once

#include <type_traits>

#include <cstdlib>

#include "statement.h"
#include "statement_kind.h"

#include "execute.h"
#include "write.h"
#include "create_table.h"
#include "drop_table.h"
#include "create_index.h"
#include "drop_index.h"
#include "drop_partition.h"
#include "rename_table.h"
#include "rename_index.h"
#include "rename_column.h"
#include "truncate_table.h"
#include "grant_table.h"
#include "revoke_table.h"
#include "create_foreign_catalog.h"
#include "drop_foreign_catalog.h"
#include "empty.h"
#include "extension.h"

#include <takatori/util/callback.h>
#include <takatori/util/stack_guard.h>

namespace takatori::statement {

/// @cond IMPL_DEFS
namespace impl {

template<class Callback, class E, class... Args>
inline auto dispatch_statement(Callback&& callback, E&& statement, Args&&... args) {
    ::takatori::util::check_stack_guard();
    switch (statement.kind()) {
        case execute::tag: return util::polymorphic_callback<execute>(std::forward<Callback>(callback), std::forward<E>(statement), std::forward<Args>(args)...);
        case write::tag: return util::polymorphic_callback<write>(std::forward<Callback>(callback), std::forward<E>(statement), std::forward<Args>(args)...);
        case create_table::tag: return util::polymorphic_callback<create_table>(std::forward<Callback>(callback), std::forward<E>(statement), std::forward<Args>(args)...);
        case drop_table::tag: return util::polymorphic_callback<drop_table>(std::forward<Callback>(callback), std::forward<E>(statement), std::forward<Args>(args)...);
        case create_index::tag: return util::polymorphic_callback<create_index>(std::forward<Callback>(callback), std::forward<E>(statement), std::forward<Args>(args)...);
        case drop_index::tag: return util::polymorphic_callback<drop_index>(std::forward<Callback>(callback), std::forward<E>(statement), std::forward<Args>(args)...);
        case drop_partition::tag: return util::polymorphic_callback<drop_partition>(std::forward<Callback>(callback), std::forward<E>(statement), std::forward<Args>(args)...);
        case rename_table::tag: return util::polymorphic_callback<rename_table>(std::forward<Callback>(callback), std::forward<E>(statement), std::forward<Args>(args)...);
        case rename_index::tag: return util::polymorphic_callback<rename_index>(std::forward<Callback>(callback), std::forward<E>(statement), std::forward<Args>(args)...);
        case rename_column::tag: return util::polymorphic_callback<rename_column>(std::forward<Callback>(callback), std::forward<E>(statement), std::forward<Args>(args)...);
        case truncate_table::tag: return util::polymorphic_callback<truncate_table>(std::forward<Callback>(callback), std::forward<E>(statement), std::forward<Args>(args)...);
        case grant_table::tag: return util::polymorphic_callback<grant_table>(std::forward<Callback>(callback), std::forward<E>(statement), std::forward<Args>(args)...);
        case revoke_table::tag: return util::polymorphic_callback<revoke_table>(std::forward<Callback>(callback), std::forward<E>(statement), std::forward<Args>(args)...);
        case create_foreign_catalog::tag: return util::polymorphic_callback<create_foreign_catalog>(std::forward<Callback>(callback), std::forward<E>(statement), std::forward<Args>(args)...);
        case drop_foreign_catalog::tag: return util::polymorphic_callback<drop_foreign_catalog>(std::forward<Callback>(callback), std::forward<E>(statement), std::forward<Args>(args)...);
        case empty::tag: return util::polymorphic_callback<empty>(std::forward<Callback>(callback), std::forward<E>(statement), std::forward<Args>(args)...);
        case extension::tag: return util::polymorphic_callback<extension>(std::forward<Callback>(callback), std::forward<E>(statement), std::forward<Args>(args)...);
        default: break;
    }
    std::abort();
}

} // namespace impl
/// @endcond

/**
 * @brief invoke callback function for individual subclasses of statement.
 * @details If the input object has type of T, this may invoke Callback::operator()(T&, Args...).
 * @attention You must declare all callback functions for individual subclasses,
 * or declare Callback::operator()(statement&, Args...) as "default" callback function.
 * Each return type of callback function must be identical.
 * @tparam Callback the callback object type
 * @tparam Args the callback argument types
 * @param callback the callback object
 * @param object the target statement
 * @param args the callback arguments
 * @return the callback result
 */
template<class Callback, class... Args>
inline auto dispatch(Callback&& callback, statement& object, Args&&... args) {
    return impl::dispatch_statement(std::forward<Callback>(callback), object, std::forward<Args>(args)...);
}

/**
 * @brief invoke callback function for individual subclasses of statement.
 * @details If the input object has type of T, this may invoke Callback::operator()(T const&, Args...).
 * @attention You must declare all callback functions for individual subclasses,
 * or declare Callback::operator()(statement const&, Args...) as "default" callback function.
 * Each return type of callback function must be identical.
 * @tparam Callback the callback object type
 * @tparam Args the callback argument types
 * @param callback the callback object
 * @param object the target statement
 * @param args the callback arguments
 * @return the callback result
 */
template<class Callback, class... Args>
inline auto dispatch(Callback&& callback, statement const& object, Args&&... args) {
    return impl::dispatch_statement(std::forward<Callback>(callback), object, std::forward<Args>(args)...);
}

/**
 * @brief invoke callback function for individual subclasses of statement.
 * @details If the input object has type of T, this may invoke Callback::operator()(T&&, Args...).
 * @attention You must declare all callback functions for individual subclasses,
 * or declare Callback::operator()(statement&&, Args...) as "default" callback function.
 * Each return type of callback function must be identical.
 * @tparam Callback the callback object type
 * @tparam Args the callback argument types
 * @param callback the callback object
 * @param object the target statement
 * @param args the callback arguments
 * @return the callback result
 */
template<class Callback, class... Args>
inline auto dispatch(Callback&& callback, statement&& object, Args&&... args) {
    return impl::dispatch_statement(std::forward<Callback>(callback), std::move(object), std::forward<Args>(args)...);
}

} // namespace takatori::statement
