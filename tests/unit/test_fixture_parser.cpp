#include "fixture.hpp"

#include <aibc/aibc.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace {

void write_u32(std::vector<std::uint8_t>& bytes, std::size_t offset, std::uint32_t value) {
    for (unsigned int index = 0; index < 4; ++index) {
        bytes[offset + index] = static_cast<std::uint8_t>(value >> (index * 8u));
    }
}

void write_u64(std::vector<std::uint8_t>& bytes, std::size_t offset, std::uint64_t value) {
    for (unsigned int index = 0; index < 8; ++index) {
        bytes[offset + index] = static_cast<std::uint8_t>(value >> (index * 8u));
    }
}

std::vector<std::uint8_t> fixture() {
    std::vector<std::uint8_t> bytes(41);
    constexpr std::array<std::uint8_t, 8> magic = {'A', 'I', 'B', 'C', 'G', 'R', 'Y', '1'};
    for (std::size_t index = 0; index < magic.size(); ++index) {
        bytes[index] = magic[index];
    }
    write_u32(bytes, 8, 1);
    write_u32(bytes, 12, 40);
    write_u32(bytes, 16, AIBC_PIXEL_FORMAT_GRAY8);
    write_u32(bytes, 20, 1);
    write_u32(bytes, 24, 1);
    write_u32(bytes, 28, 1);
    write_u64(bytes, 32, 1);
    return bytes;
}

bool parse_has_status(const std::vector<std::uint8_t>& bytes, aibc_v1_status expected) {
    aibc::app::FixtureImage image;
    std::string error;
    return aibc::app::parse_gray8_fixture_bytes(bytes.data(), bytes.size(), image, error) ==
           expected;
}

} // namespace

int main() {
    auto bytes = fixture();
    if (!parse_has_status(bytes, AIBC_STATUS_OK)) {
        return 1;
    }
    if (!parse_has_status(std::vector<std::uint8_t>(39), AIBC_STATUS_LIMIT_EXCEEDED)) {
        return 2;
    }
    bytes = fixture();
    bytes[0] = 0;
    if (!parse_has_status(bytes, AIBC_STATUS_UNSUPPORTED_FORMAT)) {
        return 3;
    }
    bytes = fixture();
    write_u32(bytes, 20, 0);
    if (!parse_has_status(bytes, AIBC_STATUS_LIMIT_EXCEEDED)) {
        return 4;
    }
    bytes = fixture();
    write_u32(bytes, 20, 2);
    if (!parse_has_status(bytes, AIBC_STATUS_LIMIT_EXCEEDED)) {
        return 5;
    }
    bytes = fixture();
    write_u64(bytes, 32, 2);
    if (!parse_has_status(bytes, AIBC_STATUS_LIMIT_EXCEEDED)) {
        return 6;
    }
    bytes = fixture();
    bytes.push_back(0);
    if (!parse_has_status(bytes, AIBC_STATUS_LIMIT_EXCEEDED)) {
        return 7;
    }
    aibc::app::FixtureImage image;
    std::string error;
    if (aibc::app::parse_gray8_fixture_bytes(nullptr, 1, image, error) !=
        AIBC_STATUS_LIMIT_EXCEEDED) {
        return 8;
    }
    return 0;
}
