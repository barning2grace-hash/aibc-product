#include "internal.hpp"

#include "image_foundations.hpp"
#include "scan_options.hpp"

namespace aibc::internal {

aibc_v1_status validate_image(const aibc_v1_image_view* image) noexcept {
    NormalizedImage normalized;
    return normalize_gray8_image(image, nullptr, normalized);
}

aibc_v1_status validate_scan_options(const aibc_v1_scan_options* options) noexcept {
    ParsedScanOptions parsed;
    return parse_scan_options(options, parsed);
}

} // namespace aibc::internal
