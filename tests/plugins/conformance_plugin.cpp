#if defined(_MSC_VER)
#define _CRT_SECURE_NO_WARNINGS
#endif

#include <aibc/aibc_plugin.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>

#ifndef AIBC_TEST_THREAD_MODEL
#define AIBC_TEST_THREAD_MODEL AIBC_THREAD_MODEL_REENTRANT
#endif

namespace {

constexpr char kPluginId[] = "org.aibc.test.conformance";
constexpr char kPluginVersion[] = "0.1.0";
constexpr char kFingerprint[] = "aibc-owned-test-plugin";
constexpr char kSymbology[] = "aibc_test_symbol";
constexpr aibc_v1_pixel_format kFormats[] = {AIBC_PIXEL_FORMAT_GRAY8};
std::atomic_uint g_active_calls{0};
[[maybe_unused]] std::atomic_bool g_lifecycle_violation{false};

bool serialized_lifecycle_section() noexcept {
    if constexpr (AIBC_TEST_THREAD_MODEL == AIBC_THREAD_MODEL_GLOBAL_SERIAL) {
        const auto previous = g_active_calls.fetch_add(1, std::memory_order_acq_rel);
        for (int count = 0; count < 100000; ++count) {
            std::atomic_signal_fence(std::memory_order_seq_cst);
        }
        g_active_calls.fetch_sub(1, std::memory_order_acq_rel);
        if (previous != 0) {
            g_lifecycle_violation.store(true, std::memory_order_release);
            return false;
        }
        return true;
    } else {
        return true;
    }
}

void lifecycle_event(char event) noexcept {
    const auto* path = std::getenv("AIBC_TEST_LIFECYCLE_LOG");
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
    output->thread_model = AIBC_TEST_THREAD_MODEL;
    output->pixel_formats = kFormats;
    output->pixel_format_count = 1;
    output->max_width = 1;
    output->max_height = 1;
    return AIBC_STATUS_OK;
}

aibc_v1_status AIBC_CALL create(void** output) {
    lifecycle_event('C');
    if (output == nullptr) {
        return AIBC_STATUS_INVALID_ARGUMENT;
    }
    if (!serialized_lifecycle_section()) {
        *output = nullptr;
        return AIBC_STATUS_PLUGIN_ERROR;
    }
    *output = new (std::nothrow) std::uint32_t(1);
    return *output == nullptr ? AIBC_STATUS_OUT_OF_MEMORY : AIBC_STATUS_OK;
}

void AIBC_CALL destroy(void* instance) {
    lifecycle_event('D');
    (void)serialized_lifecycle_section();
    delete static_cast<std::uint32_t*>(instance);
}

aibc_v1_status AIBC_CALL configure(void* instance, aibc_v1_string_view) {
    lifecycle_event('F');
    return instance == nullptr || !serialized_lifecycle_section() ? AIBC_STATUS_PLUGIN_ERROR
                                                                  : AIBC_STATUS_OK;
}

aibc_v1_status malformed_decode(std::uint8_t mode, const aibc_v1_result_sink* sink) {
    const aibc_v1_string_view symbology{kSymbology, sizeof(kSymbology) - 1};
    const std::uint8_t byte = 0;
    if (mode == 1) {
        (void)sink->set_symbology(sink->context, symbology);
        return AIBC_STATUS_OK;
    }
    (void)sink->begin_symbol(sink->context);
    if (mode == 7) {
        const char invalid[] = {static_cast<char>(0xc3), static_cast<char>(0x28)};
        (void)sink->set_symbology(sink->context, {invalid, sizeof(invalid)});
        return AIBC_STATUS_OK;
    }
    (void)sink->set_symbology(sink->context, symbology);
    if (mode == 2) {
        (void)sink->set_raw_bytes(sink->context, {&byte, 65537});
        return AIBC_STATUS_OK;
    }
    if (mode == 3) {
        (void)sink->set_confidence(sink->context, std::nan(""));
        return AIBC_STATUS_OK;
    }
    if (mode == 8) {
        (void)sink->set_symbology(sink->context, symbology);
        return AIBC_STATUS_OK;
    }
    if (mode != 9) {
        (void)sink->set_raw_bytes(sink->context, {&byte, 1});
    }
    (void)sink->end_symbol(sink->context);
    return mode == 4 ? AIBC_STATUS_NO_SYMBOL : AIBC_STATUS_OK;
}

aibc_v1_status valid_decode(const aibc_v1_result_sink* sink) {
    const aibc_v1_string_view symbology{kSymbology, sizeof(kSymbology) - 1};
    const aibc_v1_string_view text{"owned", 5};
    const aibc_v1_string_view encoding{"utf-8", 5};
    const aibc_v1_string_view warning{"warning", 7};
    const aibc_v1_string_view diagnostic{"diagnostic", 10};
    const std::uint8_t raw = 0x2a;
    if (sink->begin_symbol(sink->context) != AIBC_STATUS_OK ||
        sink->set_symbology(sink->context, symbology) != AIBC_STATUS_OK ||
        sink->set_raw_bytes(sink->context, {&raw, 1}) != AIBC_STATUS_OK ||
        sink->set_text(sink->context, text, encoding) != AIBC_STATUS_OK ||
        sink->set_confidence(sink->context, 0.5) != AIBC_STATUS_OK ||
        sink->add_warning(sink->context, warning) != AIBC_STATUS_OK ||
        sink->add_diagnostic(sink->context, 7, diagnostic) != AIBC_STATUS_OK ||
        sink->end_symbol(sink->context) != AIBC_STATUS_OK) {
        return AIBC_STATUS_PLUGIN_ERROR;
    }
    return AIBC_STATUS_OK;
}

void emit_symbols(const aibc_v1_result_sink* sink, std::size_t count, aibc_v1_bytes_view raw) {
    const aibc_v1_string_view symbology{kSymbology, sizeof(kSymbology) - 1};
    for (std::size_t index = 0; index < count; ++index) {
        if (sink->begin_symbol(sink->context) != AIBC_STATUS_OK ||
            sink->set_symbology(sink->context, symbology) != AIBC_STATUS_OK ||
            sink->set_raw_bytes(sink->context, raw) != AIBC_STATUS_OK ||
            sink->end_symbol(sink->context) != AIBC_STATUS_OK) {
            return;
        }
    }
}

aibc_v1_status AIBC_CALL decode(void* instance, const aibc_v1_image_view* image,
                                const aibc_v1_scan_options*, const aibc_v1_result_sink* sink) {
    lifecycle_event('X');
    if (instance == nullptr || image == nullptr || sink == nullptr || image->planes == nullptr ||
        image->planes[0].data == nullptr || sink->struct_size < AIBC_V1_RESULT_SINK_MIN_SIZE) {
        return AIBC_STATUS_INVALID_ARGUMENT;
    }
    const auto mode = image->planes[0].data[0];
    if (mode == 6) {
        return valid_decode(sink);
    }
    if (mode == 10 || mode == 11) {
        static constexpr std::array<std::uint8_t, 65520> kArenaPayload{};
        emit_symbols(sink, mode == 10 ? 64u : 65u, {kArenaPayload.data(), kArenaPayload.size()});
        return AIBC_STATUS_OK;
    }
    if (mode == 12 || mode == 13) {
        const aibc_v1_string_view diagnostic{"d", 1};
        const auto count = mode == 12 ? 64u : 65u;
        for (std::size_t index = 0; index < count; ++index) {
            (void)sink->add_diagnostic(sink->context, 7, diagnostic);
        }
        return AIBC_STATUS_NO_SYMBOL;
    }
    if (mode == 14 || mode == 15) {
        static constexpr std::uint8_t kRaw = 0;
        emit_symbols(sink, mode == 14 ? 256u : 257u, {&kRaw, 1});
        return AIBC_STATUS_OK;
    }
    if ((mode >= 1 && mode <= 5) || (mode >= 7 && mode <= 9)) {
        if (mode == 5) {
            return AIBC_STATUS_OK;
        }
        return malformed_decode(mode, sink);
    }
    const auto previous = g_active_calls.fetch_add(1, std::memory_order_acq_rel);
    for (int count = 0; count < 100000; ++count) {
        std::atomic_signal_fence(std::memory_order_seq_cst);
    }
    g_active_calls.fetch_sub(1, std::memory_order_acq_rel);
    if constexpr (AIBC_TEST_THREAD_MODEL == AIBC_THREAD_MODEL_REENTRANT) {
        return AIBC_STATUS_NO_SYMBOL;
    } else {
        return previous == 0 && !g_lifecycle_violation.load(std::memory_order_acquire)
                   ? AIBC_STATUS_NO_SYMBOL
                   : AIBC_STATUS_PLUGIN_ERROR;
    }
}

aibc_v1_status AIBC_CALL reset(void* instance) {
    return instance == nullptr ? AIBC_STATUS_INVALID_ARGUMENT : AIBC_STATUS_OK;
}

aibc_v1_status AIBC_CALL cancel(void* instance) {
    return instance == nullptr ? AIBC_STATUS_INVALID_ARGUMENT : AIBC_STATUS_OK;
}

aibc_v1_status AIBC_CALL self_test(void* instance) {
    lifecycle_event('S');
    return instance == nullptr || !serialized_lifecycle_section() ? AIBC_STATUS_PLUGIN_ERROR
                                                                  : AIBC_STATUS_OK;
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
