#include <aibc/aibc.hpp>

#include <cstdint>
#include <cstring>
#include <type_traits>
#include <utility>

static_assert(!std::is_copy_constructible_v<aibc::Runtime>);
static_assert(!std::is_copy_assignable_v<aibc::Runtime>);
static_assert(std::is_nothrow_move_constructible_v<aibc::Runtime>);
static_assert(std::is_nothrow_move_assignable_v<aibc::Runtime>);
static_assert(!std::is_copy_constructible_v<aibc::Scanner>);
static_assert(std::is_nothrow_move_constructible_v<aibc::Scanner>);
static_assert(!std::is_copy_constructible_v<aibc::ResultSet>);
static_assert(std::is_nothrow_move_constructible_v<aibc::ResultSet>);
static_assert(noexcept(aibc::Runtime::create(std::declval<aibc::Runtime&>(), nullptr)));
static_assert(noexcept(aibc::Scanner::create(std::declval<aibc::Runtime&>(),
                                             std::declval<aibc::Scanner&>())));
static_assert(noexcept(
    std::declval<aibc::Scanner&>().decode(std::declval<const aibc_v1_image_view&>(),
                                          std::declval<aibc::ResultSet&>(), nullptr, nullptr)));

int main(int argc, char** argv) {
    if (argc != 2) {
        return 1;
    }

    const aibc_v1_string_view plugin_path{argv[1], std::strlen(argv[1])};
    const aibc_v1_runtime_options options{sizeof(options), 0, &plugin_path, 1};
    aibc::Runtime runtime;
    if (aibc::Runtime::create(runtime, &options) != AIBC_STATUS_OK) {
        return 2;
    }

    aibc::Scanner scanner;
    if (aibc::Scanner::create(runtime, scanner) != AIBC_STATUS_OK) {
        return 3;
    }

    aibc::Runtime moved_runtime(std::move(runtime));
    if (runtime.native_handle() != nullptr || moved_runtime.native_handle() == nullptr) {
        return 4;
    }
    moved_runtime.reset();

    aibc::Scanner moved_scanner(std::move(scanner));
    if (scanner.native_handle() != nullptr || moved_scanner.native_handle() == nullptr) {
        return 5;
    }

    const std::uint8_t pixel = 0;
    const aibc_v1_image_plane plane{sizeof(plane), &pixel, 1, 1};
    const aibc_v1_image_view image{sizeof(image), 1, 1, AIBC_PIXEL_FORMAT_GRAY8, 0, &plane, 1};
    const aibc_v1_scan_options scan_options{sizeof(scan_options), 0, 1, 0};
    aibc::ResultSet results;
    if (moved_scanner.decode(image, results, &scan_options) != AIBC_STATUS_NO_SYMBOL ||
        results.native_handle() == nullptr) {
        return 6;
    }
    moved_scanner.reset();

    aibc::ResultSet moved_results(std::move(results));
    if (results.native_handle() != nullptr || moved_results.native_handle() == nullptr) {
        return 7;
    }
    std::size_t result_count = 1;
    if (aibc_v1_result_set_size(moved_results.native_handle(), &result_count) != AIBC_STATUS_OK ||
        result_count != 0) {
        return 8;
    }
    return 0;
}
