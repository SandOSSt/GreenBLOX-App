#pragma once

#include "avatar_definition.h"
#include "json.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace gbavatar {

inline constexpr size_t kMaxEquipmentItems = 6;
inline constexpr size_t kMaxEquipmentModelBytes = 64u * 1024u * 1024u;
inline constexpr size_t kMaxEquipmentPayloadBytes = 64u * 1024u * 1024u;

enum class EquipmentSlot : size_t {
    Hat,
    Face,
    Shirt,
    Pants,
    Accessory,
    Gear,
};

struct EquipmentItem {
    uint64_t id = 0;
    EquipmentSlot slot = EquipmentSlot::Hat;
    PartId attachTo = PartId::Head;
    Vec3 offset{ 0.0f, 0.0f, 0.0f };
    Vec3 rotation{ 0.0f, 0.0f, 0.0f };
    Vec3 scale{ 1.0f, 1.0f, 1.0f };
    std::string color;
    std::string shape;
    std::string gearType;
    std::string modelFormat;
    std::shared_ptr<const std::vector<uint8_t>> modelBytes;
};

struct EquipmentParseResult {
    std::vector<EquipmentItem> items;
    std::vector<std::string> warnings;
};

namespace detail {

inline bool ReadBoundedVector(
    const gbjson::Value* value,
    Vec3& result,
    Vec3 fallback,
    float minimum,
    float maximum,
    bool positive) {
    result = fallback;
    if (!value) return true;
    if (!std::get_if<gbjson::Value::Object>(&value->data)) return false;
    const std::array<std::pair<std::string_view, float*>, 3> components{{
        { "x", &result.x }, { "y", &result.y }, { "z", &result.z }
    }};
    for (const auto& [name, component] : components) {
        const gbjson::Value* entry = value->Find(name);
        if (!entry) continue;
        const double number = entry->Number(std::numeric_limits<double>::quiet_NaN());
        if (!std::isfinite(number) || number < minimum || number > maximum ||
            (positive && number <= 0.0)) {
            return false;
        }
        *component = static_cast<float>(number);
    }
    return true;
}

inline bool DecodeBase64(
    std::string_view encoded,
    std::vector<uint8_t>& bytes,
    size_t maxDecodedBytes) {
    const size_t maxEncodedBytes = ((maxDecodedBytes + 2) / 3) * 4;
    if (encoded.empty() || encoded.size() % 4 != 0 ||
        encoded.size() > maxEncodedBytes) {
        return false;
    }
    const size_t padding = encoded.ends_with("==") ? 2 :
        encoded.ends_with("=") ? 1 : 0;
    const size_t decodedSize = encoded.size() / 4 * 3 - padding;
    if (decodedSize == 0 || decodedSize > maxDecodedBytes) return false;

    const auto decodeCharacter = [](char value) -> int {
        if (value >= 'A' && value <= 'Z') return value - 'A';
        if (value >= 'a' && value <= 'z') return value - 'a' + 26;
        if (value >= '0' && value <= '9') return value - '0' + 52;
        if (value == '+') return 62;
        if (value == '/') return 63;
        return -1;
    };
    bytes.clear();
    bytes.reserve(decodedSize);
    for (size_t offset = 0; offset < encoded.size(); offset += 4) {
        const bool lastBlock = offset + 4 == encoded.size();
        const int a = decodeCharacter(encoded[offset]);
        const int b = decodeCharacter(encoded[offset + 1]);
        const char third = encoded[offset + 2];
        const char fourth = encoded[offset + 3];
        const int c = third == '=' ? 0 : decodeCharacter(third);
        const int d = fourth == '=' ? 0 : decodeCharacter(fourth);
        if (a < 0 || b < 0 || c < 0 || d < 0 ||
            (third == '=' && fourth != '=') ||
            ((third == '=' || fourth == '=') && !lastBlock) ||
            (third == '=' && (b & 0x0F) != 0) ||
            (fourth == '=' && third != '=' && (c & 0x03) != 0)) {
            return false;
        }
        const uint32_t chunk = (static_cast<uint32_t>(a) << 18)
            | (static_cast<uint32_t>(b) << 12)
            | (static_cast<uint32_t>(c) << 6)
            | static_cast<uint32_t>(d);
        bytes.push_back(static_cast<uint8_t>(chunk >> 16));
        if (third != '=') bytes.push_back(static_cast<uint8_t>(chunk >> 8));
        if (fourth != '=') bytes.push_back(static_cast<uint8_t>(chunk));
    }
    return bytes.size() == decodedSize;
}

inline bool ReadSlot(std::string_view value, EquipmentSlot& slot) {
    constexpr std::array<std::pair<std::string_view, EquipmentSlot>, 6> slots{{
        { "hat", EquipmentSlot::Hat },
        { "face", EquipmentSlot::Face },
        { "shirt", EquipmentSlot::Shirt },
        { "pants", EquipmentSlot::Pants },
        { "accessory", EquipmentSlot::Accessory },
        { "gear", EquipmentSlot::Gear },
    }};
    for (const auto& [name, candidate] : slots) {
        if (value == name) {
            slot = candidate;
            return true;
        }
    }
    return false;
}

inline bool ReadAttachment(
    std::string_view value,
    PartId& attachment) {
    if (value.empty()) {
        attachment = PartId::Head;
        return true;
    }
    if (value == "head" || value == "hat") attachment = PartId::Head;
    else if (value == "torso") attachment = PartId::Torso;
    else if (value == "leftArm") attachment = PartId::LeftArm;
    else if (value == "rightArm") attachment = PartId::RightArm;
    else if (value == "leftLeg") attachment = PartId::LeftLeg;
    else if (value == "rightLeg") attachment = PartId::RightLeg;
    else return false;
    return true;
}

inline bool ReadColor(const gbjson::Value* value, std::string& color) {
    if (!value) return true;
    const std::string_view text = value->String();
    if (text.size() != 7 || text[0] != '#') return false;
    for (size_t index = 1; index < text.size(); ++index) {
        const char digit = text[index];
        if (!((digit >= '0' && digit <= '9') ||
            (digit >= 'a' && digit <= 'f') ||
            (digit >= 'A' && digit <= 'F'))) return false;
    }
    color.assign(text);
    return true;
}

inline bool ParseItem(
    const gbjson::Value& value,
    EquipmentItem& item,
    std::string& error,
    size_t maxModelBytes) {
    const gbjson::Value* idValue = value.Find("id");
    const double id = idValue
        ? idValue->Number(std::numeric_limits<double>::quiet_NaN())
        : std::numeric_limits<double>::quiet_NaN();
    const gbjson::Value* typeValue = value.Find("type");
    if (!std::isfinite(id) || id < 1.0 || std::floor(id) != id ||
        id > static_cast<double>(std::numeric_limits<uint32_t>::max()) ||
        !typeValue || !ReadSlot(typeValue->String(), item.slot)) {
        error = "item id or catalog slot is invalid";
        return false;
    }
    item.id = static_cast<uint64_t>(id);

    const gbjson::Value* data = value.Find("data");
    if (!data || !std::get_if<gbjson::Value::Object>(&data->data)) {
        error = "item data must be an object";
        return false;
    }
    const gbjson::Value* attachValue = data->Find("attach");
    if (attachValue && !std::get_if<std::string>(&attachValue->data)) {
        error = "attachment point is invalid";
        return false;
    }
    if (!ReadAttachment(
        attachValue ? attachValue->String() : std::string_view{},
        item.attachTo)) {
        error = "attachment point is unsupported";
        return false;
    }
    if (!ReadBoundedVector(data->Find("offset"), item.offset, {}, -10.0f, 10.0f, false) ||
        !ReadBoundedVector(data->Find("rotation"), item.rotation, {}, -6.2831853f, 6.2831853f, false)) {
        error = "item transform is invalid or out of range";
        return false;
    }
    if (const gbjson::Value* scale = data->Find("scale")) {
        if (const double* uniformScale = std::get_if<double>(&scale->data)) {
            if (!std::isfinite(*uniformScale) || *uniformScale < 0.05 || *uniformScale > 8.0) {
                error = "item scale is invalid or out of range";
                return false;
            }
            item.scale = {
                static_cast<float>(*uniformScale),
                static_cast<float>(*uniformScale),
                static_cast<float>(*uniformScale)
            };
        } else if (!ReadBoundedVector(
            scale, item.scale, { 1.0f, 1.0f, 1.0f }, 0.05f, 8.0f, true)) {
            error = "item scale is invalid or out of range";
            return false;
        }
    }
    if (!ReadColor(data->Find("color"), item.color)) {
        error = "item color must be a #RRGGBB string";
        return false;
    }

    const auto readShortString = [&](std::string_view key, std::string& output) {
        const gbjson::Value* field = data->Find(key);
        if (!field) return true;
        const std::string_view text = field->String();
        if (text.size() > 64 || !std::get_if<std::string>(&field->data)) return false;
        output.assign(text);
        return true;
    };
    if (!readShortString("shape", item.shape) ||
        !readShortString("gearType", item.gearType)) {
        error = "item shape metadata is invalid";
        return false;
    }

    const gbjson::Value* modelData = data->Find("modelData");
    const gbjson::Value* modelFormat = data->Find("modelFormat");
    if (modelData || modelFormat) {
        if (!modelData || !modelFormat ||
            !std::get_if<std::string>(&modelData->data) ||
            !std::get_if<std::string>(&modelFormat->data)) {
            error = "model format and base64 model data must both be strings";
            return false;
        }
        item.modelFormat.assign(modelFormat->String());
        if (item.modelFormat != "glb" && item.modelFormat != "gltf") {
            error = "only self-contained GLB and glTF catalog models are supported";
            return false;
        }
        std::vector<uint8_t> decoded;
        if (!DecodeBase64(
            modelData->String(),
            decoded,
            std::min(maxModelBytes, kMaxEquipmentModelBytes))) {
            error = "model data is invalid base64 or exceeds the remaining 64 MiB payload limit";
            return false;
        }
        item.modelBytes = std::make_shared<const std::vector<uint8_t>>(std::move(decoded));
    }
    return true;
}

} // namespace detail

inline EquipmentParseResult ParseEquipment(const gbjson::Value* value) {
    EquipmentParseResult result;
    if (!value) return result;
    if (!std::get_if<gbjson::Value::Object>(&value->data)) {
        result.warnings.push_back("equipment payload must be an object");
        return result;
    }
    const gbjson::Value* version = value->Find("version");
    const gbjson::Value* items = value->Find("items");
    if (!version || version->Number(-1.0) != 1.0 || !items || !items->IsArray()) {
        result.warnings.push_back("equipment payload has an unsupported version or invalid items array");
        return result;
    }
    const auto& itemArray = std::get<gbjson::Value::Array>(items->data);
    std::array<bool, 6> occupiedSlots{};
    size_t totalModelBytes = 0;
    const size_t itemCount = std::min(itemArray.size(), kMaxEquipmentItems);
    for (size_t index = 0; index < itemCount; ++index) {
        EquipmentItem item;
        std::string error;
        const size_t remainingModelBytes =
            kMaxEquipmentPayloadBytes - totalModelBytes;
        if (!detail::ParseItem(itemArray[index], item, error, remainingModelBytes)) {
            result.warnings.push_back(
                "equipment item " + std::to_string(index) + " skipped: " + error);
            continue;
        }
        const size_t slot = static_cast<size_t>(item.slot);
        if (occupiedSlots[slot]) {
            result.warnings.push_back(
                "equipment item " + std::to_string(index) + " skipped: duplicate catalog slot");
            continue;
        }
        occupiedSlots[slot] = true;
        if (item.modelBytes) totalModelBytes += item.modelBytes->size();
        result.items.push_back(std::move(item));
    }
    if (itemArray.size() > kMaxEquipmentItems) {
        result.warnings.push_back("equipment items beyond the six catalog slots were ignored");
    }
    return result;
}

} // namespace gbavatar
