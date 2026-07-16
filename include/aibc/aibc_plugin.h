#ifndef AIBC_AIBC_PLUGIN_H
#define AIBC_AIBC_PLUGIN_H

#include "aibc.h"

#if defined(_WIN32)
#define AIBC_PLUGIN_EXPORT __declspec(dllexport)
#else
#define AIBC_PLUGIN_EXPORT __attribute__((visibility("default")))
#endif

#define AIBC_DECODER_PLUGIN_ABI_V1 ((uint32_t)0x00010000u)

#ifdef __cplusplus
extern "C" {
#endif

typedef struct aibc_decoder_plugin_v1 aibc_decoder_plugin_v1;

typedef struct aibc_v1_plugin_capability {
    uint32_t struct_size;
    aibc_v1_string_view plugin_id;
    aibc_v1_string_view plugin_version;
    aibc_v1_string_view build_fingerprint;
    aibc_v1_thread_model thread_model;
    const aibc_v1_pixel_format* pixel_formats;
    size_t pixel_format_count;
    const aibc_v1_string_view* symbologies;
    size_t symbology_count;
    uint32_t max_width;
    uint32_t max_height;
    uint32_t max_payload_bytes;
    uint32_t flags;
} aibc_v1_plugin_capability;

typedef struct aibc_v1_result_sink {
    uint32_t struct_size;
    void* context;
    aibc_v1_status(AIBC_CALL* begin_symbol)(void* context);
    aibc_v1_status(AIBC_CALL* set_symbology)(void* context, aibc_v1_string_view value);
    aibc_v1_status(AIBC_CALL* set_raw_bytes)(void* context, aibc_v1_bytes_view value);
    aibc_v1_status(AIBC_CALL* set_text)(void* context, aibc_v1_string_view value,
                                        aibc_v1_string_view encoding);
    aibc_v1_status(AIBC_CALL* set_confidence)(void* context, double value);
    aibc_v1_status(AIBC_CALL* add_warning)(void* context, aibc_v1_string_view value);
    aibc_v1_status(AIBC_CALL* add_diagnostic)(void* context, int32_t code,
                                              aibc_v1_string_view value);
    aibc_v1_status(AIBC_CALL* end_symbol)(void* context);
} aibc_v1_result_sink;

struct aibc_decoder_plugin_v1 {
    uint32_t struct_size;
    uint32_t abi_version;
    aibc_v1_status(AIBC_CALL* get_capability)(aibc_v1_plugin_capability* out_capability);
    aibc_v1_status(AIBC_CALL* create)(void** out_instance);
    void(AIBC_CALL* destroy)(void* instance);
    aibc_v1_status(AIBC_CALL* configure)(void* instance, aibc_v1_string_view configuration);
    aibc_v1_status(AIBC_CALL* decode)(void* instance, const aibc_v1_image_view* image,
                                      const aibc_v1_scan_options* options,
                                      const aibc_v1_result_sink* sink);
    aibc_v1_status(AIBC_CALL* reset)(void* instance);
    aibc_v1_status(AIBC_CALL* cancel)(void* instance);
    aibc_v1_status(AIBC_CALL* self_test)(void* instance);
};

#define AIBC_V1_PLUGIN_CAPABILITY_MIN_SIZE                                                         \
    ((uint32_t)(offsetof(aibc_v1_plugin_capability, flags) +                                       \
                sizeof(((aibc_v1_plugin_capability*)0)->flags)))
#define AIBC_V1_RESULT_SINK_MIN_SIZE                                                               \
    ((uint32_t)(offsetof(aibc_v1_result_sink, end_symbol) +                                        \
                sizeof(((aibc_v1_result_sink*)0)->end_symbol)))
#define AIBC_DECODER_PLUGIN_V1_MIN_SIZE                                                            \
    ((uint32_t)(offsetof(aibc_decoder_plugin_v1, self_test) +                                      \
                sizeof(((aibc_decoder_plugin_v1*)0)->self_test)))

AIBC_PLUGIN_EXPORT const aibc_decoder_plugin_v1* AIBC_CALL
aibc_plugin_query(uint32_t requested_abi);

#ifdef __cplusplus
}
#endif

#endif
