#ifndef AIBC_COMMON_JSON_HPP
#define AIBC_COMMON_JSON_HPP

#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>

namespace aibc::app {

std::string json_string(std::string_view value);
std::string base64_encode(const std::uint8_t* data, std::size_t size);

struct JsonScalar {
    enum class Kind { String, Integer, Boolean, Null };
    Kind kind = Kind::Null;
    std::string string_value;
    std::int64_t integer_value = 0;
    bool boolean_value = false;
};

using FlatJsonObject = std::unordered_map<std::string, JsonScalar>;

bool parse_flat_json_object(std::string_view input, FlatJsonObject& output,
                            std::string& error_code) noexcept;

} // namespace aibc::app

#endif
