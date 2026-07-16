#if defined(_MSC_VER)
#define _CRT_SECURE_NO_WARNINGS
#endif

#include <aibc/aibc_plugin.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>

namespace {

constexpr char kPluginId[] = "org.aibc.test.m0-no-symbol";
constexpr char kPluginVersion[] = "0.1.0";
constexpr char kFingerprint[] = "aibc-m0-compat-fixture";
constexpr aibc_v1_pixel_format kFormats[] = {AIBC_PIXEL_FORMAT_GRAY8};

void lifecycle_event(char event) noexcept {
    const auto* path = std::getenv("AIBC_M0_TEST_LIFECYCLE_LOG");
    if (path == nullptr || *path == '\0') {
        return;
    }
    if (auto* stream = std::fopen(path, "ab"); stream != nullptr) {
        (void)std::fwrite(&event, 1, 1, stream);
        (void)std::fclose(stream);
    }
}

aibc_v1_status AIBC_CALL get_capability(aibc_v1_plugin_capability* output) {
    lifecycle_event('G');
    if (output == nullptr || output->struct_size < AIBC_V1_PLUGIN_CAPABILITY_MIN_SIZE) {
        return AIBC_STATUS_INVALID_ARGUMENT;
    }
    const auto caller_size = output->struct_size;
    std::memset(output, 0, std::min<std::size_t>(caller_size, sizeof(*output)));
    output->struct_size = sizeof(*output);
    output->plugin_id = {kPluginId, sizeof(kPluginId) - 1};
    output->plugin_version = {kPluginVersion, sizeof(kPluginVersion) - 1};
    output->build_fingerprint = {kFingerprint, sizeof(kFingerprint) - 1};
    output->thread_model = AIBC_THREAD_MODEL_REENTRANT;
    output->pixel_formats = kFormats;
    output->pixel_format_count = 1;
    output->max_width = 16384;
    output->max_height = 16384;
    return AIBC_STATUS_OK;
}

aibc_v1_status AIBC_CALL create(void** output) {
    lifecycle_event('C');
    if (output == nullptr) {
        return AIBC_STATUS_INVALID_ARGUMENT;
    }
    *output = new (std::nothrow) std::uint32_t(1);
    return *output == nullptr ? AIBC_STATUS_OUT_OF_MEMORY : AIBC_STATUS_OK;
}

void AIBC_CALL destroy(void* instance) {
    lifecycle_event('D');
    delete static_cast<std::uint32_t*>(instance);
}

aibc_v1_status AIBC_CALL configure(void* instance, aibc_v1_string_view) {
    lifecycle_event('F');
    return instance == nullptr ? AIBC_STATUS_INVALID_ARGUMENT : AIBC_STATUS_OK;
}

aibc_v1_status AIBC_CALL decode(void* instance, const aibc_v1_image_view* image,
                                const aibc_v1_scan_options*, const aibc_v1_result_sink* sink) {
    lifecycle_event('X');
    if (instance == nullptr || image == nullptr || sink == nullptr ||
        sink->struct_size < AIBC_V1_RESULT_SINK_MIN_SIZE) {
        return AIBC_STATUS_INVALID_ARGUMENT;
    }
    return AIBC_STATUS_NO_SYMBOL;
}

aibc_v1_status AIBC_CALL reset(void* instance) {
    return instance == nullptr ? AIBC_STATUS_INVALID_ARGUMENT : AIBC_STATUS_OK;
}

aibc_v1_status AIBC_CALL cancel(void* instance) {
    return instance == nullptr ? AIBC_STATUS_INVALID_ARGUMENT : AIBC_STATUS_OK;
}

aibc_v1_status AIBC_CALL self_test(void* instance) {
    lifecycle_event('S');
    return instance == nullptr ? AIBC_STATUS_INVALID_ARGUMENT : AIBC_STATUS_OK;
}

const aibc_decoder_plugin_v1 kPlugin = {sizeof(aibc_decoder_plugin_v1),
                                        AIBC_DECODER_PLUGIN_ABI_V1,
                                        get_capability,
                                        create,
                                        destroy,
                                        configure,
                                        decode,
                                        reset,
                                        cancel,
                                        self_test};

} // namespace

extern "C" AIBC_PLUGIN_EXPORT const aibc_decoder_plugin_v1* AIBC_CALL
aibc_plugin_query(std::uint32_t requested_abi) {
    lifecycle_event('Q');
    return requested_abi == AIBC_DECODER_PLUGIN_ABI_V1 ? &kPlugin : nullptr;
}
