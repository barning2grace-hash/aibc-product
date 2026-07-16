#include "json.hpp"

#include <array>
#include <cctype>
#include <charconv>
#include <limits>

namespace aibc::app {
namespace {

bool valid_utf8(std::string_view input) noexcept {
    std::size_t index = 0;
    while (index < input.size()) {
        const auto first = static_cast<unsigned char>(input[index]);
        if (first == 0) {
            return false;
        }
        if (first < 0x80) {
            ++index;
            continue;
        }
        std::size_t count = 0;
        std::uint32_t value = 0;
        if ((first & 0xe0u) == 0xc0u) {
            count = 2;
            value = first & 0x1fu;
        } else if ((first & 0xf0u) == 0xe0u) {
            count = 3;
            value = first & 0x0fu;
        } else if ((first & 0xf8u) == 0xf0u) {
            count = 4;
            value = first & 0x07u;
        } else {
            return false;
        }
        if (index + count > input.size()) {
            return false;
        }
        for (std::size_t offset = 1; offset < count; ++offset) {
            const auto next = static_cast<unsigned char>(input[index + offset]);
            if ((next & 0xc0u) != 0x80u) {
                return false;
            }
            value = (value << 6u) | (next & 0x3fu);
        }
        if ((count == 2 && value < 0x80u) || (count == 3 && value < 0x800u) ||
            (count == 4 && value < 0x10000u) || value > 0x10ffffu ||
            (value >= 0xd800u && value <= 0xdfffu)) {
            return false;
        }
        index += count;
    }
    return true;
}

void append_utf8(std::string& output, std::uint32_t value) {
    if (value <= 0x7fu) {
        output.push_back(static_cast<char>(value));
    } else if (value <= 0x7ffu) {
        output.push_back(static_cast<char>(0xc0u | (value >> 6u)));
        output.push_back(static_cast<char>(0x80u | (value & 0x3fu)));
    } else if (value <= 0xffffu) {
        output.push_back(static_cast<char>(0xe0u | (value >> 12u)));
        output.push_back(static_cast<char>(0x80u | ((value >> 6u) & 0x3fu)));
        output.push_back(static_cast<char>(0x80u | (value & 0x3fu)));
    } else {
        output.push_back(static_cast<char>(0xf0u | (value >> 18u)));
        output.push_back(static_cast<char>(0x80u | ((value >> 12u) & 0x3fu)));
        output.push_back(static_cast<char>(0x80u | ((value >> 6u) & 0x3fu)));
        output.push_back(static_cast<char>(0x80u | (value & 0x3fu)));
    }
}

class Parser {
  public:
    explicit Parser(std::string_view input) : input_(input) {}

    bool parse(FlatJsonObject& output, std::string& error) {
        skip_space();
        if (!consume('{')) {
            error = "invalid_json";
            return false;
        }
        skip_space();
        if (consume('}')) {
            skip_space();
            return finish(error);
        }
        for (;;) {
            if (output.size() >= 16) {
                error = "too_many_fields";
                return false;
            }
            std::string key;
            if (!parse_string(key)) {
                error = "invalid_json";
                return false;
            }
            skip_space();
            if (!consume(':')) {
                error = "invalid_json";
                return false;
            }
            skip_space();
            JsonScalar value;
            if (!parse_scalar(value)) {
                error = "invalid_value";
                return false;
            }
            if (!output.emplace(std::move(key), std::move(value)).second) {
                error = "duplicate_key";
                return false;
            }
            skip_space();
            if (consume('}')) {
                skip_space();
                return finish(error);
            }
            if (!consume(',')) {
                error = "invalid_json";
                return false;
            }
            skip_space();
        }
    }

  private:
    bool finish(std::string& error) const {
        if (position_ != input_.size()) {
            error = "trailing_data";
            return false;
        }
        return true;
    }

    void skip_space() {
        while (position_ < input_.size() &&
               (input_[position_] == ' ' || input_[position_] == '\t' ||
                input_[position_] == '\r' || input_[position_] == '\n')) {
            ++position_;
        }
    }

    bool consume(char expected) {
        if (position_ >= input_.size() || input_[position_] != expected) {
            return false;
        }
        ++position_;
        return true;
    }

    bool parse_hex4(std::uint32_t& value) {
        if (position_ + 4 > input_.size()) {
            return false;
        }
        value = 0;
        for (int count = 0; count < 4; ++count) {
            const char current = input_[position_++];
            value <<= 4u;
            if (current >= '0' && current <= '9') {
                value |= static_cast<std::uint32_t>(current - '0');
            } else if (current >= 'a' && current <= 'f') {
                value |= static_cast<std::uint32_t>(current - 'a' + 10);
            } else if (current >= 'A' && current <= 'F') {
                value |= static_cast<std::uint32_t>(current - 'A' + 10);
            } else {
                return false;
            }
        }
        return true;
    }

    bool parse_string(std::string& output) {
        if (!consume('"')) {
            return false;
        }
        while (position_ < input_.size()) {
            const char current = input_[position_++];
            if (current == '"') {
                return output.size() <= 4096;
            }
            if (static_cast<unsigned char>(current) < 0x20u) {
                return false;
            }
            if (current != '\\') {
                output.push_back(current);
                continue;
            }
            if (position_ >= input_.size()) {
                return false;
            }
            const char escaped = input_[position_++];
            switch (escaped) {
            case '"':
                output.push_back('"');
                break;
            case '\\':
                output.push_back('\\');
                break;
            case '/':
                output.push_back('/');
                break;
            case 'b':
                output.push_back('\b');
                break;
            case 'f':
                output.push_back('\f');
                break;
            case 'n':
                output.push_back('\n');
                break;
            case 'r':
                output.push_back('\r');
                break;
            case 't':
                output.push_back('\t');
                break;
            case 'u': {
                std::uint32_t value = 0;
                if (!parse_hex4(value)) {
                    return false;
                }
                if (value >= 0xd800u && value <= 0xdbffu) {
                    if (position_ + 2 > input_.size() || input_[position_] != '\\' ||
                        input_[position_ + 1] != 'u') {
                        return false;
                    }
                    position_ += 2;
                    std::uint32_t low = 0;
                    if (!parse_hex4(low) || low < 0xdc00u || low > 0xdfffu) {
                        return false;
                    }
                    value = 0x10000u + ((value - 0xd800u) << 10u) + (low - 0xdc00u);
                } else if (value >= 0xdc00u && value <= 0xdfffu) {
                    return false;
                }
                append_utf8(output, value);
                break;
            }
            default:
                return false;
            }
            if (output.size() > 4096) {
                return false;
            }
        }
        return false;
    }

    bool parse_scalar(JsonScalar& output) {
        if (position_ >= input_.size()) {
            return false;
        }
        if (input_[position_] == '"') {
            output.kind = JsonScalar::Kind::String;
            return parse_string(output.string_value);
        }
        if (input_.substr(position_, 4) == "true") {
            position_ += 4;
            output.kind = JsonScalar::Kind::Boolean;
            output.boolean_value = true;
            return true;
        }
        if (input_.substr(position_, 5) == "false") {
            position_ += 5;
            output.kind = JsonScalar::Kind::Boolean;
            output.boolean_value = false;
            return true;
        }
        if (input_.substr(position_, 4) == "null") {
            position_ += 4;
            output.kind = JsonScalar::Kind::Null;
            return true;
        }
        const auto start = position_;
        if (input_[position_] == '-') {
            ++position_;
        }
        if (position_ >= input_.size() ||
            !std::isdigit(static_cast<unsigned char>(input_[position_]))) {
            return false;
        }
        if (input_[position_] == '0') {
            ++position_;
        } else {
            while (position_ < input_.size() &&
                   std::isdigit(static_cast<unsigned char>(input_[position_]))) {
                ++position_;
            }
        }
        if (position_ < input_.size() &&
            (input_[position_] == '.' || input_[position_] == 'e' || input_[position_] == 'E')) {
            return false;
        }
        const auto text = input_.substr(start, position_ - start);
        const auto result =
            std::from_chars(text.data(), text.data() + text.size(), output.integer_value);
        if (result.ec != std::errc{} || result.ptr != text.data() + text.size()) {
            return false;
        }
        output.kind = JsonScalar::Kind::Integer;
        return true;
    }

    std::string_view input_;
    std::size_t position_ = 0;
};

} // namespace

std::string json_string(std::string_view value) {
    static constexpr std::array<char, 16> kHex = {'0', '1', '2', '3', '4', '5', '6', '7',
                                                  '8', '9', 'a', 'b', 'c', 'd', 'e', 'f'};
    std::string output;
    output.reserve(value.size() + 2);
    output.push_back('"');
    for (const char character : value) {
        const auto current = static_cast<unsigned char>(character);
        switch (current) {
        case '"':
            output += "\\\"";
            break;
        case '\\':
            output += "\\\\";
            break;
        case '\b':
            output += "\\b";
            break;
        case '\f':
            output += "\\f";
            break;
        case '\n':
            output += "\\n";
            break;
        case '\r':
            output += "\\r";
            break;
        case '\t':
            output += "\\t";
            break;
        default:
            if (current < 0x20u) {
                output += "\\u00";
                output.push_back(kHex[current >> 4u]);
                output.push_back(kHex[current & 0x0fu]);
            } else {
                output.push_back(static_cast<char>(current));
            }
        }
    }
    output.push_back('"');
    return output;
}

std::string base64_encode(const std::uint8_t* data, std::size_t size) {
    static constexpr char kAlphabet[] =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string output;
    output.reserve(((size + 2) / 3) * 4);
    for (std::size_t index = 0; index < size; index += 3) {
        const std::uint32_t first = data[index];
        const std::uint32_t second = index + 1 < size ? data[index + 1] : 0;
        const std::uint32_t third = index + 2 < size ? data[index + 2] : 0;
        const std::uint32_t value = (first << 16u) | (second << 8u) | third;
        output.push_back(kAlphabet[(value >> 18u) & 0x3fu]);
        output.push_back(kAlphabet[(value >> 12u) & 0x3fu]);
        output.push_back(index + 1 < size ? kAlphabet[(value >> 6u) & 0x3fu] : '=');
        output.push_back(index + 2 < size ? kAlphabet[value & 0x3fu] : '=');
    }
    return output;
}

bool parse_flat_json_object(std::string_view input, FlatJsonObject& output,
                            std::string& error_code) noexcept {
    output.clear();
    error_code.clear();
    try {
        if (input.empty() || input.size() > 65536 || !valid_utf8(input) ||
            (input.size() >= 3 && static_cast<unsigned char>(input[0]) == 0xefu &&
             static_cast<unsigned char>(input[1]) == 0xbbu &&
             static_cast<unsigned char>(input[2]) == 0xbfu)) {
            error_code = "invalid_utf8";
            return false;
        }
        Parser parser(input);
        return parser.parse(output, error_code);
    } catch (...) {
        output.clear();
        error_code = "parse_failure";
        return false;
    }
}

} // namespace aibc::app
