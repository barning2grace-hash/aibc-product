#include <aibc/aibc.hpp>

#include <cstdint>
#include <type_traits>
#include <utility>

static_assert(!std::is_copy_constructible_v<aibc::Runtime>);
static_assert(std::is_move_constructible_v<aibc::Runtime>);
static_assert(!std::is_copy_constructible_v<aibc::Scanner>);
static_assert(std::is_move_constructible_v<aibc::Scanner>);
static_assert(!std::is_copy_constructible_v<aibc::ResultSet>);
static_assert(std::is_move_constructible_v<aibc::ResultSet>);
static_assert(!std::is_copy_constructible_v<aibc::CancelToken>);
static_assert(std::is_move_constructible_v<aibc::CancelToken>);

int main() {
    aibc::Runtime runtime;
    if (aibc::Runtime::create(runtime) != AIBC_STATUS_OK) {
        return 1;
    }
    runtime.reset(runtime.native_handle());
    if (runtime.native_handle() == nullptr) {
        return 2;
    }
    aibc::Runtime moved_runtime(std::move(runtime));
    aibc::Scanner scanner;
    if (aibc::Scanner::create(moved_runtime, scanner) != AIBC_STATUS_OK) {
        return 3;
    }
    scanner.reset(scanner.native_handle());
    moved_runtime.reset();
    const std::uint8_t pixel = 0;
    const aibc_v1_image_plane plane{sizeof(plane), &pixel, 1, 1};
    const aibc_v1_image_view image{sizeof(image),        1,      1, AIBC_PIXEL_FORMAT_GRAY8,
                                   AIBC_ORIENTATION_180, &plane, 1};
    aibc::ResultSet results;
    aibc::ScanOptions options;
    options.max_results(1).region(aibc::Region{0, 0, 1, 1});
    if (scanner.decode(image, results, options) != AIBC_STATUS_NO_SYMBOL) {
        return 4;
    }
    aibc::ResultSet moved_results(std::move(results));
    if (moved_results.native_handle() == nullptr) {
        return 5;
    }
    moved_results.reset(moved_results.native_handle());
    aibc::CancelToken token;
    if (aibc::CancelToken::create(token) != AIBC_STATUS_OK || token.request() != AIBC_STATUS_OK ||
        token.clear() != AIBC_STATUS_OK) {
        return 6;
    }
    token.reset(token.native_handle());
    return 0;
}
