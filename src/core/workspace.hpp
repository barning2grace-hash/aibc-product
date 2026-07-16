#ifndef AIBC_WORKSPACE_HPP
#define AIBC_WORKSPACE_HPP

#include <aibc/aibc.h>

#include <cstddef>
#include <memory>

namespace aibc::internal {

inline constexpr std::size_t kWorkspaceCapacity = 1024u * 1024u;

class BoundedWorkspace final {
  public:
    using StorageFactory = std::unique_ptr<std::byte[]> (*)(std::size_t) noexcept;

    BoundedWorkspace() noexcept = default;
    ~BoundedWorkspace() = default;

    BoundedWorkspace(const BoundedWorkspace&) = delete;
    BoundedWorkspace& operator=(const BoundedWorkspace&) = delete;
    BoundedWorkspace(BoundedWorkspace&& other) noexcept;
    BoundedWorkspace& operator=(BoundedWorkspace&& other) noexcept;

    static aibc_v1_status create(BoundedWorkspace& out_workspace) noexcept;
    static aibc_v1_status create_with_storage_factory(BoundedWorkspace& out_workspace,
                                                      StorageFactory storage_factory) noexcept;

    aibc_v1_status allocate(std::size_t size, std::size_t alignment, void** out_memory) noexcept;
    [[nodiscard]] std::size_t mark() const noexcept;
    aibc_v1_status rewind(std::size_t mark) noexcept;
    void reset() noexcept;

    [[nodiscard]] std::size_t capacity() const noexcept;
    [[nodiscard]] std::size_t used() const noexcept;

  private:
    std::unique_ptr<std::byte[]> storage_;
    std::size_t capacity_ = 0;
    std::size_t cursor_ = 0;
};

} // namespace aibc::internal

#endif
