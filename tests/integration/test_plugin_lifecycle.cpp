#include <aibc/aibc.h>
#include <aibc/aibc_plugin.h>

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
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
        std::cerr << "LoadLibraryExW failed: " << GetLastError() << '\n';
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
    if (!valid) {
        std::cerr << "query negotiation failed: query=" << (query != nullptr)
                  << " table=" << (table != nullptr);
        if (table != nullptr) {
            std::cerr << " abi=" << table->abi_version << " size=" << table->struct_size;
        }
        std::cerr << '\n';
    }
#if defined(_WIN32)
    FreeLibrary(module);
#else
    dlclose(module);
#endif
    return valid;
}

} // namespace

int main(int argc, char** argv) {
    if (argc != 2 || !std::filesystem::path(argv[1]).is_absolute()) {
        return 1;
    }
    if (!query_negotiation(argv[1])) {
        return 2;
    }
#if defined(_WIN32)
    const auto process_id = static_cast<unsigned long long>(GetCurrentProcessId());
#else
    const auto process_id = static_cast<unsigned long long>(getpid());
#endif
    const auto lifecycle_log =
        std::filesystem::temp_directory_path() /
        ("aibc-plugin-lifecycle-events-" + std::to_string(process_id) + ".log");
    std::error_code remove_error;
    std::filesystem::remove(lifecycle_log, remove_error);
#if defined(_WIN32)
    if (_putenv_s("AIBC_TEST_LIFECYCLE_LOG", lifecycle_log.string().c_str()) != 0) {
        return 2;
    }
#else
    if (setenv("AIBC_TEST_LIFECYCLE_LOG", lifecycle_log.string().c_str(), 1) != 0) {
        return 2;
    }
#endif
    const std::string plugin_path = argv[1];
    const aibc_v1_string_view path{plugin_path.data(), plugin_path.size()};
    const aibc_v1_runtime_options options{sizeof(options), 0, &path, 1};
    aibc_v1_runtime* runtime = nullptr;
    const auto runtime_status = aibc_v1_runtime_create(&options, &runtime);
    if (runtime_status != AIBC_STATUS_OK || runtime == nullptr) {
        char error[512]{};
        std::size_t required = 0;
        (void)aibc_v1_get_last_error(error, sizeof(error), &required);
        std::cerr << "runtime creation failed: status=" << runtime_status << " error=" << error
                  << '\n';
        return 2;
    }
    std::size_t count = 0;
    if (aibc_v1_runtime_get_capability_count(runtime, &count) != AIBC_STATUS_OK || count != 1) {
        return 3;
    }
    aibc_v1_capability capability{};
    capability.struct_size = sizeof(capability);
    if (aibc_v1_runtime_get_capability(runtime, 0, &capability) != AIBC_STATUS_OK ||
        capability.thread_model != AIBC_THREAD_MODEL_REENTRANT ||
        capability.pixel_format_count != 1 || capability.symbology_count != 0) {
        return 4;
    }
    aibc_v1_capability repeated_capability{};
    repeated_capability.struct_size = sizeof(repeated_capability);
    if (aibc_v1_runtime_get_capability(runtime, 0, &repeated_capability) != AIBC_STATUS_OK ||
        capability.decoder_id.data != repeated_capability.decoder_id.data ||
        capability.pixel_formats != repeated_capability.pixel_formats) {
        return 5;
    }
    aibc_v1_scanner* scanner = nullptr;
    if (aibc_v1_scanner_create(runtime, &scanner) != AIBC_STATUS_OK) {
        return 6;
    }
    aibc_v1_runtime_release(runtime);
    const std::uint8_t pixel = 0;
    const aibc_v1_image_plane plane{sizeof(plane), &pixel, 1, 1};
    const aibc_v1_image_view image{sizeof(image), 1, 1, AIBC_PIXEL_FORMAT_GRAY8, 0, &plane, 1};
    aibc_v1_result_set* results = nullptr;
    if (aibc_v1_scanner_decode(scanner, &image, nullptr, nullptr, &results) !=
            AIBC_STATUS_NO_SYMBOL ||
        results == nullptr) {
        return 6;
    }
    aibc_v1_scanner_release(scanner);
    std::size_t result_count = 1;
    if (aibc_v1_result_set_size(results, &result_count) != AIBC_STATUS_OK || result_count != 0) {
        aibc_v1_result_set_release(results);
        return 7;
    }
    aibc_v1_result_set_release(results);
    for (int iteration = 0; iteration < 3; ++iteration) {
        aibc_v1_runtime* repeated = nullptr;
        if (aibc_v1_runtime_create(&options, &repeated) != AIBC_STATUS_OK || repeated == nullptr) {
            return 8;
        }
        aibc_v1_runtime_release(repeated);
    }
    std::ifstream events_stream(lifecycle_log, std::ios::binary);
    const std::string events((std::istreambuf_iterator<char>(events_stream)),
                             std::istreambuf_iterator<char>());
#if defined(_WIN32)
    (void)_putenv_s("AIBC_TEST_LIFECYCLE_LOG", "");
#else
    (void)unsetenv("AIBC_TEST_LIFECYCLE_LOG");
#endif
    std::filesystem::remove(lifecycle_log, remove_error);
    for (const char event : {'Q', 'G', 'C', 'F', 'S', 'D'}) {
        if (std::count(events.begin(), events.end(), event) != 4) {
            return 9;
        }
    }
    if (std::count(events.begin(), events.end(), 'X') != 1) {
        return 10;
    }
    return 0;
}
