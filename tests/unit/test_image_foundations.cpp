#include "core/checked_math.hpp"
#include "core/image_foundations.hpp"
#include "core/internal.hpp"
#include "core/workspace.hpp"

#include <aibc/aibc.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <thread>
#include <type_traits>
#include <utility>

namespace {

using aibc::internal::BoundedWorkspace;
using aibc::internal::ImageRegion;
using aibc::internal::NormalizedImage;

static_assert(!std::is_copy_constructible_v<BoundedWorkspace>);
static_assert(!std::is_copy_assignable_v<BoundedWorkspace>);
static_assert(std::is_nothrow_move_constructible_v<BoundedWorkspace>);
static_assert(std::is_nothrow_move_assignable_v<BoundedWorkspace>);
static_assert(!std::is_copy_constructible_v<NormalizedImage>);

std::unique_ptr<std::byte[]> fail_workspace_allocation(std::size_t) noexcept {
    return {};
}

bool check_math() {
    std::size_t result = 0;
    if (!aibc::internal::checked_add(1, 2, result) || result != 3 ||
        aibc::internal::checked_add(std::numeric_limits<std::size_t>::max(), 1, result)) {
        return false;
    }
    if (!aibc::internal::checked_mul(3, 7, result) || result != 21 ||
        aibc::internal::checked_mul(std::numeric_limits<std::size_t>::max(), 2, result)) {
        return false;
    }
    return aibc::internal::checked_align_up(17, 16, result) && result == 32 &&
           !aibc::internal::checked_align_up(17, 3, result) &&
           !aibc::internal::checked_align_up(std::numeric_limits<std::size_t>::max(), 2, result);
}

bool check_normalization() {
    std::array<std::uint8_t, 24> pixels{};
    for (std::size_t index = 0; index < pixels.size(); ++index) {
        pixels[index] = static_cast<std::uint8_t>(index);
    }
    const auto original = pixels;

    aibc_v1_image_plane plane{sizeof(plane), pixels.data(), pixels.size(), 8};
    aibc_v1_image_view image{sizeof(image), 4, 3, AIBC_PIXEL_FORMAT_GRAY8, 0, &plane, 1};
    NormalizedImage normalized;
    if (aibc::internal::normalize_gray8_image(&image, nullptr, normalized) != AIBC_STATUS_OK ||
        normalized.view().planes != &normalized.plane() || normalized.view().width != 4 ||
        normalized.view().height != 3 || normalized.view().plane_count != 1 ||
        normalized.plane().data != pixels.data() || normalized.plane().data_size != 20 ||
        normalized.plane().row_stride != 8) {
        return false;
    }

    const ImageRegion region{2, 1, 2, 2, 0};
    constexpr std::array<std::uint32_t, 4> orientations{0, 90, 180, 270};
    for (const auto orientation : orientations) {
        image.orientation_degrees = orientation;
        if (aibc::internal::normalize_gray8_image(&image, &region, normalized) != AIBC_STATUS_OK ||
            normalized.view().width != 2 || normalized.view().height != 2 ||
            normalized.view().orientation_degrees != orientation ||
            normalized.plane().data != pixels.data() + 10 || normalized.plane().data_size != 10 ||
            normalized.plane().row_stride != 8) {
            return false;
        }
    }

    const ImageRegion last_pixel{3, 2, 1, 1, 0};
    image.orientation_degrees = 0;
    if (aibc::internal::normalize_gray8_image(&image, &last_pixel, normalized) != AIBC_STATUS_OK ||
        normalized.plane().data != pixels.data() + 19 || normalized.plane().data_size != 1 ||
        pixels != original) {
        return false;
    }

    ImageRegion invalid{0, 0, 0, 1, 0};
    if (aibc::internal::normalize_gray8_image(&image, &invalid, normalized) !=
        AIBC_STATUS_INVALID_ARGUMENT) {
        return false;
    }
    invalid = ImageRegion{0, 0, 1, 1, 1};
    if (aibc::internal::normalize_gray8_image(&image, &invalid, normalized) !=
        AIBC_STATUS_INVALID_ARGUMENT) {
        return false;
    }
    invalid = ImageRegion{4, 0, 1, 1, 0};
    if (aibc::internal::normalize_gray8_image(&image, &invalid, normalized) !=
        AIBC_STATUS_INVALID_ARGUMENT) {
        return false;
    }
    invalid = ImageRegion{std::numeric_limits<std::uint32_t>::max(), 0, 2, 1, 0};
    if (aibc::internal::normalize_gray8_image(&image, &invalid, normalized) !=
        AIBC_STATUS_LIMIT_EXCEEDED) {
        return false;
    }
    invalid = ImageRegion{0, std::numeric_limits<std::uint32_t>::max(), 1, 2, 0};
    if (aibc::internal::normalize_gray8_image(&image, &invalid, normalized) !=
        AIBC_STATUS_LIMIT_EXCEEDED) {
        return false;
    }

    image.orientation_degrees = 45;
    if (aibc::internal::normalize_gray8_image(&image, nullptr, normalized) !=
        AIBC_STATUS_INVALID_ARGUMENT) {
        return false;
    }
    image.orientation_degrees = 0;
    image.height = 0;
    if (aibc::internal::normalize_gray8_image(&image, nullptr, normalized) !=
        AIBC_STATUS_LIMIT_EXCEEDED) {
        return false;
    }
    image.height = 3;
    image.plane_count = 0;
    if (aibc::internal::normalize_gray8_image(&image, nullptr, normalized) !=
        AIBC_STATUS_INVALID_ARGUMENT) {
        return false;
    }
    image.plane_count = 2;
    if (aibc::internal::normalize_gray8_image(&image, nullptr, normalized) !=
        AIBC_STATUS_INVALID_ARGUMENT) {
        return false;
    }
    image.plane_count = 1;
    image.planes = nullptr;
    if (aibc::internal::normalize_gray8_image(&image, nullptr, normalized) !=
        AIBC_STATUS_INVALID_ARGUMENT) {
        return false;
    }
    image.planes = &plane;
    plane.data = nullptr;
    if (aibc::internal::normalize_gray8_image(&image, nullptr, normalized) !=
        AIBC_STATUS_INVALID_ARGUMENT) {
        return false;
    }
    plane.data = pixels.data();
    plane.data_size = 19;
    if (aibc::internal::normalize_gray8_image(&image, nullptr, normalized) !=
        AIBC_STATUS_INVALID_ARGUMENT) {
        return false;
    }
    plane.data_size = aibc::internal::kMaxImageBytes + 1;
    if (aibc::internal::normalize_gray8_image(&image, nullptr, normalized) !=
        AIBC_STATUS_LIMIT_EXCEEDED) {
        return false;
    }
    plane.data_size = pixels.size();
    plane.row_stride = std::numeric_limits<std::size_t>::max();
    if (aibc::internal::normalize_gray8_image(&image, nullptr, normalized) !=
        AIBC_STATUS_LIMIT_EXCEEDED) {
        return false;
    }
    plane.row_stride = 8;
    image.width = aibc::internal::kMaxDimension + 1;
    if (aibc::internal::normalize_gray8_image(&image, nullptr, normalized) !=
        AIBC_STATUS_LIMIT_EXCEEDED) {
        return false;
    }
    image.width = 4;
    image.pixel_format = 99;
    if (aibc::internal::normalize_gray8_image(&image, nullptr, normalized) !=
        AIBC_STATUS_UNSUPPORTED_FORMAT) {
        return false;
    }
    image.pixel_format = AIBC_PIXEL_FORMAT_GRAY8;
    image.struct_size = 0;
    if (aibc::internal::normalize_gray8_image(&image, nullptr, normalized) !=
        AIBC_STATUS_INVALID_ARGUMENT) {
        return false;
    }
    return aibc::internal::normalize_gray8_image(nullptr, nullptr, normalized) ==
           AIBC_STATUS_INVALID_ARGUMENT;
}

bool check_workspace() {
    BoundedWorkspace workspace;
    if (BoundedWorkspace::create(workspace) != AIBC_STATUS_OK ||
        workspace.capacity() != aibc::internal::kWorkspaceCapacity || workspace.used() != 0) {
        return false;
    }

    BoundedWorkspace failed_workspace;
    if (BoundedWorkspace::create_with_storage_factory(
            failed_workspace, fail_workspace_allocation) != AIBC_STATUS_OUT_OF_MEMORY ||
        failed_workspace.capacity() != 0 ||
        BoundedWorkspace::create_with_storage_factory(failed_workspace, nullptr) !=
            AIBC_STATUS_INVALID_ARGUMENT) {
        return false;
    }

    void* first = nullptr;
    if (workspace.allocate(1, 1, &first) != AIBC_STATUS_OK || first == nullptr) {
        return false;
    }
    const auto saved_mark = workspace.mark();
    void* aligned = nullptr;
    if (workspace.allocate(sizeof(std::max_align_t), alignof(std::max_align_t), &aligned) !=
            AIBC_STATUS_OK ||
        reinterpret_cast<std::uintptr_t>(aligned) % alignof(std::max_align_t) != 0) {
        return false;
    }
    if (workspace.rewind(saved_mark) != AIBC_STATUS_OK) {
        return false;
    }
    void* aligned_again = nullptr;
    if (workspace.allocate(sizeof(std::max_align_t), alignof(std::max_align_t), &aligned_again) !=
            AIBC_STATUS_OK ||
        aligned_again != aligned ||
        workspace.rewind(workspace.used() + 1) != AIBC_STATUS_INVALID_ARGUMENT) {
        return false;
    }

    workspace.reset();
    void* untouched = reinterpret_cast<void*>(1);
    if (workspace.allocate(0, 1, &untouched) != AIBC_STATUS_INVALID_ARGUMENT ||
        untouched != nullptr || workspace.used() != 0) {
        return false;
    }
    if (workspace.allocate(1, 3, &untouched) != AIBC_STATUS_INVALID_ARGUMENT ||
        untouched != nullptr || workspace.used() != 0) {
        return false;
    }
    if (workspace.allocate(1, alignof(std::max_align_t) * 2, &untouched) !=
            AIBC_STATUS_INVALID_ARGUMENT ||
        untouched != nullptr || workspace.used() != 0 ||
        workspace.allocate(1, 1, nullptr) != AIBC_STATUS_INVALID_ARGUMENT) {
        return false;
    }

    void* entire = nullptr;
    if (workspace.allocate(workspace.capacity(), 1, &entire) != AIBC_STATUS_OK ||
        workspace.used() != workspace.capacity()) {
        return false;
    }
    void* excess = reinterpret_cast<void*>(1);
    if (workspace.allocate(1, 1, &excess) != AIBC_STATUS_LIMIT_EXCEEDED || excess != nullptr ||
        workspace.used() != workspace.capacity()) {
        return false;
    }

    BoundedWorkspace moved(std::move(workspace));
    return moved.capacity() == aibc::internal::kWorkspaceCapacity &&
           moved.used() == aibc::internal::kWorkspaceCapacity && workspace.capacity() == 0 &&
           workspace.used() == 0;
}

bool check_workspace_concurrency() {
    constexpr std::size_t thread_count = 8;
    std::array<BoundedWorkspace, thread_count> workspaces;
    std::array<std::uintptr_t, thread_count> addresses{};
    std::atomic_bool ok{true};
    std::array<std::thread, thread_count> threads;
    for (std::size_t index = 0; index < thread_count; ++index) {
        threads[index] = std::thread([&, index]() {
            void* memory = nullptr;
            if (BoundedWorkspace::create(workspaces[index]) != AIBC_STATUS_OK ||
                workspaces[index].allocate(1, 1, &memory) != AIBC_STATUS_OK) {
                ok.store(false, std::memory_order_release);
                return;
            }
            addresses[index] = reinterpret_cast<std::uintptr_t>(memory);
        });
    }
    for (auto& thread : threads) {
        thread.join();
    }
    if (!ok.load(std::memory_order_acquire)) {
        return false;
    }
    std::sort(addresses.begin(), addresses.end());
    return std::adjacent_find(addresses.begin(), addresses.end()) == addresses.end();
}

} // namespace

int main() {
    if (!check_math()) {
        return 1;
    }
    if (!check_normalization()) {
        return 2;
    }
    if (!check_workspace()) {
        return 3;
    }
    if (!check_workspace_concurrency()) {
        return 4;
    }
    return 0;
}
