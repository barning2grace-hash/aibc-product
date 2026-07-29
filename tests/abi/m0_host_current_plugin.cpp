#include <aibc/aibc_plugin.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <filesystem>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <dlfcn.h>
#endif

namespace {

using Query = const aibc_decoder_plugin_v1*(AIBC_CALL*)(std::uint32_t);

class Module {
  public:
    explicit Module(const std::filesystem::path& path) {
#if defined(_WIN32)
        value_ = LoadLibraryExW(path.c_str(), nullptr,
                                LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
#else
        value_ = dlopen(path.c_str(), RTLD_NOW | RTLD_LOCAL);
#endif
    }
    ~Module() {
#if defined(_WIN32)
        if (value_ != nullptr) {
            FreeLibrary(value_);
        }
#else
        if (value_ != nullptr) {
            dlclose(value_);
        }
#endif
    }
    Module(const Module&) = delete;
    Module& operator=(const Module&) = delete;

    Query query() const noexcept {
#if defined(_WIN32)
        const auto address =
            value_ == nullptr ? nullptr : GetProcAddress(value_, "aibc_plugin_query");
        Query result = nullptr;
        static_assert(sizeof(result) == sizeof(address));
        std::memcpy(&result, &address, sizeof(result));
        return result;
#else
        return value_ == nullptr ? nullptr
                                 : reinterpret_cast<Query>(dlsym(value_, "aibc_plugin_query"));
#endif
    }

  private:
#if defined(_WIN32)
    HMODULE value_ = nullptr;
#else
    void* value_ = nullptr;
#endif
};

struct SinkState {
    std::size_t calls = 0;
};

aibc_v1_status AIBC_CALL sink_begin(void* context) {
    ++static_cast<SinkState*>(context)->calls;
    return AIBC_STATUS_OK;
}
aibc_v1_status AIBC_CALL sink_string(void* context, aibc_v1_string_view) {
    ++static_cast<SinkState*>(context)->calls;
    return AIBC_STATUS_OK;
}
aibc_v1_status AIBC_CALL sink_bytes(void* context, aibc_v1_bytes_view) {
    ++static_cast<SinkState*>(context)->calls;
    return AIBC_STATUS_OK;
}
aibc_v1_status AIBC_CALL sink_text(void* context, aibc_v1_string_view, aibc_v1_string_view) {
    ++static_cast<SinkState*>(context)->calls;
    return AIBC_STATUS_OK;
}
aibc_v1_status AIBC_CALL sink_confidence(void* context, double) {
    ++static_cast<SinkState*>(context)->calls;
    return AIBC_STATUS_OK;
}
aibc_v1_status AIBC_CALL sink_diagnostic(void* context, std::int32_t, aibc_v1_string_view) {
    ++static_cast<SinkState*>(context)->calls;
    return AIBC_STATUS_OK;
}
aibc_v1_status AIBC_CALL sink_end(void* context) {
    ++static_cast<SinkState*>(context)->calls;
    return AIBC_STATUS_OK;
}

bool equal_view(aibc_v1_string_view view, const char* expected) {
    const auto size = std::strlen(expected);
    return view.size == size && view.data != nullptr && std::memcmp(view.data, expected, size) == 0;
}

} // namespace

int main(int argc, char** argv) {
    if (argc != 2 || !std::filesystem::path(argv[1]).is_absolute()) {
        return 1;
    }
    const Module module{std::filesystem::path(argv[1])};
    const auto query = module.query();
    if (query == nullptr || query(AIBC_DECODER_PLUGIN_ABI_V1 + 1u) != nullptr) {
        return 2;
    }
    const auto* offered = query(AIBC_DECODER_PLUGIN_ABI_V1);
    if (offered == nullptr || offered->abi_version != AIBC_DECODER_PLUGIN_ABI_V1 ||
        offered->struct_size < AIBC_DECODER_PLUGIN_V1_MIN_SIZE) {
        return 3;
    }

    aibc_decoder_plugin_v1 table{};
    std::memcpy(&table, offered,
                std::min<std::size_t>(offered->struct_size, sizeof(aibc_decoder_plugin_v1)));
    if (table.get_capability == nullptr || table.create == nullptr || table.destroy == nullptr ||
        table.configure == nullptr || table.decode == nullptr || table.reset == nullptr ||
        table.cancel == nullptr || table.self_test == nullptr) {
        return 4;
    }

    aibc_v1_plugin_capability capability{};
    capability.struct_size = sizeof(capability);
    if (table.get_capability(&capability) != AIBC_STATUS_OK ||
        !equal_view(capability.plugin_id, "org.aibc.mock.no-symbol") ||
        capability.thread_model != AIBC_THREAD_MODEL_REENTRANT ||
        capability.pixel_format_count != 1 || capability.pixel_formats == nullptr ||
        capability.pixel_formats[0] != AIBC_PIXEL_FORMAT_GRAY8 || capability.symbology_count != 0) {
        return 5;
    }

    void* instance = nullptr;
    if (table.create(&instance) != AIBC_STATUS_OK || instance == nullptr) {
        return 6;
    }
    const aibc_v1_string_view empty_configuration{nullptr, 0};
    if (table.configure(instance, empty_configuration) != AIBC_STATUS_OK ||
        table.self_test(instance) != AIBC_STATUS_OK) {
        table.destroy(instance);
        return 7;
    }

    const std::uint8_t pixel = 0;
    const aibc_v1_image_plane plane{sizeof(plane), &pixel, 1, 1};
    const aibc_v1_image_view image{sizeof(image), 1, 1, AIBC_PIXEL_FORMAT_GRAY8, 0, &plane, 1};
    SinkState sink_state{};
    const aibc_v1_result_sink sink{sizeof(sink),    &sink_state, sink_begin,      sink_string,
                                   sink_bytes,      sink_text,   sink_confidence, sink_string,
                                   sink_diagnostic, sink_end};
    const auto status = table.decode(instance, &image, nullptr, &sink);
    const bool lifecycle_valid =
        table.reset(instance) == AIBC_STATUS_OK && table.cancel(instance) == AIBC_STATUS_OK;
    table.destroy(instance);
    return status == AIBC_STATUS_NO_SYMBOL && sink_state.calls == 0 && lifecycle_valid ? 0 : 8;
}
