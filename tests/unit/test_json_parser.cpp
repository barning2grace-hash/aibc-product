#include "json.hpp"

#include <string>

int main() {
    aibc::app::FlatJsonObject object;
    std::string error;
    if (!aibc::app::parse_flat_json_object(
            R"({"protocol_version":"1.0","request_id":"a","method":"shutdown"})", object, error)) {
        return 1;
    }
    if (aibc::app::parse_flat_json_object(R"({"a":1,"a":2})", object, error) ||
        error != "duplicate_key") {
        return 2;
    }
    if (aibc::app::parse_flat_json_object(R"({"nested":{}})", object, error)) {
        return 3;
    }
    const std::string invalid_utf8 = std::string("{\"a\":\"") + static_cast<char>(0xff) + "\"}";
    if (aibc::app::parse_flat_json_object(invalid_utf8, object, error)) {
        return 4;
    }
    if (!aibc::app::parse_flat_json_object(R"({"a":"\ud83d\ude00"})", object, error)) {
        return 5;
    }
    return 0;
}
