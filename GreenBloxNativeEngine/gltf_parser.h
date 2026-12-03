#pragma once

#include "json.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <functional>
#include <initializer_list>
#include <limits>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

namespace gbglb {

constexpr size_t kMaxFileBytes = 64u * 1024u * 1024u;
constexpr size_t kMaxOutputVertices = 500000;
constexpr size_t kMaxCollisionBoxes = 4096;
constexpr size_t kMaxNodeDepth = 1024;

struct Vertex {
    float position[3] = {};
    float normal[3] = {};
    float color[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
    float texCoord[2] = {};
};

struct CollisionBox {
    float minimum[3] = {};
    float maximum[3] = {};
};

struct EmbeddedImage {
    std::vector<uint8_t> bytes;
    std::string mimeType;
};

struct MaterialSection {
    size_t firstVertex = 0;
    size_t vertexCount = 0;
    size_t firstIndex = 0;
    size_t indexCount = 0;
    size_t baseColorImageIndex = std::numeric_limits<size_t>::max();
};

struct Mesh {
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    std::vector<CollisionBox> collisionBoxes;
    std::vector<MaterialSection> materialSections;
    std::vector<EmbeddedImage> materialImages;
    std::vector<uint8_t> baseColorImage;
    std::string baseColorMimeType;
    std::vector<std::string> warnings;
};

namespace detail {

inline void Fail(std::string_view message) {
    throw std::runtime_error(std::string(message));
}

inline uint32_t ReadU32(const uint8_t* bytes) {
    return static_cast<uint32_t>(bytes[0])
        | (static_cast<uint32_t>(bytes[1]) << 8)
        | (static_cast<uint32_t>(bytes[2]) << 16)
        | (static_cast<uint32_t>(bytes[3]) << 24);
}

inline uint16_t ReadU16(const uint8_t* bytes) {
    return static_cast<uint16_t>(bytes[0])
        | static_cast<uint16_t>(static_cast<uint16_t>(bytes[1]) << 8);
}

inline uint32_t RequiredUInt(const gbjson::Value& value, std::string_view field) {
    const gbjson::Value* entry = value.Find(field);
    if (!entry) Fail(std::string("Missing ") + std::string(field));
    const double number = entry->Number(std::numeric_limits<double>::quiet_NaN());
    if (!std::isfinite(number) || number < 0 || number > UINT32_MAX || std::floor(number) != number) {
        Fail(std::string("Invalid integer for ") + std::string(field));
    }
    return static_cast<uint32_t>(number);
}

inline uint32_t OptionalUInt(const gbjson::Value& value, std::string_view field, uint32_t fallback) {
    const gbjson::Value* entry = value.Find(field);
    if (!entry) return fallback;
    const double number = entry->Number(std::numeric_limits<double>::quiet_NaN());
    if (!std::isfinite(number) || number < 0 || number > UINT32_MAX || std::floor(number) != number) {
        Fail(std::string("Invalid integer for ") + std::string(field));
    }
    return static_cast<uint32_t>(number);
}

inline const gbjson::Value::Array& RequireArray(const gbjson::Value* value, std::string_view name) {
    if (!value || !value->IsArray()) Fail(std::string("Missing or invalid ") + std::string(name));
    return std::get<gbjson::Value::Array>(value->data);
}

struct BufferView {
    size_t offset = 0;
    size_t length = 0;
    size_t stride = 0;
};

struct AccessorData {
    const uint8_t* bytes = nullptr;
    size_t stride = 0;
    uint32_t count = 0;
};

using Matrix4 = std::array<double, 16>;

inline Matrix4 IdentityMatrix() {
    return { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 };
}

inline double ReadJsonNumber(const gbjson::Value& value, std::string_view field) {
    const double number = value.Number(std::numeric_limits<double>::quiet_NaN());
    if (!std::isfinite(number)) Fail(std::string("Invalid number in node ") + std::string(field));
    return number;
}

inline std::vector<double> ReadNumberArray(
    const gbjson::Value& value, size_t expectedSize, std::string_view field) {
    if (!value.IsArray()) Fail(std::string("Node ") + std::string(field) + " must be an array");
    const auto& array = std::get<gbjson::Value::Array>(value.data);
    if (array.size() != expectedSize) Fail(std::string("Invalid node ") + std::string(field) + " length");
    std::vector<double> result;
    result.reserve(array.size());
    for (const gbjson::Value& item : array) result.push_back(ReadJsonNumber(item, field));
    return result;
}

inline Matrix4 NodeTransform(const gbjson::Value& node) {
    if (const gbjson::Value* matrixValue = node.Find("matrix")) {
        if (node.Find("translation") || node.Find("rotation") || node.Find("scale")) {
            Fail("Node matrix cannot be combined with TRS properties");
        }
        const std::vector<double> values = ReadNumberArray(*matrixValue, 16, "matrix");
        Matrix4 result{};
        for (size_t row = 0; row < 4; ++row) {
            for (size_t column = 0; column < 4; ++column) {
                result[row * 4 + column] = values[column * 4 + row];
            }
        }
        if (result[12] != 0 || result[13] != 0 || result[14] != 0 || result[15] != 1) {
            Fail("Node matrix must be affine");
        }
        return result;
    }

    std::array<double, 3> translation = { 0, 0, 0 };
    std::array<double, 3> scale = { 1, 1, 1 };
    std::array<double, 4> rotation = { 0, 0, 0, 1 };
    if (const gbjson::Value* value = node.Find("translation")) {
        const std::vector<double> numbers = ReadNumberArray(*value, 3, "translation");
        std::copy(numbers.begin(), numbers.end(), translation.begin());
    }
    if (const gbjson::Value* value = node.Find("scale")) {
        const std::vector<double> numbers = ReadNumberArray(*value, 3, "scale");
        std::copy(numbers.begin(), numbers.end(), scale.begin());
    }
    if (const gbjson::Value* value = node.Find("rotation")) {
        const std::vector<double> numbers = ReadNumberArray(*value, 4, "rotation");
        std::copy(numbers.begin(), numbers.end(), rotation.begin());
        const double length = std::sqrt(rotation[0] * rotation[0] + rotation[1] * rotation[1]
            + rotation[2] * rotation[2] + rotation[3] * rotation[3]);
        if (!std::isfinite(length) || length == 0) Fail("Invalid node rotation quaternion");
        for (double& component : rotation) component /= length;
    }

    const double x = rotation[0];
    const double y = rotation[1];
    const double z = rotation[2];
    const double w = rotation[3];
    Matrix4 result = IdentityMatrix();
    result[0] = 1 - 2 * (y * y + z * z);
    result[1] = 2 * (x * y - z * w);
    result[2] = 2 * (x * z + y * w);
    result[4] = 2 * (x * y + z * w);
    result[5] = 1 - 2 * (x * x + z * z);
    result[6] = 2 * (y * z - x * w);
    result[8] = 2 * (x * z - y * w);
    result[9] = 2 * (y * z + x * w);
    result[10] = 1 - 2 * (x * x + y * y);
    for (size_t row = 0; row < 3; ++row) {
        result[row * 4] *= scale[0];
        result[row * 4 + 1] *= scale[1];
        result[row * 4 + 2] *= scale[2];
    }
    result[3] = translation[0];
    result[7] = translation[1];
    result[11] = translation[2];
    return result;
}

inline Matrix4 Multiply(const Matrix4& left, const Matrix4& right) {
    Matrix4 result{};
    for (size_t row = 0; row < 4; ++row) {
        for (size_t column = 0; column < 4; ++column) {
            for (size_t k = 0; k < 4; ++k) {
                result[row * 4 + column] += left[row * 4 + k] * right[k * 4 + column];
            }
            if (!std::isfinite(result[row * 4 + column])) Fail("Node world transform is not finite");
        }
    }
    return result;
}

inline void ApplyTransform(
    Mesh& mesh, size_t firstVertex, size_t firstIndex, const Matrix4& matrix) {
    const double a = matrix[0], b = matrix[1], c = matrix[2];
    const double d = matrix[4], e = matrix[5], f = matrix[6];
    const double g = matrix[8], h = matrix[9], i = matrix[10];
    const double cofactors[9] = {
        e * i - f * h, f * g - d * i, d * h - e * g,
        c * h - b * i, a * i - c * g, b * g - a * h,
        b * f - c * e, c * d - a * f, a * e - b * d
    };
    const double determinant = a * cofactors[0] + b * cofactors[1] + c * cofactors[2];
    if (!std::isfinite(determinant) || determinant == 0) Fail("Node transform has a singular normal matrix");
    if (determinant < 0) {
        for (size_t index = firstIndex; index + 2 < mesh.indices.size(); index += 3) {
            std::swap(mesh.indices[index + 1], mesh.indices[index + 2]);
        }
    }
    for (size_t vertexIndex = firstVertex; vertexIndex < mesh.vertices.size(); ++vertexIndex) {
        Vertex& vertex = mesh.vertices[vertexIndex];
        const double x = vertex.position[0], y = vertex.position[1], z = vertex.position[2];
        const double position[3] = {
            matrix[0] * x + matrix[1] * y + matrix[2] * z + matrix[3],
            matrix[4] * x + matrix[5] * y + matrix[6] * z + matrix[7],
            matrix[8] * x + matrix[9] * y + matrix[10] * z + matrix[11]
        };
        for (double component : position) {
            if (!std::isfinite(component) || std::abs(component) > std::numeric_limits<float>::max()) {
                Fail("Transformed position is outside float32 range");
            }
        }
        for (size_t component = 0; component < 3; ++component) {
            vertex.position[component] = static_cast<float>(position[component]);
        }

        const double nx = vertex.normal[0], ny = vertex.normal[1], nz = vertex.normal[2];
        double transformedNormal[3] = {
            (cofactors[0] * nx + cofactors[1] * ny + cofactors[2] * nz) / determinant,
            (cofactors[3] * nx + cofactors[4] * ny + cofactors[5] * nz) / determinant,
            (cofactors[6] * nx + cofactors[7] * ny + cofactors[8] * nz) / determinant
        };
        const double length = std::sqrt(transformedNormal[0] * transformedNormal[0]
            + transformedNormal[1] * transformedNormal[1] + transformedNormal[2] * transformedNormal[2]);
        if (!std::isfinite(length)) Fail("Transformed normal is not finite");
        if (length > 0) {
            for (size_t component = 0; component < 3; ++component) {
                vertex.normal[component] = static_cast<float>(transformedNormal[component] / length);
            }
        }
    }
}

inline AccessorData GetAccessor(
    const gbjson::Value::Array& accessors,
    const std::vector<BufferView>& views,
    const std::vector<uint8_t>& binary,
    size_t accessorIndex,
    std::string_view expectedType,
    uint32_t expectedComponentType,
    uint32_t expectedComponents) {
    if (accessorIndex >= accessors.size()) Fail("Accessor index is out of range");
    const gbjson::Value& accessor = accessors[accessorIndex];
    if (accessor.Find("sparse")) Fail("Sparse accessors are not supported");

    const uint32_t viewIndex = RequiredUInt(accessor, "bufferView");
    if (viewIndex >= views.size()) Fail("Accessor bufferView index is out of range");
    const uint32_t componentType = RequiredUInt(accessor, "componentType");
    if (componentType != expectedComponentType) Fail("Unsupported accessor componentType");
    const gbjson::Value* typeValue = accessor.Find("type");
    if (!typeValue || typeValue->String() != expectedType) Fail("Unsupported accessor type");

    const uint32_t count = RequiredUInt(accessor, "count");
    if (count == 0) Fail("Accessor count must be greater than zero");
    const uint32_t byteOffset = OptionalUInt(accessor, "byteOffset", 0);
    const size_t componentSize = componentType == 5121 ? 1 : componentType == 5123 ? 2 : 4;
    const size_t elementSize = componentSize * expectedComponents;
    const BufferView& view = views[viewIndex];
    const size_t stride = view.stride ? view.stride : elementSize;
    if (stride < elementSize || stride % componentSize != 0) Fail("Invalid accessor byteStride");
    if (byteOffset % componentSize != 0) Fail("Misaligned accessor byteOffset");
    if (byteOffset > view.length) Fail("Accessor byteOffset exceeds bufferView");
    const size_t remaining = view.length - byteOffset;
    if (remaining < elementSize || static_cast<size_t>(count - 1) > (remaining - elementSize) / stride) {
        Fail("Accessor data exceeds bufferView");
    }
    const size_t required = static_cast<size_t>(count - 1) * stride + elementSize;
    if ((view.offset + byteOffset) % componentSize != 0) Fail("Misaligned accessor data");
    if (view.offset + byteOffset > binary.size() || required > binary.size() - (view.offset + byteOffset)) {
        Fail("Accessor data exceeds binary chunk");
    }
    return { binary.data() + view.offset + byteOffset, stride, count };
}

inline float ReadFloat(const uint8_t* bytes) {
    float value = 0;
    std::memcpy(&value, bytes, sizeof(value));
    if (!std::isfinite(value)) Fail("Non-finite floating point accessor value");
    return value;
}

inline void GenerateNormals(Mesh& mesh, size_t firstVertex, size_t firstIndex) {
    std::vector<double> accumulated((mesh.vertices.size() - firstVertex) * 3, 0.0);
    for (size_t i = firstIndex; i + 2 < mesh.indices.size(); i += 3) {
        const Vertex& a = mesh.vertices[mesh.indices[i]];
        const Vertex& b = mesh.vertices[mesh.indices[i + 1]];
        const Vertex& c = mesh.vertices[mesh.indices[i + 2]];
        const double abx = static_cast<double>(b.position[0]) - a.position[0];
        const double aby = static_cast<double>(b.position[1]) - a.position[1];
        const double abz = static_cast<double>(b.position[2]) - a.position[2];
        const double acx = static_cast<double>(c.position[0]) - a.position[0];
        const double acy = static_cast<double>(c.position[1]) - a.position[1];
        const double acz = static_cast<double>(c.position[2]) - a.position[2];
        const double normal[3] = {
            aby * acz - abz * acy,
            abz * acx - abx * acz,
            abx * acy - aby * acx
        };
        for (size_t corner = 0; corner < 3; ++corner) {
            const size_t vertexIndex = mesh.indices[i + corner] - firstVertex;
            for (size_t component = 0; component < 3; ++component) {
                accumulated[vertexIndex * 3 + component] += normal[component];
            }
        }
    }
    for (size_t i = firstVertex; i < mesh.vertices.size(); ++i) {
        Vertex& vertex = mesh.vertices[i];
        const size_t offset = (i - firstVertex) * 3;
        const double length = std::sqrt(accumulated[offset] * accumulated[offset]
            + accumulated[offset + 1] * accumulated[offset + 1]
            + accumulated[offset + 2] * accumulated[offset + 2]);
        if (length > 0 && std::isfinite(length)) {
            for (size_t component = 0; component < 3; ++component) {
                vertex.normal[component] = static_cast<float>(accumulated[offset + component] / length);
            }
        }
    }
}

struct EmbeddedDataUri {
    std::string mimeType;
    std::vector<uint8_t> bytes;
};

inline EmbeddedDataUri DecodeBase64DataUri(
    std::string_view uri,
    std::initializer_list<std::string_view> allowedMimeTypes) {
    if (!uri.starts_with("data:")) Fail("Expected an embedded data URI");
    const size_t comma = uri.find(',');
    if (comma == std::string_view::npos) Fail("Embedded data URI is missing its payload separator");
    const std::string_view metadata = uri.substr(5, comma - 5);
    constexpr std::string_view base64Suffix = ";base64";
    if (!metadata.ends_with(base64Suffix)) {
        Fail("Embedded data URI must use base64 encoding");
    }
    const std::string_view mimeType = metadata.substr(
        0, metadata.size() - base64Suffix.size());
    if (std::find(allowedMimeTypes.begin(), allowedMimeTypes.end(), mimeType) ==
        allowedMimeTypes.end()) {
        Fail("Embedded data URI has an unsupported MIME type");
    }

    const std::string_view encoded = uri.substr(comma + 1);
    if (encoded.empty() || encoded.size() % 4 != 0) {
        Fail("Embedded data URI has invalid base64 length");
    }
    const size_t padding = encoded.ends_with("==") ? 2 :
        encoded.ends_with("=") ? 1 : 0;
    const size_t decodedLength = encoded.size() / 4 * 3 - padding;
    if (decodedLength > kMaxFileBytes) {
        Fail("Embedded data URI exceeds the 64 MiB decoded data limit");
    }

    auto decodeCharacter = [](char value) -> int {
        if (value >= 'A' && value <= 'Z') return value - 'A';
        if (value >= 'a' && value <= 'z') return value - 'a' + 26;
        if (value >= '0' && value <= '9') return value - '0' + 52;
        if (value == '+') return 62;
        if (value == '/') return 63;
        return -1;
    };
    EmbeddedDataUri result;
    result.mimeType = std::string(mimeType);
    result.bytes.reserve(decodedLength);
    for (size_t offset = 0; offset < encoded.size(); offset += 4) {
        const bool lastBlock = offset + 4 == encoded.size();
        const int a = decodeCharacter(encoded[offset]);
        const int b = decodeCharacter(encoded[offset + 1]);
        const char third = encoded[offset + 2];
        const char fourth = encoded[offset + 3];
        if (a < 0 || b < 0) Fail("Embedded data URI contains invalid base64 characters");
        const int c = third == '=' ? 0 : decodeCharacter(third);
        const int d = fourth == '=' ? 0 : decodeCharacter(fourth);
        if (c < 0 || d < 0 || (third == '=' && fourth != '=') ||
            ((third == '=' || fourth == '=') && !lastBlock)) {
            Fail("Embedded data URI contains invalid base64 padding");
        }
        if (third == '=' && (b & 0x0F) != 0) {
            Fail("Embedded data URI contains non-canonical base64 padding");
        }
        if (fourth == '=' && third != '=' && (c & 0x03) != 0) {
            Fail("Embedded data URI contains non-canonical base64 padding");
        }
        const uint32_t chunk = (static_cast<uint32_t>(a) << 18)
            | (static_cast<uint32_t>(b) << 12)
            | (static_cast<uint32_t>(c) << 6)
            | static_cast<uint32_t>(d);
        result.bytes.push_back(static_cast<uint8_t>(chunk >> 16));
        if (third != '=') result.bytes.push_back(static_cast<uint8_t>(chunk >> 8));
        if (fourth != '=') result.bytes.push_back(static_cast<uint8_t>(chunk));
    }
    if (result.bytes.size() != decodedLength) {
        Fail("Embedded data URI has invalid base64 padding");
    }
    return result;
}

} // namespace detail

inline Mesh ParseGlb(const std::vector<uint8_t>& file) {
    using namespace detail;
    if (file.size() > kMaxFileBytes) Fail("GLB exceeds 64 MiB file limit");
    if (file.size() < 12) Fail("Truncated GLB header");
    if (ReadU32(file.data()) != 0x46546C67) Fail("Invalid GLB magic");
    if (ReadU32(file.data() + 4) != 2) Fail("Unsupported GLB version");
    const uint32_t declaredLength = ReadU32(file.data() + 8);
    if (declaredLength != file.size()) Fail("GLB declared length does not match file size");

    const uint8_t* jsonBytes = nullptr;
    size_t jsonLength = 0;
    const uint8_t* binBytes = nullptr;
    size_t binLength = 0;
    size_t offset = 12;
    bool firstChunk = true;
    while (offset < file.size()) {
        if (file.size() - offset < 8) Fail("Truncated GLB chunk header");
        const uint32_t chunkLength = ReadU32(file.data() + offset);
        const uint32_t chunkType = ReadU32(file.data() + offset + 4);
        offset += 8;
        if (chunkLength % 4 != 0) Fail("GLB chunk length is not 4-byte aligned");
        if (chunkLength > file.size() - offset) Fail("Truncated GLB chunk data");
        if (firstChunk && chunkType != 0x4E4F534A) Fail("GLB JSON chunk must be first");
        firstChunk = false;
        if (chunkType == 0x4E4F534A) {
            if (jsonBytes) Fail("Duplicate GLB JSON chunk");
            jsonBytes = file.data() + offset;
            jsonLength = chunkLength;
        } else if (chunkType == 0x004E4942) {
            if (binBytes) Fail("Duplicate GLB BIN chunk");
            binBytes = file.data() + offset;
            binLength = chunkLength;
        }
        offset += chunkLength;
    }
    if (!jsonBytes) Fail("Missing GLB JSON chunk");
    if (!binBytes) Fail("Missing GLB BIN chunk");

    const gbjson::Value root = gbjson::Parser(std::string_view(
        reinterpret_cast<const char*>(jsonBytes), jsonLength)).Parse();
    const gbjson::Value* asset = root.Find("asset");
    const gbjson::Value* assetVersion = asset ? asset->Find("version") : nullptr;
    if (!assetVersion || assetVersion->String() != "2.0") Fail("Only glTF asset version 2.0 is supported");
    const auto& buffers = RequireArray(root.Find("buffers"), "buffers");
    if (buffers.size() != 1) Fail("GLB must contain exactly one embedded buffer");
    const uint32_t declaredBufferLength = RequiredUInt(buffers[0], "byteLength");
    std::vector<uint8_t> binary;
    if (const gbjson::Value* uriValue = buffers[0].Find("uri")) {
        const std::string_view uri = uriValue->String();
        if (!uri.starts_with("data:")) {
            Fail("External glTF buffers are not supported");
        }
        if (binLength != 0) Fail("A data URI buffer cannot be combined with a GLB BIN chunk");
        const EmbeddedDataUri embedded = DecodeBase64DataUri(
            uri, { "application/octet-stream", "application/gltf-buffer" });
        if (declaredBufferLength != embedded.bytes.size()) {
            Fail("Data URI buffer byteLength does not match its decoded data");
        }
        binary = embedded.bytes;
    } else {
        if (declaredBufferLength > binLength || binLength - declaredBufferLength > 3) {
            Fail("GLB BIN chunk length does not match buffer byteLength");
        }
        binary.assign(binBytes, binBytes + declaredBufferLength);
    }

    const auto& viewValues = RequireArray(root.Find("bufferViews"), "bufferViews");
    std::vector<BufferView> views;
    views.reserve(viewValues.size());
    for (const gbjson::Value& value : viewValues) {
        if (OptionalUInt(value, "buffer", 0) != 0) Fail("bufferView references an unsupported buffer");
        const size_t viewOffset = OptionalUInt(value, "byteOffset", 0);
        const size_t viewLength = RequiredUInt(value, "byteLength");
        if (viewOffset > binary.size() || viewLength > binary.size() - viewOffset) {
            Fail("bufferView exceeds GLB BIN buffer");
        }
        const size_t stride = OptionalUInt(value, "byteStride", 0);
        if (stride && (stride < 4 || stride > 252 || stride % 4 != 0)) {
            Fail("Invalid bufferView byteStride");
        }
        views.push_back({ viewOffset, viewLength, stride });
    }

    const auto& accessors = RequireArray(root.Find("accessors"), "accessors");
    for (const gbjson::Value& accessor : accessors) {
        if (accessor.Find("sparse")) Fail("Sparse accessors are not supported");
        if (accessor.Find("bufferView")) {
            const uint32_t viewIndex = RequiredUInt(accessor, "bufferView");
            if (viewIndex >= views.size()) Fail("Accessor bufferView index is out of range");
        }
    }
    const auto& meshes = RequireArray(root.Find("meshes"), "meshes");
    const auto& nodes = RequireArray(root.Find("nodes"), "nodes");
    const auto& scenes = RequireArray(root.Find("scenes"), "scenes");
    if (scenes.empty()) Fail("glTF must contain at least one scene");

    auto ReadIndex = [](const gbjson::Value& value, std::string_view description) {
        const double number = value.Number(std::numeric_limits<double>::quiet_NaN());
        if (!std::isfinite(number) || number < 0 || number > UINT32_MAX || std::floor(number) != number) {
            Fail(std::string("Invalid ") + std::string(description) + " index");
        }
        return static_cast<size_t>(number);
    };

    std::vector<size_t> textureImageSources;
    if (const gbjson::Value* textureValues = root.Find("textures")) {
        if (!textureValues->IsArray()) Fail("GLB textures must be an array");
        const auto& textures = std::get<gbjson::Value::Array>(textureValues->data);
        textureImageSources.reserve(textures.size());
        for (const gbjson::Value& texture : textures) {
            textureImageSources.push_back(RequiredUInt(texture, "source"));
        }
    }

    struct ImageInfo {
        size_t bufferView = std::numeric_limits<size_t>::max();
        std::string mimeType;
        std::vector<uint8_t> dataUriBytes;
        bool externalUri = false;
    };
    std::vector<ImageInfo> images;
    if (const gbjson::Value* imageValues = root.Find("images")) {
        if (!imageValues->IsArray()) Fail("GLB images must be an array");
        const auto& imageEntries = std::get<gbjson::Value::Array>(imageValues->data);
        images.reserve(imageEntries.size());
        for (const gbjson::Value& image : imageEntries) {
            const gbjson::Value* uri = image.Find("uri");
            const gbjson::Value* view = image.Find("bufferView");
            if (!uri && !view) Fail("GLB image must specify uri or bufferView");
            if (uri && view) Fail("GLB image cannot specify both uri and bufferView");
            ImageInfo info;
            if (view) {
                info.bufferView = ReadIndex(*view, "image bufferView");
                if (info.bufferView >= views.size()) {
                    Fail("Image bufferView index is out of range");
                }
                const gbjson::Value* mimeType = image.Find("mimeType");
                if (!mimeType || mimeType->String().empty()) {
                    Fail("Embedded GLB image is missing mimeType");
                }
                info.mimeType = std::string(mimeType->String());
            } else if (uri->String().starts_with("data:")) {
                const EmbeddedDataUri embedded = DecodeBase64DataUri(
                    uri->String(), { "image/png", "image/jpeg" });
                info.mimeType = embedded.mimeType;
                info.dataUriBytes = embedded.bytes;
            } else {
                info.externalUri = true;
            }
            images.push_back(std::move(info));
        }
    }

    std::vector<std::array<float, 4>> materialBaseColors;
    std::vector<size_t> materialBaseColorImageIndices;
    if (const gbjson::Value* materialValues = root.Find("materials")) {
        if (!materialValues->IsArray()) Fail("GLB materials must be an array");
        const auto& materials = std::get<gbjson::Value::Array>(materialValues->data);
        materialBaseColors.reserve(materials.size());
        materialBaseColorImageIndices.reserve(materials.size());
        for (const gbjson::Value& material : materials) {
            std::array<float, 4> color{ 1.0f, 1.0f, 1.0f, 1.0f };
            size_t baseColorImageIndex = std::numeric_limits<size_t>::max();
            const gbjson::Value* pbr = material.Find("pbrMetallicRoughness");
            const gbjson::Value* factor = pbr ? pbr->Find("baseColorFactor") : nullptr;
            const gbjson::Value* textureInfo = pbr ? pbr->Find("baseColorTexture") : nullptr;
            if (textureInfo) {
                const size_t textureIndex = RequiredUInt(*textureInfo, "index");
                if (textureIndex >= textureImageSources.size()) {
                    Fail("baseColorTexture index is out of range");
                }
                const gbjson::Value* texCoord = textureInfo->Find("texCoord");
                if (texCoord && RequiredUInt(*textureInfo, "texCoord") != 0) {
                    Fail("Only TEXCOORD_0 base color textures are supported");
                }
                const size_t imageIndex = textureImageSources[textureIndex];
                if (imageIndex >= images.size()) {
                    Fail("Texture image source index is out of range");
                }
                baseColorImageIndex = imageIndex;
            }
            if (factor) {
                if (!factor->IsArray()) Fail("baseColorFactor must be an array");
                const auto& components = std::get<gbjson::Value::Array>(factor->data);
                if (components.size() != color.size()) {
                    Fail("baseColorFactor must contain four components");
                }
                for (size_t component = 0; component < color.size(); ++component) {
                    const double number = components[component].Number(
                        std::numeric_limits<double>::quiet_NaN());
                    if (!std::isfinite(number) || number < 0.0 || number > 1.0) {
                        Fail("baseColorFactor components must be finite values from zero to one");
                    }
                    color[component] = static_cast<float>(number);
                }
            }
            materialBaseColors.push_back(color);
            materialBaseColorImageIndices.push_back(baseColorImageIndex);
        }
    }

    std::vector<Matrix4> localTransforms;
    std::vector<std::vector<size_t>> children(nodes.size());
    std::vector<size_t> nodeMeshes(nodes.size(), std::numeric_limits<size_t>::max());
    std::vector<bool> collisionNodes(nodes.size(), false);
    localTransforms.reserve(nodes.size());
    for (size_t nodeIndex = 0; nodeIndex < nodes.size(); ++nodeIndex) {
        const gbjson::Value& node = nodes[nodeIndex];
        localTransforms.push_back(NodeTransform(node));
        if (const gbjson::Value* nameValue = node.Find("name")) {
            const std::string_view name = nameValue->String();
            collisionNodes[nodeIndex] = name.starts_with("COL_") || name.starts_with("UCX_");
        }
        if (const gbjson::Value* meshValue = node.Find("mesh")) {
            nodeMeshes[nodeIndex] = ReadIndex(*meshValue, "node mesh");
            if (nodeMeshes[nodeIndex] >= meshes.size()) Fail("Node mesh index is out of range");
        }
        if (const gbjson::Value* childValues = node.Find("children")) {
            const auto& childArray = RequireArray(childValues, "node children");
            for (const gbjson::Value& childValue : childArray) {
                const size_t childIndex = ReadIndex(childValue, "node child");
                if (childIndex >= nodes.size()) Fail("Node child index is out of range");
                children[nodeIndex].push_back(childIndex);
            }
        }
    }

    std::vector<std::vector<size_t>> sceneRoots(scenes.size());
    for (size_t sceneIndex = 0; sceneIndex < scenes.size(); ++sceneIndex) {
        if (const gbjson::Value* rootValues = scenes[sceneIndex].Find("nodes")) {
            const auto& rootArray = RequireArray(rootValues, "scene nodes");
            for (const gbjson::Value& rootValue : rootArray) {
                const size_t rootNode = ReadIndex(rootValue, "scene node");
                if (rootNode >= nodes.size()) Fail("Scene node index is out of range");
                sceneRoots[sceneIndex].push_back(rootNode);
            }
        }
    }

    std::vector<uint8_t> visitState(nodes.size(), 0);
    std::function<void(size_t, size_t)> validateAcyclic = [&](size_t nodeIndex, size_t depth) {
        if (depth > kMaxNodeDepth) Fail("glTF node graph exceeds maximum depth");
        if (visitState[nodeIndex] == 1) Fail("Cycle detected in glTF node graph");
        if (visitState[nodeIndex] == 2) return;
        visitState[nodeIndex] = 1;
        for (size_t childIndex : children[nodeIndex]) validateAcyclic(childIndex, depth + 1);
        visitState[nodeIndex] = 2;
    };
    for (size_t nodeIndex = 0; nodeIndex < nodes.size(); ++nodeIndex) validateAcyclic(nodeIndex, 0);

    const size_t activeScene = OptionalUInt(root, "scene", 0);
    if (activeScene >= scenes.size()) Fail("Default scene index is out of range");
    Mesh result;
    result.materialImages.resize(images.size());
    auto appendMesh = [&](size_t meshIndex, const Matrix4& worldTransform, bool collisionOnly) {
        Mesh collisionGeometry;
        Mesh& target = collisionOnly ? collisionGeometry : result;
        const gbjson::Value& meshValue = meshes[meshIndex];
        const auto& primitives = RequireArray(meshValue.Find("primitives"), "mesh primitives");
        for (const gbjson::Value& primitive : primitives) {
            const uint32_t mode = OptionalUInt(primitive, "mode", 4);
            if (mode > 6) Fail("Invalid glTF primitive mode");
            if (mode <= 3) {
                result.warnings.push_back(
                    "Skipped non-surface glTF primitive mode " + std::to_string(mode) +
                    "; Native Engine renders triangle primitives only.");
                continue;
            }
            std::array<float, 4> materialColor{ 1.0f, 1.0f, 1.0f, 1.0f };
            size_t baseColorImageIndex = std::numeric_limits<size_t>::max();
            if (const gbjson::Value* material = primitive.Find("material")) {
                const size_t materialIndex = ReadIndex(*material, "primitive material");
                if (materialIndex >= materialBaseColors.size()) {
                    Fail("Primitive material index is out of range");
                }
                materialColor = materialBaseColors[materialIndex];
                baseColorImageIndex = materialBaseColorImageIndices[materialIndex];
            }
            const gbjson::Value* attributes = primitive.Find("attributes");
            if (!attributes) Fail("Missing primitive attributes");
            const gbjson::Value* positionIndex = attributes->Find("POSITION");
            if (!positionIndex) Fail("POSITION attribute is required");
            const double positionIndexNumber = positionIndex->Number(std::numeric_limits<double>::quiet_NaN());
            if (!std::isfinite(positionIndexNumber) || positionIndexNumber < 0
                || std::floor(positionIndexNumber) != positionIndexNumber
                || positionIndexNumber > UINT32_MAX) Fail("Invalid POSITION accessor index");
            const size_t baseVertex = target.vertices.size();
            const size_t baseIndex = target.indices.size();
            const AccessorData positions = GetAccessor(accessors, views, binary,
                static_cast<size_t>(positionIndexNumber), "VEC3", 5126, 3);
            if (positions.count > kMaxOutputVertices - baseVertex) {
                Fail("Output vertex count exceeds 500,000 vertex limit");
            }
            target.vertices.resize(baseVertex + positions.count);
            for (size_t i = 0; i < positions.count; ++i) {
                const uint8_t* data = positions.bytes + i * positions.stride;
                for (size_t component = 0; component < 3; ++component) {
                    target.vertices[baseVertex + i].position[component] = ReadFloat(data + component * 4);
                }
            }

            const gbjson::Value* colorIndex = attributes->Find("COLOR_0");
            if (colorIndex) {
                const size_t accessorIndex = ReadIndex(*colorIndex, "COLOR_0 accessor");
                if (accessorIndex >= accessors.size()) {
                    Fail("COLOR_0 accessor index is out of range");
                }
                const gbjson::Value& accessor = accessors[accessorIndex];
                const gbjson::Value* typeValue = accessor.Find("type");
                const std::string_view type = typeValue ? typeValue->String() : std::string_view{};
                const uint32_t components = type == "VEC3" ? 3 : type == "VEC4" ? 4 : 0;
                if (components == 0) Fail("COLOR_0 must use VEC3 or VEC4");
                const uint32_t componentType = RequiredUInt(accessor, "componentType");
                const gbjson::Value* normalizedValue = accessor.Find("normalized");
                bool normalized = false;
                if (normalizedValue) {
                    const bool* normalizedFlag =
                        std::get_if<bool>(&normalizedValue->data);
                    if (!normalizedFlag) Fail("COLOR_0 normalized flag must be a boolean");
                    normalized = *normalizedFlag;
                }
                if ((componentType == 5121 || componentType == 5123) && !normalized) {
                    Fail("Integer COLOR_0 accessors must be normalized");
                }
                if (componentType != 5126 && componentType != 5121 &&
                    componentType != 5123) {
                    Fail("Unsupported COLOR_0 component type");
                }
                const AccessorData colors = GetAccessor(
                    accessors, views, binary, accessorIndex, type,
                    componentType, components);
                if (colors.count != positions.count) {
                    Fail("COLOR_0 accessor count must match POSITION");
                }
                const size_t componentSize = componentType == 5121
                    ? 1 : componentType == 5123 ? 2 : 4;
                for (size_t vertex = 0; vertex < colors.count; ++vertex) {
                    const uint8_t* data = colors.bytes + vertex * colors.stride;
                    for (size_t component = 0; component < 4; ++component) {
                        float value = 1.0f;
                        if (component < components) {
                            const uint8_t* source = data + component * componentSize;
                            if (componentType == 5126) value = ReadFloat(source);
                            else if (componentType == 5121) {
                                value = static_cast<float>(source[0]) / 255.0f;
                            } else {
                                value = static_cast<float>(ReadU16(source)) / 65535.0f;
                            }
                        }
                        if (value < 0.0f || value > 1.0f) {
                            Fail("COLOR_0 values must be between zero and one");
                        }
                        target.vertices[baseVertex + vertex].color[component] =
                            value * materialColor[component];
                    }
                }
            } else {
                for (size_t vertex = 0; vertex < positions.count; ++vertex) {
                    for (size_t component = 0; component < 4; ++component) {
                        target.vertices[baseVertex + vertex].color[component] =
                            materialColor[component];
                    }
                }
            }

            const gbjson::Value* normalIndex = attributes->Find("NORMAL");
            if (normalIndex) {
                const double index = normalIndex->Number(std::numeric_limits<double>::quiet_NaN());
                if (!std::isfinite(index) || index < 0 || std::floor(index) != index || index > UINT32_MAX) {
                    Fail("Invalid NORMAL accessor index");
                }
                const AccessorData normals = GetAccessor(accessors, views, binary,
                    static_cast<size_t>(index), "VEC3", 5126, 3);
                if (normals.count != positions.count) Fail("NORMAL accessor count must match POSITION");
                for (size_t i = 0; i < normals.count; ++i) {
                    const uint8_t* data = normals.bytes + i * normals.stride;
                    for (size_t component = 0; component < 3; ++component) {
                        target.vertices[baseVertex + i].normal[component] = ReadFloat(data + component * 4);
                    }
                }
            }

            const gbjson::Value* texCoordIndex = attributes->Find("TEXCOORD_0");
            if (texCoordIndex) {
                const double index = texCoordIndex->Number(std::numeric_limits<double>::quiet_NaN());
                if (!std::isfinite(index) || index < 0 || std::floor(index) != index || index > UINT32_MAX) {
                    Fail("Invalid TEXCOORD_0 accessor index");
                }
                const AccessorData texCoords = GetAccessor(accessors, views, binary,
                    static_cast<size_t>(index), "VEC2", 5126, 2);
                if (texCoords.count != positions.count) Fail("TEXCOORD_0 accessor count must match POSITION");
                for (size_t i = 0; i < texCoords.count; ++i) {
                    const uint8_t* data = texCoords.bytes + i * texCoords.stride;
                    for (size_t component = 0; component < 2; ++component) {
                        target.vertices[baseVertex + i].texCoord[component] = ReadFloat(data + component * 4);
                    }
                }
            }

            const gbjson::Value* indexValue = primitive.Find("indices");
            std::vector<uint32_t> primitiveIndices;
            if (indexValue) {
                const double indexNumber = indexValue->Number(std::numeric_limits<double>::quiet_NaN());
                if (!std::isfinite(indexNumber) || indexNumber < 0 || std::floor(indexNumber) != indexNumber
                    || indexNumber > UINT32_MAX) Fail("Invalid indices accessor index");
                if (static_cast<size_t>(indexNumber) >= accessors.size()) Fail("Indices accessor index is out of range");
                const gbjson::Value& accessor = accessors[static_cast<size_t>(indexNumber)];
                if (accessor.Find("sparse")) Fail("Sparse accessors are not supported");
                const uint32_t componentType = RequiredUInt(accessor, "componentType");
                if (componentType != 5121 && componentType != 5123 && componentType != 5125) {
                    Fail("Indices must use unsigned byte, unsigned short, or unsigned int");
                }
                const AccessorData indices = GetAccessor(accessors, views, binary,
                    static_cast<size_t>(indexNumber), "SCALAR", componentType, 1);
                primitiveIndices.reserve(indices.count);
                for (size_t i = 0; i < indices.count; ++i) {
                    const uint8_t* data = indices.bytes + i * indices.stride;
                    const uint32_t vertexIndex = componentType == 5121 ? data[0]
                        : componentType == 5123 ? (static_cast<uint32_t>(data[0]) | (static_cast<uint32_t>(data[1]) << 8))
                        : ReadU32(data);
                    if (vertexIndex >= positions.count) Fail("Primitive index is outside POSITION accessor");
                    primitiveIndices.push_back(vertexIndex);
                }
            } else {
                primitiveIndices.reserve(positions.count);
                for (size_t i = 0; i < positions.count; ++i) {
                    primitiveIndices.push_back(static_cast<uint32_t>(i));
                }
            }
            const auto appendTriangle = [&](uint32_t a, uint32_t b, uint32_t c) {
                target.indices.push_back(static_cast<uint32_t>(baseVertex + a));
                target.indices.push_back(static_cast<uint32_t>(baseVertex + b));
                target.indices.push_back(static_cast<uint32_t>(baseVertex + c));
            };
            if (mode == 4) {
                if (primitiveIndices.size() % 3 != 0) {
                    Fail("TRIANGLES index count must be a multiple of three");
                }
                for (size_t i = 0; i < primitiveIndices.size(); i += 3) {
                    appendTriangle(
                        primitiveIndices[i], primitiveIndices[i + 1], primitiveIndices[i + 2]);
                }
            } else if (mode == 5) {
                for (size_t i = 0; i + 2 < primitiveIndices.size(); ++i) {
                    if ((i & 1) == 0) {
                        appendTriangle(
                            primitiveIndices[i], primitiveIndices[i + 1], primitiveIndices[i + 2]);
                    } else {
                        appendTriangle(
                            primitiveIndices[i + 1], primitiveIndices[i], primitiveIndices[i + 2]);
                    }
                }
            } else {
                for (size_t i = 1; i + 1 < primitiveIndices.size(); ++i) {
                    appendTriangle(
                        primitiveIndices[0], primitiveIndices[i], primitiveIndices[i + 1]);
                }
            }
            if (!normalIndex) GenerateNormals(target, baseVertex, baseIndex);
            ApplyTransform(target, baseVertex, baseIndex, worldTransform);
            if (!collisionOnly && target.indices.size() > baseIndex) {
                target.materialSections.push_back({
                    baseVertex,
                    target.vertices.size() - baseVertex,
                    baseIndex,
                    target.indices.size() - baseIndex,
                    baseColorImageIndex
                });
            }
        }
        if (collisionOnly) {
            CollisionBox bounds;
            for (size_t axis = 0; axis < 3; ++axis) {
                bounds.minimum[axis] = std::numeric_limits<float>::max();
                bounds.maximum[axis] = std::numeric_limits<float>::lowest();
            }
            for (const Vertex& vertex : collisionGeometry.vertices) {
                for (size_t axis = 0; axis < 3; ++axis) {
                    bounds.minimum[axis] = std::min(bounds.minimum[axis], vertex.position[axis]);
                    bounds.maximum[axis] = std::max(bounds.maximum[axis], vertex.position[axis]);
                }
            }
            if (!collisionGeometry.vertices.empty()) {
                if (result.collisionBoxes.size() >= kMaxCollisionBoxes) {
                    Fail("Compound collision box count exceeds 4,096");
                }
                result.collisionBoxes.push_back(bounds);
            }
        }
    };

    std::function<void(size_t, const Matrix4&, size_t, bool)> appendNode =
        [&](size_t nodeIndex, const Matrix4& parentTransform, size_t depth, bool collisionParent) {
        if (depth > kMaxNodeDepth) Fail("glTF node graph exceeds maximum depth");
        const Matrix4 worldTransform = Multiply(parentTransform, localTransforms[nodeIndex]);
        const bool collisionOnly = collisionParent || collisionNodes[nodeIndex];
        if (nodeMeshes[nodeIndex] != std::numeric_limits<size_t>::max()) {
            try {
                appendMesh(nodeMeshes[nodeIndex], worldTransform, collisionOnly);
            } catch (const std::exception& error) {
                const gbjson::Value* nameValue = nodes[nodeIndex].Find("name");
                const std::string_view name = nameValue ? nameValue->String() : std::string_view{};
                std::string context = "glTF node " + std::to_string(nodeIndex);
                if (!name.empty()) context += " ('" + std::string(name) + "')";
                context += ", mesh " + std::to_string(nodeMeshes[nodeIndex]) + ": ";
                context += error.what();
                Fail(context);
            }
        }
        for (size_t childIndex : children[nodeIndex]) {
            appendNode(childIndex, worldTransform, depth + 1, collisionOnly);
        }
    };
    const Matrix4 identity = IdentityMatrix();
    for (size_t rootNode : sceneRoots[activeScene]) appendNode(rootNode, identity, 0, false);
    if (result.vertices.empty() && result.warnings.empty()) {
        Fail("GLB contains no mesh primitives");
    }
    bool hasBaseColorImage = false;
    for (const MaterialSection& section : result.materialSections) {
        const size_t imageIndex = section.baseColorImageIndex;
        if (imageIndex == std::numeric_limits<size_t>::max()) continue;
        ImageInfo& image = images[imageIndex];
        if (image.externalUri) Fail("External glTF image URIs are not supported");
        if (image.mimeType != "image/png" && image.mimeType != "image/jpeg") {
            Fail("Embedded base color image must be PNG or JPEG");
        }
        EmbeddedImage& embedded = result.materialImages[imageIndex];
        if (embedded.bytes.empty()) {
            if (image.bufferView != std::numeric_limits<size_t>::max()) {
                const BufferView& imageView = views[image.bufferView];
                embedded.bytes.assign(
                    binary.begin() + imageView.offset,
                    binary.begin() + imageView.offset + imageView.length);
            } else {
                embedded.bytes = image.dataUriBytes;
            }
            embedded.mimeType = image.mimeType;
        }
        if (!hasBaseColorImage) {
            result.baseColorImage = embedded.bytes;
            result.baseColorMimeType = embedded.mimeType;
            hasBaseColorImage = true;
        }
    }
    std::unordered_set<size_t> materialBindings;
    for (const MaterialSection& section : result.materialSections) {
        materialBindings.insert(section.baseColorImageIndex);
    }
    if (materialBindings.size() > 1 && result.materialSections.size() > 16384) {
        Fail("GLB exceeds the 16,384 multi-material section limit");
    }
    return result;
}

inline Mesh ParseGltf(std::string_view source) {
    using namespace detail;
    if (source.empty() || source.size() > kMaxFileBytes) {
        Fail("glTF exceeds the 64 MiB file limit or is empty");
    }

    std::vector<uint8_t> jsonChunk(source.begin(), source.end());
    while (jsonChunk.size() % 4) jsonChunk.push_back(' ');
    if (jsonChunk.size() > UINT32_MAX) Fail("glTF JSON chunk is too large");

    std::vector<uint8_t> container;
    container.reserve(12 + 8 + jsonChunk.size() + 8);
    auto appendU32 = [&container](uint32_t value) {
        container.push_back(static_cast<uint8_t>(value));
        container.push_back(static_cast<uint8_t>(value >> 8));
        container.push_back(static_cast<uint8_t>(value >> 16));
        container.push_back(static_cast<uint8_t>(value >> 24));
    };
    appendU32(0x46546C67);
    appendU32(2);
    appendU32(static_cast<uint32_t>(12 + 8 + jsonChunk.size() + 8));
    appendU32(static_cast<uint32_t>(jsonChunk.size()));
    appendU32(0x4E4F534A);
    container.insert(container.end(), jsonChunk.begin(), jsonChunk.end());
    appendU32(0);
    appendU32(0x004E4942);

    try {
        return ParseGlb(container);
    } catch (const std::exception& error) {
        throw std::runtime_error(std::string("glTF: ") + error.what());
    }
}

} // namespace gbglb
