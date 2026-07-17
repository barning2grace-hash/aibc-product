#ifndef AIBC_COMMON_RESPONSES_HPP
#define AIBC_COMMON_RESPONSES_HPP

#include <aibc/aibc.h>

#include <cstdint>
#include <string>
#include <string_view>

namespace aibc::app {

enum class NativeSchemaVersion : std::uint8_t { V1_0, V1_1 };

std::string status_name(aibc_v1_status status);
std::string capabilities_json(aibc_v1_runtime* runtime, std::string_view request_id,
                              NativeSchemaVersion version);
std::string capabilities_error_json(aibc_v1_status status, std::string_view request_id,
                                    NativeSchemaVersion version);
std::string decode_json(aibc_v1_status status, const aibc_v1_result_set* results,
                        std::string_view request_id, NativeSchemaVersion version);
std::string self_test_json(std::size_t plugin_count);
std::string self_test_error_json(aibc_v1_status status);

} // namespace aibc::app

#endif
