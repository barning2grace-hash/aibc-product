#include "fixture.hpp"

#include <cstddef>
#include <cstdint>
#include <string>

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    aibc::app::FixtureImage image;
    std::string error;
    (void)aibc::app::parse_gray8_fixture_bytes(data, size, image, error);
    return 0;
}
