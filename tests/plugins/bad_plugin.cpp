#include <aibc/aibc_plugin.h>

#include <algorithm>
#include <cstdint>
#include <cstring>

#ifndef AIBC_TEST_BAD_KIND
#define AIBC_TEST_BAD_KIND 1
#endif

namespace {

constexpr char kId[] = "org.aibc.test.bad";
constexpr char kVersion[] = "0.1.0";
constexpr char kFingerprint[] = "aibc-owned-bad-plugin";
constexpr aibc_v1_pixel_format kFormats[] = {AIBC_PIXEL_FORMAT_GRAY8};
int g_instance = 0;

aibc_v1_status AIBC_CALL capability(aibc_v1_plugin_capability* output) {
    if (output == nullptr || output->struct_size < AIBC_V1_PLUGIN_CAPABILITY_MIN_SIZE) {
        return AIBC_STATUS_INVALID_ARGUMENT;
    }
    const auto caller_size = output->struct_size;
    std::memset(output, 0, std::min<std::size_t>(caller_size, sizeof(*output)));
    output->struct_size = sizeof(*output);
    output->plugin_id = {kId, sizeof(kId) - 1};
    output->plugin_version = {kVersion, sizeof(kVersion) - 1};
    output->build_fingerprint = {kFingerprint, sizeof(kFingerprint) - 1};
    output->thread_model = AIBC_TEST_BAD_KIND == 3   ? AIBC_THREAD_MODEL_PROCESS_ISOLATED
                           : AIBC_TEST_BAD_KIND == 5 ? static_cast<aibc_v1_thread_model>(99)
                                                     : AIBC_THREAD_MODEL_REENTRANT;
    output->pixel_formats = kFormats;
    output->pixel_format_count = 1;
    output->max_width = 1;
    output->max_height = 1;
    if constexpr (AIBC_TEST_BAD_KIND == 4) {
        output->flags = UINT32_C(2);
    }
    return AIBC_STATUS_OK;
}

aibc_v1_status AIBC_CALL create(void** output) {
    if (output == nullptr) {
        return AIBC_STATUS_INVALID_ARGUMENT;
    }
    *output = &g_instance;
    return AIBC_STATUS_OK;
}

void AIBC_CALL destroy(void*) {}
aibc_v1_status AIBC_CALL ok(void*, aibc_v1_string_view) {
    return AIBC_STATUS_OK;
}
aibc_v1_status AIBC_CALL decode(void*, const aibc_v1_image_view*, const aibc_v1_scan_options*,
                                const aibc_v1_result_sink*) {
    return AIBC_STATUS_NO_SYMBOL;
}
aibc_v1_status AIBC_CALL instance_ok(void*) {
    return AIBC_STATUS_OK;
}

aibc_decoder_plugin_v1 make_table() {
    aibc_decoder_plugin_v1 table{sizeof(aibc_decoder_plugin_v1),
                                 AIBC_DECODER_PLUGIN_ABI_V1,
                                 capability,
                                 create,
                                 destroy,
                                 ok,
                                 decode,
                                 instance_ok,
                                 instance_ok,
                                 instance_ok};
    if constexpr (AIBC_TEST_BAD_KIND == 1) {
        table.struct_size = static_cast<std::uint32_t>(offsetof(aibc_decoder_plugin_v1, decode));
    } else if constexpr (AIBC_TEST_BAD_KIND == 2) {
        table.decode = nullptr;
    }
    return table;
}

const aibc_decoder_plugin_v1 kTable = make_table();

} // namespace

extern "C" AIBC_PLUGIN_EXPORT const aibc_decoder_plugin_v1* AIBC_CALL
aibc_plugin_query(std::uint32_t requested_abi) {
    return requested_abi == AIBC_DECODER_PLUGIN_ABI_V1 ? &kTable : nullptr;
}
