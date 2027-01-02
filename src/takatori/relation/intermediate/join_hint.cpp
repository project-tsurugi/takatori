#include <takatori/relation/intermediate/join_hint.h>

#include <memory>
#include <utility>
#include <variant>

#include <cstdlib>

namespace takatori::relation::intermediate {

join_hint::join_hint(kind_type kind, index_type index) noexcept :
    kind_ { kind },
    index_ { std::move(index) }
{}

join_hint::kind_type join_hint::kind() const noexcept {
    return kind_;
}

join_hint::index_kind_type join_hint::index_kind() const noexcept {
    switch (index_.index()) {
        case 0: return index_kind_type::any;
        case 1: return index_kind_type::primary;
        case 2: return index_kind_type::specified;
        default: std::abort();
    }
}

util::optional_ptr<descriptor::relation const> join_hint::index() const noexcept {
    return util::optional_ptr { std::get_if<descriptor::relation>(std::addressof(index_)) };
}

bool operator==(join_hint const& a, join_hint const& b) noexcept {
    return a.kind() == b.kind()
        && a.index_kind() == b.index_kind()
        && a.index() == b.index();
}

bool operator!=(join_hint const& a, join_hint const& b) noexcept {
    return !(a == b);
}

std::ostream& operator<<(std::ostream& out, join_hint const& value) {
    out << "join_hint("
        << "kind=" << value.kind() << ", "
        << "index_kind=" << value.index_kind();
    if (auto&& index = value.index()) {
        out << ", "
            << "index=" << *index;
    }
    return out << ")";
}

} // namespace takatori::relation::intermediate
