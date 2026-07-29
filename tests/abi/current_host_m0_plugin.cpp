#include <aibc/aibc.h>
#include <aibc/aibc_plugin.h>

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <dlfcn.h>
#include <unistd.h>
#endif

namespace {

using Query = const aibc_decoder_plugin_v1*(AIBC_CALL*)(std::uint32_t);

bool query_negotiation(const std::filesystem::path& path) {
#if defined(_WIN32)
    const auto module = LoadLibraryExW(
        path.c_str(), nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (module == nullptr) {
        return false;
    }
    const auto address = GetProcAddress(module, "aibc_plugin_query");
    Query query = nullptr;
    static_assert(sizeof(query) == sizeof(address));
    std::memcpy(&query, &address, sizeof(query));
#else
    auto* module = dlopen(path.c_str(), RTLD_NOW | RTLD_LOCAL);
    if (module == nullptr) {
        return false;
    }
    auto query = reinterpret_cast<Query>(dlsym(module, "aibc_plugin_query"));
#endif
    const auto* table = query == nullptr ? nullptr : query(AIBC_DECODER_PLUGIN_ABI_V1);
    const bool valid = table != nullptr && table->abi_version == AIBC_DECODER_PLUGIN_ABI_V1 &&
                       table->struct_size >= AIBC_DECODER_PLUGIN_V1_MIN_SIZE &&
                       query(AIBC_DECODER_PLUGIN_ABI_V1 + 1u) == nullptr;
#if defined(_WIN32)
    FreeLibrary(module);
#else
    dlclose(module);
#endif
    return valid;
}

bool set_lifecycle_path(const std::filesystem::path& path) {
#if defined(_WIN32)
    return _putenv_s("AIBC_M0_TEST_LIFECYCLE_LOG", path.string().c_str()) == 0;
#else
    return setenv("AIBC_M0_TEST_LIFECYCLE_LOG", path.string().c_str(), 1) == 0;
#endif
}

void clear_lifecycle_path() {
#if defined(_WIN32)
    (void)_putenv_s("AIBC_M0_TEST_LIFECYCLE_LOG", "");
#else
    (void)unsetenv("AIBC_M0_TEST_LIFECYCLE_LOG");
#endif
}

bool equal_view(aibc_v1_string_view view, const char* expected) {
    const auto size = std::strlen(expected);
    return view.size == size && view.data != nullptr && std::memcmp(view.data, expected, size) == 0;
}

bool run_current_host(const std::filesystem::path& path) {
    const std::string path_string = path.string();
    const aibc_v1_string_view plugin_path{path_string.data(), path_string.size()};
    const aibc_v1_runtime_options options{sizeof(options), 0, &plugin_path, 1};
    aibc_v1_runtime* runtime = nullptr;
    aibc_v1_scanner* scanner = nullptr;
    aibc_v1_result_set* results = nullptr;

    if (aibc_v1_runtime_create(&options, &runtime) != AIBC_STATUS_OK || runtime == nullptr) {
        return false;
    }
    std::size_t capability_count = 0;
    aibc_v1_capability capability{};
    capability.struct_size = sizeof(capability);
    if (aibc_v1_runtime_get_capability_count(runtime, &capability_count) != AIBC_STATUS_OK ||
        capability_count != 1 ||
        aibc_v1_runtime_get_capability(runtime, 0, &capability) != AIBC_STATUS_OK ||
        !equal_view(capability.decoder_id, "org.aibc.test.m0-no-symbol") ||
        capability.thread_model != AIBC_THREAD_MODEL_REENTRANT ||
        capability.pixel_format_count != 1 || capability.pixel_formats == nullptr ||
        capability.pixel_formats[0] != AIBC_PIXEL_FORMAT_GRAY8 || capability.symbology_count != 0 ||
        capability.flags != 0) {
        aibc_v1_runtime_release(runtime);
        return false;
    }
    if (aibc_v1_scanner_create(runtime, &scanner) != AIBC_STATUS_OK || scanner == nullptr) {
        aibc_v1_runtime_release(runtime);
        return false;
    }
    aibc_v1_runtime_release(runtime);
    runtime = nullptr;

    const std::uint8_t pixel = 0;
    const aibc_v1_image_plane plane{sizeof(plane), &pixel, 1, 1};
    const aibc_v1_image_view image{sizeof(image), 1, 1, AIBC_PIXEL_FORMAT_GRAY8, 0, &plane, 1};
    const auto decode_status = aibc_v1_scanner_decode(scanner, &image, nullptr, nullptr, &results);
    if (decode_status != AIBC_STATUS_NO_SYMBOL || results == nullptr) {
        aibc_v1_result_set_release(results);
        aibc_v1_scanner_release(scanner);
        return false;
    }
    std::size_t result_count = 1;
    const bool valid =
        aibc_v1_result_set_size(results, &result_count) == AIBC_STATUS_OK && result_count == 0;
    aibc_v1_result_set_release(results);
    if (!valid) {
        aibc_v1_scanner_release(scanner);
        return false;
    }

    aibc_v1_image_view rotated = image;
    rotated.orientation_degrees = AIBC_ORIENTATION_90;
    results = nullptr;
    if (aibc_v1_scanner_decode(scanner, &rotated, nullptr, nullptr, &results) !=
            AIBC_STATUS_NO_SYMBOL ||
        results == nullptr) {
        aibc_v1_result_set_release(results);
        aibc_v1_scanner_release(scanner);
        return false;
    }
    result_count = 1;
    const bool skipped =
        aibc_v1_result_set_size(results, &result_count) == AIBC_STATUS_OK && result_count == 0;
    aibc_v1_result_set_release(results);
    aibc_v1_scanner_release(scanner);
    return skipped;
}

} // namespace

int main(int argc, char** argv) {
    if (argc != 2) {
        return 1;
    }
    const std::filesystem::path plugin_path(argv[1]);
    if (!plugin_path.is_absolute() || !query_negotiation(plugin_path)) {
        return 2;
    }
#if defined(_WIN32)
    const auto process_id = static_cast<unsigned long long>(GetCurrentProcessId());
#else
    const auto process_id = static_cast<unsigned long long>(getpid());
#endif
    const auto lifecycle_log = std::filesystem::temp_directory_path() /
                               ("aibc-m0-plugin-events-" + std::to_string(process_id) + ".log");
    std::error_code remove_error;
    std::filesystem::remove(lifecycle_log, remove_error);
    if (!set_lifecycle_path(lifecycle_log)) {
        return 3;
    }
    const bool host_valid = run_current_host(plugin_path);
    clear_lifecycle_path();

    std::ifstream event_stream(lifecycle_log, std::ios::binary);
    const std::string events((std::istreambuf_iterator<char>(event_stream)),
                             std::istreambuf_iterator<char>());
    std::filesystem::remove(lifecycle_log, remove_error);
    if (!host_valid) {
        return 4;
    }
    for (const char event : {'Q', 'G', 'C', 'F', 'S', 'X', 'D'}) {
        if (std::count(events.begin(), events.end(), event) != 1) {
            return 5;
        }
    }
    return events.size() == 7 ? 0 : 6;
}
