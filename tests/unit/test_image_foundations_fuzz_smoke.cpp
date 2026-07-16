#include <array>
#include <cstddef>
#include <cstdint>

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size);

namespace {

template <std::size_t Size>
void put_u32(std::array<std::uint8_t, Size>& bytes, std::size_t offset,
             std::uint32_t value) noexcept {
    for (std::size_t byte = 0; byte < sizeof(value); ++byte) {
        bytes[offset + byte] = static_cast<std::uint8_t>(value >> (byte * 8u));
    }
}

} // namespace

int main() {
    const std::array<std::uint8_t, 1> zero{0};
    const std::array<std::uint8_t, 48> maximum = []() {
        std::array<std::uint8_t, 48> bytes{};
        bytes.fill(0xff);
        return bytes;
    }();
    std::array<std::uint8_t, 60> valid{};
    put_u32(valid, 0, 4);
    put_u32(valid, 4, 3);
    put_u32(valid, 8, 8);
    put_u32(valid, 12, 90);
    put_u32(valid, 16, 2);
    put_u32(valid, 20, 1);
    put_u32(valid, 24, 2);
    put_u32(valid, 28, 2);
    put_u32(valid, 32, 0);

    (void)LLVMFuzzerTestOneInput(nullptr, 0);
    (void)LLVMFuzzerTestOneInput(zero.data(), zero.size());
    (void)LLVMFuzzerTestOneInput(maximum.data(), maximum.size());
    (void)LLVMFuzzerTestOneInput(valid.data(), valid.size());
    return 0;
}
