#include <aibc/aibc.h>
#include <aibc/aibc_plugin.h>

#include <stdint.h>

_Static_assert(AIBC_ABI_VERSION == UINT32_C(0x00010000), "ABI version changed");
_Static_assert(AIBC_V1_SCAN_OPTIONS_MIN_SIZE == 16, "M0 ScanOptions prefix changed");
_Static_assert(AIBC_V1_REGION_MIN_SIZE == 24, "Region minimum size changed");
_Static_assert(AIBC_ORIENTATION_270 == 270, "orientation constant changed");
_Static_assert(AIBC_CAPABILITY_FLAG_ORIENTATION_METADATA == 1, "capability bit changed");

int main(void) {
    aibc_v1_version version = {0};
    version.struct_size = (uint32_t)sizeof(version);
    if (aibc_v1_get_version(&version) != AIBC_STATUS_OK ||
        version.abi_version != AIBC_ABI_VERSION) {
        return 1;
    }

    aibc_v1_runtime* runtime = 0;
    if (aibc_v1_runtime_create(0, &runtime) != AIBC_STATUS_OK || runtime == 0) {
        return 2;
    }
    aibc_v1_scanner* scanner = 0;
    if (aibc_v1_scanner_create(runtime, &scanner) != AIBC_STATUS_OK || scanner == 0) {
        aibc_v1_runtime_release(runtime);
        return 3;
    }
    const uint8_t pixel = 0;
    const aibc_v1_image_plane plane = {(uint32_t)sizeof(aibc_v1_image_plane), &pixel, 1, 1};
    const aibc_v1_image_view image = {(uint32_t)sizeof(aibc_v1_image_view),
                                      1,
                                      1,
                                      AIBC_PIXEL_FORMAT_GRAY8,
                                      AIBC_ORIENTATION_270,
                                      &plane,
                                      1};
    aibc_v1_scan_options options = {0};
    options.struct_size = (uint32_t)sizeof(options);
    options.region.struct_size = (uint32_t)sizeof(options.region);
    options.region.width = 1;
    options.region.height = 1;
    aibc_v1_result_set* results = 0;
    const aibc_v1_status status = aibc_v1_scanner_decode(scanner, &image, &options, 0, &results);
    if (status != AIBC_STATUS_NO_SYMBOL || results == 0) {
        return 4;
    }
    size_t count = 99;
    if (aibc_v1_result_set_size(results, &count) != AIBC_STATUS_OK || count != 0) {
        return 5;
    }
    aibc_v1_result_set_release(results);
    aibc_v1_scanner_release(scanner);
    aibc_v1_runtime_release(runtime);
    return 0;
}
