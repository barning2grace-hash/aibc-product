#include "scan_options.hpp"

#include "checked_math.hpp"
#include "internal.hpp"

#include <cstddef>
#include <cstring>

namespace aibc::internal {

namespace {

template <typename Value>
Value read_field(const aibc_v1_scan_options* options, std::size_t offset) noexcept {
    Value value{};
    const auto* bytes = reinterpret_cast<const unsigned char*>(options);
    std::memcpy(&value, bytes + offset, sizeof(value));
    return value;
}

} // namespace

bool field_present(std::uint32_t struct_size, std::size_t field_offset,
                   std::size_t field_size) noexcept {
    std::size_t field_end = 0;
    return checked_add(field_offset, field_size, field_end) && field_end <= struct_size;
}

aibc_v1_status parse_scan_options(const aibc_v1_scan_options* options,
                                  ParsedScanOptions& out_options) noexcept {
    out_options = {};
    out_options.max_results = kMaxResults;
    if (options == nullptr) {
        return AIBC_STATUS_OK;
    }
    if (options->struct_size < AIBC_V1_SCAN_OPTIONS_MIN_SIZE || options->flags != 0) {
        return AIBC_STATUS_INVALID_ARGUMENT;
    }
    if (options->max_results > kMaxResults || options->timeout_ms > kMaxTimeoutMs) {
        return AIBC_STATUS_LIMIT_EXCEEDED;
    }
    if (options->timeout_ms != 0) {
        return AIBC_STATUS_INVALID_ARGUMENT;
    }
    if (options->max_results != 0) {
        out_options.max_results = options->max_results;
    }

    constexpr auto trace_offset = offsetof(aibc_v1_scan_options, trace_level);
    if (field_present(options->struct_size, trace_offset, sizeof(aibc_v1_trace_level))) {
        out_options.trace_level = read_field<aibc_v1_trace_level>(options, trace_offset);
        if (out_options.trace_level != AIBC_TRACE_NONE &&
            out_options.trace_level != AIBC_TRACE_BASIC) {
            return AIBC_STATUS_INVALID_ARGUMENT;
        }
    }

    constexpr auto reserved_offset = offsetof(aibc_v1_scan_options, reserved0);
    if (field_present(options->struct_size, reserved_offset, sizeof(std::uint32_t)) &&
        read_field<std::uint32_t>(options, reserved_offset) != 0) {
        return AIBC_STATUS_INVALID_ARGUMENT;
    }

    constexpr auto region_offset = offsetof(aibc_v1_scan_options, region);
    if (!field_present(options->struct_size, region_offset, sizeof(std::uint32_t))) {
        return AIBC_STATUS_OK;
    }
    const auto region_size = read_field<std::uint32_t>(options, region_offset);
    if (region_size == 0) {
        return AIBC_STATUS_OK;
    }
    if (region_size < AIBC_V1_REGION_MIN_SIZE) {
        return AIBC_STATUS_INVALID_ARGUMENT;
    }
    std::size_t nested_end = 0;
    if (!checked_add(region_offset, static_cast<std::size_t>(region_size), nested_end) ||
        nested_end > options->struct_size) {
        return AIBC_STATUS_INVALID_ARGUMENT;
    }

    const auto region = read_field<aibc_v1_region>(options, region_offset);
    out_options.has_region = true;
    out_options.region = {region.x, region.y, region.width, region.height, region.flags};
    return AIBC_STATUS_OK;
}

} // namespace aibc::internal
