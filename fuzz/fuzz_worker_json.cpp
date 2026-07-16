#include "json.hpp"

#include <cstddef>
#include <cstdint>
#include <string>

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    aibc::app::FlatJsonObject output;
    std::string error;
    (void)aibc::app::parse_flat_json_object(
        std::string_view(reinterpret_cast<const char*>(data), size), output, error);
    return 0;
}
