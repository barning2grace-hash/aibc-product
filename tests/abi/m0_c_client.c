#include <aibc/aibc.h>

#include <stdint.h>
#include <string.h>

int main(int argc, char** argv) {
    aibc_v1_runtime* runtime = NULL;
    aibc_v1_scanner* scanner = NULL;
    aibc_v1_result_set* results = NULL;
    int exit_code = 0;

    if (argc != 2) {
        return 1;
    }

    const aibc_v1_string_view plugin_path = {argv[1], strlen(argv[1])};
    const aibc_v1_runtime_options runtime_options = {sizeof(runtime_options), 0, &plugin_path, 1};
    if (aibc_v1_runtime_create(&runtime_options, &runtime) != AIBC_STATUS_OK || runtime == NULL) {
        exit_code = 2;
        goto cleanup;
    }

    size_t capability_count = 0;
    if (aibc_v1_runtime_get_capability_count(runtime, &capability_count) != AIBC_STATUS_OK ||
        capability_count != 1) {
        exit_code = 3;
        goto cleanup;
    }
    if (aibc_v1_scanner_create(runtime, &scanner) != AIBC_STATUS_OK || scanner == NULL) {
        exit_code = 4;
        goto cleanup;
    }

    aibc_v1_runtime_release(runtime);
    runtime = NULL;

    const uint8_t pixel = 0;
    const aibc_v1_image_plane plane = {sizeof(plane), &pixel, 1, 1};
    const aibc_v1_image_view image = {sizeof(image), 1, 1, AIBC_PIXEL_FORMAT_GRAY8, 0, &plane, 1};
    const aibc_v1_scan_options scan_options = {sizeof(scan_options), 0, 1, 0};
    if (aibc_v1_scanner_decode(scanner, &image, &scan_options, NULL, &results) !=
            AIBC_STATUS_NO_SYMBOL ||
        results == NULL) {
        exit_code = 5;
        goto cleanup;
    }

    aibc_v1_scanner_release(scanner);
    scanner = NULL;

    size_t result_count = 1;
    if (aibc_v1_result_set_size(results, &result_count) != AIBC_STATUS_OK || result_count != 0) {
        exit_code = 6;
        goto cleanup;
    }

cleanup:
    aibc_v1_result_set_release(results);
    aibc_v1_scanner_release(scanner);
    aibc_v1_runtime_release(runtime);
    return exit_code;
}
