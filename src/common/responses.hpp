#ifndef AIBC_COMMON_RESPONSES_HPP
#define AIBC_COMMON_RESPONSES_HPP

#include <aibc/aibc.h>

#include <string>
#include <string_view>

namespace aibc::app {

std::string status_name(aibc_v1_status status);
std::string capabilities_json(aibc_v1_runtime* runtime, std::string_view request_id);
std::string capabilities_error_json(aibc_v1_status status, std::string_view request_id);
std::string decode_json(aibc_v1_status status, const aibc_v1_result_set* results,
                        std::string_view request_id);
std::string self_test_json(std::size_t plugin_count);
std::string self_test_error_json(aibc_v1_status status);

} // namespace aibc::app

#endif
