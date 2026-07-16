#include "responses.hpp"

#include "json.hpp"

#include <sstream>

namespace aibc::app {
namespace {

std::string string_from(aibc_v1_string_view view) {
    return std::string(view.data == nullptr ? "" : view.data, view.size);
}

std::string sdk_json() {
    aibc_v1_version version{};
    version.struct_size = sizeof(version);
    if (aibc_v1_get_version(&version) != AIBC_STATUS_OK) {
        return R"({"version":"unknown","abi_version":0,"build_id":"unknown"})";
    }
    std::ostringstream output;
    output << "{\"version\":\"" << version.major << '.' << version.minor << '.' << version.patch
           << "\",\"abi_version\":" << version.abi_version
           << ",\"build_id\":" << json_string(string_from(version.build_id)) << '}';
    return output.str();
}

std::string thread_model_name(aibc_v1_thread_model value) {
    switch (value) {
    case AIBC_THREAD_MODEL_REENTRANT:
        return "reentrant";
    case AIBC_THREAD_MODEL_INSTANCE_SERIAL:
        return "instance_serial";
    case AIBC_THREAD_MODEL_GLOBAL_SERIAL:
        return "global_serial";
    case AIBC_THREAD_MODEL_PROCESS_ISOLATED:
        return "process_isolated";
    default:
        return "unknown";
    }
}

} // namespace

std::string status_name(aibc_v1_status status) {
    switch (status) {
    case AIBC_STATUS_OK:
        return "ok";
    case AIBC_STATUS_NO_SYMBOL:
        return "no_symbol";
    case AIBC_STATUS_INVALID_ARGUMENT:
        return "invalid_request";
    case AIBC_STATUS_UNSUPPORTED_FORMAT:
        return "unsupported_format";
    case AIBC_STATUS_LIMIT_EXCEEDED:
        return "limit_exceeded";
    case AIBC_STATUS_IO_ERROR:
        return "source_unavailable";
    case AIBC_STATUS_PLUGIN_UNAVAILABLE:
    case AIBC_STATUS_PLUGIN_ERROR:
    case AIBC_STATUS_UNSUPPORTED_ABI:
        return "plugin_unavailable";
    case AIBC_STATUS_MALFORMED_PLUGIN_RESULT:
        return "malformed_plugin_result";
    case AIBC_STATUS_DEADLINE_EXCEEDED:
        return "deadline_exceeded";
    case AIBC_STATUS_CANCELLED:
        return "cancelled";
    default:
        return "internal_error";
    }
}

std::string capabilities_json(aibc_v1_runtime* runtime, std::string_view request_id) {
    std::size_t count = 0;
    const auto status = aibc_v1_runtime_get_capability_count(runtime, &count);
    std::ostringstream output;
    output << "{\"schema_version\":\"1.0\",\"request_id\":" << json_string(request_id)
           << ",\"status\":" << json_string(status_name(status)) << ",\"sdk\":" << sdk_json()
           << ",\"adapter_version\":\"native\",\"plugins\":[";
    for (std::size_t index = 0; index < count; ++index) {
        aibc_v1_capability capability{};
        capability.struct_size = sizeof(capability);
        if (aibc_v1_runtime_get_capability(runtime, index, &capability) != AIBC_STATUS_OK) {
            continue;
        }
        if (index != 0) {
            output << ',';
        }
        output << "{\"id\":" << json_string(string_from(capability.decoder_id))
               << ",\"version\":" << json_string(string_from(capability.decoder_version))
               << ",\"thread_model\":" << json_string(thread_model_name(capability.thread_model))
               << ",\"pixel_formats\":[\"gray8\"],\"symbologies\":[";
        for (std::size_t sym = 0; sym < capability.symbology_count; ++sym) {
            if (sym != 0) {
                output << ',';
            }
            output << json_string(string_from(capability.symbologies[sym]));
        }
        output << "]}";
    }
    output << "],\"symbologies\":[],\"input_types\":[\"application/x-aibc-gray8\"],"
              "\"limits\":{\"max_width\":16384,\"max_height\":16384,"
              "\"max_image_bytes\":67108864},\"profiles\":[\"default\"],"
              "\"feature_flags\":{\"native_decoding\":false,"
              "\"image_file_decoding\":false,\"network_access\":false},\"warnings\":[]}";
    return output.str();
}

std::string capabilities_error_json(aibc_v1_status status, std::string_view request_id) {
    std::ostringstream output;
    output << "{\"schema_version\":\"1.0\",\"request_id\":" << json_string(request_id)
           << ",\"status\":" << json_string(status_name(status))
           << ",\"sdk\":{\"version\":\"unknown\",\"abi_version\":0,"
              "\"build_id\":\"unknown\"},\"adapter_version\":\"native\",\"plugins\":[],"
              "\"symbologies\":[],\"input_types\":[\"application/x-aibc-gray8\"],"
              "\"limits\":{\"max_width\":16384,\"max_height\":16384,"
              "\"max_image_bytes\":67108864},\"profiles\":[\"default\"],"
              "\"feature_flags\":{\"native_decoding\":false,"
              "\"image_file_decoding\":false,\"network_access\":false},\"warnings\":[]}";
    return output.str();
}

std::string decode_json(aibc_v1_status status, const aibc_v1_result_set* results,
                        std::string_view request_id) {
    std::ostringstream output;
    output << "{\"schema_version\":\"1.0\",\"request_id\":" << json_string(request_id)
           << ",\"status\":" << json_string(status_name(status)) << ",\"symbols\":[";
    std::size_t count = 0;
    if (results != nullptr) {
        (void)aibc_v1_result_set_size(results, &count);
    }
    for (std::size_t index = 0; index < count; ++index) {
        aibc_v1_result_view result{};
        result.struct_size = sizeof(result);
        if (aibc_v1_result_set_get(results, index, &result) != AIBC_STATUS_OK) {
            continue;
        }
        if (index != 0) {
            output << ',';
        }
        output << "{\"symbology\":" << json_string(string_from(result.symbology))
               << ",\"raw_bytes_base64\":"
               << json_string(base64_encode(result.raw_bytes.data, result.raw_bytes.size))
               << ",\"text\":" << json_string(string_from(result.text))
               << ",\"text_encoding\":" << json_string(string_from(result.text_encoding))
               << ",\"payload_trust\":\"untrusted_data\",\"confidence\":";
        if (result.confidence < 0.0) {
            output << "null";
        } else {
            output << result.confidence;
        }
        output << ",\"validation\":{\"checksum\":\"unknown\",\"ecc\":\"unknown\"},"
                  "\"geometry\":null,\"warnings\":[]}";
    }
    output << "],\"warnings\":[";
    std::size_t diagnostic_count = 0;
    if (results != nullptr) {
        (void)aibc_v1_result_set_get_diagnostic_count(results, &diagnostic_count);
    }
    bool first_diagnostic = true;
    for (std::size_t index = 0; index < diagnostic_count; ++index) {
        aibc_v1_diagnostic_view diagnostic{};
        diagnostic.struct_size = sizeof(diagnostic);
        if (aibc_v1_result_set_get_diagnostic(results, index, &diagnostic) != AIBC_STATUS_OK) {
            continue;
        }
        if (!first_diagnostic) {
            output << ',';
        }
        first_diagnostic = false;
        output << json_string(string_from(diagnostic.message));
    }
    output << "],\"limits_applied\":[],\"artifacts\":[],\"sdk\":" << sdk_json()
           << ",\"profile\":\"default\"}";
    return output.str();
}

std::string self_test_json(std::size_t plugin_count) {
    std::ostringstream output;
    output << "{\"schema_version\":\"1.0\",\"status\":\"ok\",\"checks\":["
              "{\"name\":\"core\",\"status\":\"ok\"},"
              "{\"name\":\"plugins\",\"status\":\"ok\",\"count\":"
           << plugin_count << "}]}";
    return output.str();
}

std::string self_test_error_json(aibc_v1_status status) {
    return "{\"schema_version\":\"1.0\",\"status\":" + json_string(status_name(status)) +
           ",\"checks\":[{\"name\":\"startup\",\"status\":\"failed\"}]}";
}

} // namespace aibc::app
