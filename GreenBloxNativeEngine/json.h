#pragma once

#include <charconv>
#include <cmath>
#include <cstddef>
#include <map>
#include <stdexcept>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace gbjson {

struct Value {
    using Array = std::vector<Value>;
    using Object = std::map<std::string, Value, std::less<>>;
    using Storage = std::variant<std::nullptr_t, bool, double, std::string, Array, Object>;

    Storage data = nullptr;

    const Value* Find(std::string_view key) const {
        const auto* object = std::get_if<Object>(&data);
        if (!object) return nullptr;
        const auto entry = object->find(key);
        return entry == object->end() ? nullptr : &entry->second;
    }

    const Value* At(size_t index) const {
        const auto* array = std::get_if<Array>(&data);
        return array && index < array->size() ? &(*array)[index] : nullptr;
    }

    std::string_view String() const {
        const auto* text = std::get_if<std::string>(&data);
        return text ? std::string_view(*text) : std::string_view{};
    }

    double Number(double fallback = 0.0) const {
        const auto* number = std::get_if<double>(&data);
        return number && std::isfinite(*number) ? *number : fallback;
    }

    bool IsArray() const { return std::holds_alternative<Array>(data); }
};

class Parser {
public:
    explicit Parser(std::string_view input) : input_(input) {}

    Value Parse() {
        SkipWhitespace();
        Value root = ParseValue();
        SkipWhitespace();
        if (position_ != input_.size()) Fail("Unexpected content after the JSON value");
        return root;
    }

private:
    Value ParseValue() {
        SkipWhitespace();
        if (position_ >= input_.size()) Fail("Unexpected end of input");
        switch (input_[position_]) {
        case '{': return ParseObject();
        case '[': return ParseArray();
        case '"': return Value{ ParseString() };
        case 't': ParseLiteral("true"); return Value{ true };
        case 'f': ParseLiteral("false"); return Value{ false };
        case 'n': ParseLiteral("null"); return Value{ nullptr };
        default: return Value{ ParseNumber() };
        }
    }

    Value ParseObject() {
        Consume('{');
        Value::Object object;
        SkipWhitespace();
        if (TryConsume('}')) return Value{ std::move(object) };
        for (;;) {
            SkipWhitespace();
            if (position_ >= input_.size() || input_[position_] != '"') Fail("Expected an object key");
            std::string key = ParseString();
            SkipWhitespace();
            Consume(':');
            Value value = ParseValue();
            if (!object.emplace(std::move(key), std::move(value)).second) Fail("Duplicate object key");
            SkipWhitespace();
            if (TryConsume('}')) break;
            Consume(',');
        }
        return Value{ std::move(object) };
    }

    Value ParseArray() {
        Consume('[');
        Value::Array array;
        SkipWhitespace();
        if (TryConsume(']')) return Value{ std::move(array) };
        for (;;) {
            array.push_back(ParseValue());
            SkipWhitespace();
            if (TryConsume(']')) break;
            Consume(',');
        }
        return Value{ std::move(array) };
    }

    std::string ParseString() {
        Consume('"');
        std::string result;
        while (position_ < input_.size()) {
            const unsigned char value = static_cast<unsigned char>(input_[position_++]);
            if (value == '"') return result;
            if (value < 0x20) Fail("Unescaped control character in string");
            if (value != '\\') {
                result.push_back(static_cast<char>(value));
                continue;
            }
            if (position_ >= input_.size()) Fail("Incomplete escape sequence");
            switch (input_[position_++]) {
            case '"': result.push_back('"'); break;
            case '\\': result.push_back('\\'); break;
            case '/': result.push_back('/'); break;
            case 'b': result.push_back('\b'); break;
            case 'f': result.push_back('\f'); break;
            case 'n': result.push_back('\n'); break;
            case 'r': result.push_back('\r'); break;
            case 't': result.push_back('\t'); break;
            case 'u': AppendUnicodeEscape(result); break;
            default: Fail("Invalid string escape");
            }
        }
        Fail("Unterminated string");
    }

    void AppendUnicodeEscape(std::string& output) {
        unsigned int codePoint = ReadHexQuad();
        if (codePoint >= 0xD800 && codePoint <= 0xDBFF) {
            if (position_ + 2 > input_.size() || input_[position_] != '\\' || input_[position_ + 1] != 'u') {
                Fail("Missing low surrogate");
            }
            position_ += 2;
            const unsigned int low = ReadHexQuad();
            if (low < 0xDC00 || low > 0xDFFF) Fail("Invalid low surrogate");
            codePoint = 0x10000 + ((codePoint - 0xD800) << 10) + (low - 0xDC00);
        } else if (codePoint >= 0xDC00 && codePoint <= 0xDFFF) {
            Fail("Unexpected low surrogate");
        }

        if (codePoint <= 0x7F) {
            output.push_back(static_cast<char>(codePoint));
        } else if (codePoint <= 0x7FF) {
            output.push_back(static_cast<char>(0xC0 | (codePoint >> 6)));
            output.push_back(static_cast<char>(0x80 | (codePoint & 0x3F)));
        } else if (codePoint <= 0xFFFF) {
            output.push_back(static_cast<char>(0xE0 | (codePoint >> 12)));
            output.push_back(static_cast<char>(0x80 | ((codePoint >> 6) & 0x3F)));
            output.push_back(static_cast<char>(0x80 | (codePoint & 0x3F)));
        } else {
            output.push_back(static_cast<char>(0xF0 | (codePoint >> 18)));
            output.push_back(static_cast<char>(0x80 | ((codePoint >> 12) & 0x3F)));
            output.push_back(static_cast<char>(0x80 | ((codePoint >> 6) & 0x3F)));
            output.push_back(static_cast<char>(0x80 | (codePoint & 0x3F)));
        }
    }

    unsigned int ReadHexQuad() {
        if (position_ + 4 > input_.size()) Fail("Incomplete Unicode escape");
        unsigned int result = 0;
        for (int digit = 0; digit < 4; ++digit) {
            const char ch = input_[position_++];
            result <<= 4;
            if (ch >= '0' && ch <= '9') result |= static_cast<unsigned int>(ch - '0');
            else if (ch >= 'a' && ch <= 'f') result |= static_cast<unsigned int>(ch - 'a' + 10);
            else if (ch >= 'A' && ch <= 'F') result |= static_cast<unsigned int>(ch - 'A' + 10);
            else Fail("Invalid Unicode escape");
        }
        return result;
    }

    double ParseNumber() {
        const size_t start = position_;
        if (TryConsume('-') && position_ >= input_.size()) Fail("Incomplete number");
        if (TryConsume('0')) {
            if (position_ < input_.size() && input_[position_] >= '0' && input_[position_] <= '9') {
                Fail("Leading zero in number");
            }
        } else {
            RequireDigits();
        }
        if (TryConsume('.')) RequireDigits();
        if (TryConsume('e') || TryConsume('E')) {
            if (!TryConsume('+')) TryConsume('-');
            RequireDigits();
        }
        double result = 0;
        const auto parsed = std::from_chars(input_.data() + start, input_.data() + position_, result);
        if (parsed.ec != std::errc{} || parsed.ptr != input_.data() + position_ || !std::isfinite(result)) {
            Fail("Invalid number");
        }
        return result;
    }

    void RequireDigits() {
        const size_t start = position_;
        while (position_ < input_.size() && input_[position_] >= '0' && input_[position_] <= '9') ++position_;
        if (position_ == start) Fail("Expected a digit");
    }

    void ParseLiteral(std::string_view expected) {
        if (input_.substr(position_, expected.size()) != expected) Fail("Invalid literal");
        position_ += expected.size();
    }

    void SkipWhitespace() {
        while (position_ < input_.size()) {
            const char ch = input_[position_];
            if (ch != ' ' && ch != '\t' && ch != '\r' && ch != '\n') break;
            ++position_;
        }
    }

    bool TryConsume(char expected) {
        if (position_ < input_.size() && input_[position_] == expected) {
            ++position_;
            return true;
        }
        return false;
    }

    void Consume(char expected) {
        if (!TryConsume(expected)) Fail(std::string("Expected '") + expected + "'");
    }

    [[noreturn]] void Fail(std::string_view message) const {
        throw std::runtime_error(std::string(message) + " at byte " + std::to_string(position_));
    }

    std::string_view input_;
    size_t position_ = 0;
};

} // namespace gbjson
