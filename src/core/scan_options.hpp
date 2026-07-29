#ifndef AIBC_SCAN_OPTIONS_HPP
#define AIBC_SCAN_OPTIONS_HPP

#include "image_foundations.hpp"

#include <aibc/aibc.h>

#include <cstddef>
#include <cstdint>

namespace aibc::internal {

struct ParsedScanOptions {
    std::uint32_t max_results = 0;
    aibc_v1_trace_level trace_level = AIBC_TRACE_NONE;
    bool has_region = false;
    ImageRegion region{};
};

[[nodiscard]] bool field_present(std::uint32_t struct_size, std::size_t field_offset,
                                 std::size_t field_size) noexcept;

aibc_v1_status parse_scan_options(const aibc_v1_scan_options* options,
                                  ParsedScanOptions& out_options) noexcept;

} // namespace aibc::internal

#endif
