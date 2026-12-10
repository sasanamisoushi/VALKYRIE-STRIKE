#pragma once

#include <cstddef>
#include <memory>
#include <type_traits>
#include <utility>
#include <vector>

namespace CG2::Engine {

// Non-owning snapshot. Collection ownership cannot be changed through this view.
// Use ObjectView<const T> for queries and ObjectView<T> only for object operations.
template<class T>
class ObjectView {
public:
    ObjectView() = default;
    ObjectView(std::nullptr_t) {}

    template<class Range, class = decltype(std::declval<const Range&>().begin())>
    ObjectView(const Range& objects) {
        auto pointers = std::make_shared<std::vector<T*>>();
        pointers->reserve(objects.size());
        for (const auto& object : objects) {
            if constexpr (std::is_pointer_v<std::decay_t<decltype(object)>>) {
                pointers->push_back(object);
            } else {
                pointers->push_back(object.get());
            }
        }
        pointers_ = std::move(pointers);
    }

    template<class Range>
    ObjectView(const Range* objects) {
        if (objects) *this = ObjectView(*objects);
    }

    auto begin() const { return Pointers().begin(); }
    auto end() const { return Pointers().end(); }
    bool empty() const { return Pointers().empty(); }
    size_t size() const { return Pointers().size(); }
    T* operator[](size_t index) const { return Pointers()[index]; }
    explicit operator bool() const { return pointers_ != nullptr; }

private:
    const std::vector<T*>& Pointers() const {
        static const std::vector<T*> empty;
        return pointers_ ? *pointers_ : empty;
    }
    std::shared_ptr<const std::vector<T*>> pointers_;
};

} // namespace CG2::Engine
