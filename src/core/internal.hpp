#ifndef AIBC_INTERNAL_HPP
#define AIBC_INTERNAL_HPP

#include <aibc/aibc.h>

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace aibc::internal {

inline constexpr std::uint32_t kMaxDimension = 16384;
inline constexpr std::size_t kMaxImageBytes = 64u * 1024u * 1024u;
inline constexpr std::uint32_t kMaxResults = 256;
inline constexpr std::uint32_t kMaxTimeoutMs = 120000;
inline constexpr std::size_t kMaxPlugins = 16;
inline constexpr std::size_t kMaxTraceEvents = 64;

struct SymbolData {
    std::string symbology;
    std::vector<std::uint8_t> raw_bytes;
    std::string text;
    std::string text_encoding;
    double confidence = -1.0;
};

struct DiagnosticData {
    std::int32_t code = 0;
    std::string message;
};

struct TraceEventData {
    aibc_v1_trace_stage stage = 0;
    aibc_v1_status status = AIBC_STATUS_INTERNAL_ERROR;
    std::uint32_t flags = 0;
    std::uint64_t duration_ns = 0;
};

struct ResultData {
    std::vector<SymbolData> symbols;
    std::vector<DiagnosticData> diagnostics;
    std::vector<TraceEventData> trace_events;
};

class Plugin;

struct RuntimeState {
    std::vector<std::shared_ptr<Plugin>> plugins;
};

aibc_v1_status validate_image(const aibc_v1_image_view* image) noexcept;
aibc_v1_status validate_scan_options(const aibc_v1_scan_options* options) noexcept;

void set_last_error(const char* message) noexcept;
void clear_last_error() noexcept;

} // namespace aibc::internal

#endif
