#include <aibc/aibc.h>

#include <cstddef>
#include <cstdint>
#include <iostream>

int main() {
#if defined(_WIN32)
    constexpr const char* calling_convention = "cdecl";
    constexpr const char* data_model = "LLP64";
#else
    constexpr const char* calling_convention = "c-default";
    constexpr const char* data_model = "LP64";
#endif
    std::cout << "{\"calling_convention\":\"" << calling_convention << "\",\"data_model\":\""
              << data_model << "\",\"pointer_size\":" << sizeof(void*)
              << ",\"size_t_size\":" << sizeof(std::size_t) << ",\"long_size\":" << sizeof(long)
              << ",\"constants\":{"
              << "\"AIBC_ABI_VERSION\":" << AIBC_ABI_VERSION << ','
              << "\"AIBC_ORIENTATION_0\":" << AIBC_ORIENTATION_0 << ','
              << "\"AIBC_ORIENTATION_90\":" << AIBC_ORIENTATION_90 << ','
              << "\"AIBC_ORIENTATION_180\":" << AIBC_ORIENTATION_180 << ','
              << "\"AIBC_ORIENTATION_270\":" << AIBC_ORIENTATION_270 << ','
              << "\"AIBC_TRACE_NONE\":" << AIBC_TRACE_NONE << ','
              << "\"AIBC_TRACE_BASIC\":" << AIBC_TRACE_BASIC << ','
              << "\"AIBC_TRACE_STAGE_INPUT_VALIDATION\":" << AIBC_TRACE_STAGE_INPUT_VALIDATION
              << ',' << "\"AIBC_TRACE_STAGE_REGION_NORMALIZATION\":"
              << AIBC_TRACE_STAGE_REGION_NORMALIZATION << ','
              << "\"AIBC_TRACE_STAGE_PLUGIN_ROUTING\":" << AIBC_TRACE_STAGE_PLUGIN_ROUTING << ','
              << "\"AIBC_TRACE_STAGE_PLUGIN_DECODE\":" << AIBC_TRACE_STAGE_PLUGIN_DECODE << ','
              << "\"AIBC_TRACE_STAGE_FINAL_STATUS\":" << AIBC_TRACE_STAGE_FINAL_STATUS << ','
              << "\"AIBC_CAPABILITY_FLAG_ORIENTATION_METADATA\":"
              << AIBC_CAPABILITY_FLAG_ORIENTATION_METADATA << ','
              << "\"AIBC_V1_REGION_MIN_SIZE\":" << AIBC_V1_REGION_MIN_SIZE << ','
              << "\"AIBC_V1_SCAN_OPTIONS_MIN_SIZE\":" << AIBC_V1_SCAN_OPTIONS_MIN_SIZE << ','
              << "\"AIBC_V1_TRACE_EVENT_VIEW_MIN_SIZE\":" << AIBC_V1_TRACE_EVENT_VIEW_MIN_SIZE
              << "},\"layouts\":{"
              << "\"aibc_v1_region\":{\"sizeof\":" << sizeof(aibc_v1_region)
              << ",\"alignof\":" << alignof(aibc_v1_region)
              << ",\"offsetof\":{\"struct_size\":" << offsetof(aibc_v1_region, struct_size)
              << ",\"x\":" << offsetof(aibc_v1_region, x)
              << ",\"y\":" << offsetof(aibc_v1_region, y)
              << ",\"width\":" << offsetof(aibc_v1_region, width)
              << ",\"height\":" << offsetof(aibc_v1_region, height)
              << ",\"flags\":" << offsetof(aibc_v1_region, flags) << "}},"
              << "\"aibc_v1_scan_options\":{\"sizeof\":" << sizeof(aibc_v1_scan_options)
              << ",\"alignof\":" << alignof(aibc_v1_scan_options)
              << ",\"offsetof\":{\"struct_size\":" << offsetof(aibc_v1_scan_options, struct_size)
              << ",\"flags\":" << offsetof(aibc_v1_scan_options, flags)
              << ",\"max_results\":" << offsetof(aibc_v1_scan_options, max_results)
              << ",\"timeout_ms\":" << offsetof(aibc_v1_scan_options, timeout_ms)
              << ",\"trace_level\":" << offsetof(aibc_v1_scan_options, trace_level)
              << ",\"reserved0\":" << offsetof(aibc_v1_scan_options, reserved0)
              << ",\"region\":" << offsetof(aibc_v1_scan_options, region) << "}},"
              << "\"aibc_v1_trace_event_view\":{\"sizeof\":" << sizeof(aibc_v1_trace_event_view)
              << ",\"alignof\":" << alignof(aibc_v1_trace_event_view)
              << ",\"offsetof\":{\"struct_size\":"
              << offsetof(aibc_v1_trace_event_view, struct_size)
              << ",\"stage\":" << offsetof(aibc_v1_trace_event_view, stage)
              << ",\"status\":" << offsetof(aibc_v1_trace_event_view, status)
              << ",\"flags\":" << offsetof(aibc_v1_trace_event_view, flags)
              << ",\"duration_ns\":" << offsetof(aibc_v1_trace_event_view, duration_ns) << "}}}}\n";
    return 0;
}
