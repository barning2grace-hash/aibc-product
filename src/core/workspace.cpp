#include "workspace.hpp"

#include "checked_math.hpp"

#include <cstddef>
#include <new>
#include <utility>

namespace aibc::internal {

namespace {

std::unique_ptr<std::byte[]> allocate_workspace_storage(std::size_t capacity) noexcept {
    return std::unique_ptr<std::byte[]>(new (std::nothrow) std::byte[capacity]);
}

} // namespace

BoundedWorkspace::BoundedWorkspace(BoundedWorkspace&& other) noexcept
    : storage_(std::move(other.storage_)), capacity_(std::exchange(other.capacity_, 0)),
      cursor_(std::exchange(other.cursor_, 0)) {}

BoundedWorkspace& BoundedWorkspace::operator=(BoundedWorkspace&& other) noexcept {
    if (this != &other) {
        storage_ = std::move(other.storage_);
        capacity_ = std::exchange(other.capacity_, 0);
        cursor_ = std::exchange(other.cursor_, 0);
    }
    return *this;
}

aibc_v1_status BoundedWorkspace::create(BoundedWorkspace& out_workspace) noexcept {
    return create_with_storage_factory(out_workspace, allocate_workspace_storage);
}

aibc_v1_status
BoundedWorkspace::create_with_storage_factory(BoundedWorkspace& out_workspace,
                                              StorageFactory storage_factory) noexcept {
    out_workspace = BoundedWorkspace{};
    if (storage_factory == nullptr) {
        return AIBC_STATUS_INVALID_ARGUMENT;
    }
    auto storage = storage_factory(kWorkspaceCapacity);
    if (storage == nullptr) {
        return AIBC_STATUS_OUT_OF_MEMORY;
    }
    out_workspace.storage_ = std::move(storage);
    out_workspace.capacity_ = kWorkspaceCapacity;
    return AIBC_STATUS_OK;
}

aibc_v1_status BoundedWorkspace::allocate(std::size_t size, std::size_t alignment,
                                          void** out_memory) noexcept {
    if (out_memory == nullptr) {
        return AIBC_STATUS_INVALID_ARGUMENT;
    }
    *out_memory = nullptr;
    if (storage_ == nullptr || size == 0 || alignment == 0 ||
        alignment > alignof(std::max_align_t) || (alignment & (alignment - 1)) != 0) {
        return AIBC_STATUS_INVALID_ARGUMENT;
    }

    std::size_t aligned_cursor = 0;
    std::size_t next_cursor = 0;
    if (!checked_align_up(cursor_, alignment, aligned_cursor) ||
        !checked_add(aligned_cursor, size, next_cursor) || next_cursor > capacity_) {
        return AIBC_STATUS_LIMIT_EXCEEDED;
    }

    *out_memory = storage_.get() + aligned_cursor;
    cursor_ = next_cursor;
    return AIBC_STATUS_OK;
}

std::size_t BoundedWorkspace::mark() const noexcept {
    return cursor_;
}

aibc_v1_status BoundedWorkspace::rewind(std::size_t mark_value) noexcept {
    if (mark_value > cursor_) {
        return AIBC_STATUS_INVALID_ARGUMENT;
    }
    cursor_ = mark_value;
    return AIBC_STATUS_OK;
}

void BoundedWorkspace::reset() noexcept {
    cursor_ = 0;
}

std::size_t BoundedWorkspace::capacity() const noexcept {
    return capacity_;
}

std::size_t BoundedWorkspace::used() const noexcept {
    return cursor_;
}

} // namespace aibc::internal
