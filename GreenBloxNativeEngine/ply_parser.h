#pragma once

#include "gltf_parser.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace gbply {

namespace detail {

enum class ScalarType {
    Int8,
    UInt8,
    Int16,
    UInt16,
    Int32,
    UInt32,
    Float32,
    Float64,
};

struct Property {
    std::string name;
    ScalarType valueType = ScalarType::Float32;
    bool isList = false;
    ScalarType countType = ScalarType::UInt8;
    ScalarType itemType = ScalarType::UInt8;
};

struct Element {
    std::string name;
    size_t count = 0;
    std::vector<Property> properties;
};

inline ScalarType ParseType(std::string_view name) {
    if (name == "char" || name == "int8") return ScalarType::Int8;
    if (name == "uchar" || name == "uint8") return ScalarType::UInt8;
    if (name == "short" || name == "int16") return ScalarType::Int16;
    if (name == "ushort" || name == "uint16") return ScalarType::UInt16;
    if (name == "int" || name == "int32") return ScalarType::Int32;
    if (name == "uint" || name == "uint32") return ScalarType::UInt32;
    if (name == "float" || name == "float32") return ScalarType::Float32;
    if (name == "double" || name == "float64") return ScalarType::Float64;
    throw std::runtime_error("PLY header contains an unsupported scalar type.");
}

inline size_t TypeSize(ScalarType type) {
    switch (type) {
    case ScalarType::Int8:
    case ScalarType::UInt8: return 1;
    case ScalarType::Int16:
    case ScalarType::UInt16: return 2;
    case ScalarType::Int32:
    case ScalarType::UInt32:
    case ScalarType::Float32: return 4;
    case ScalarType::Float64: return 8;
    }
    return 0;
}

inline bool IsInteger(ScalarType type) {
    return type != ScalarType::Float32 && type != ScalarType::Float64;
}

inline double ReadBinaryScalar(
    std::string_view bytes, size_t& offset, ScalarType type) {
    const size_t size = TypeSize(type);
    if (size > bytes.size() - std::min(offset, bytes.size())) {
        throw std::runtime_error("Binary PLY data is truncated.");
    }
    const auto* data = reinterpret_cast<const uint8_t*>(bytes.data()) + offset;
    offset += size;
    double value = 0.0;
    switch (type) {
    case ScalarType::Int8: value = static_cast<int8_t>(data[0]); break;
    case ScalarType::UInt8: value = data[0]; break;
    case ScalarType::Int16: {
        const uint16_t raw = static_cast<uint16_t>(data[0]) |
            (static_cast<uint16_t>(data[1]) << 8);
        value = static_cast<int16_t>(raw);
        break;
    }
    case ScalarType::UInt16:
        value = static_cast<uint16_t>(data[0]) |
            (static_cast<uint16_t>(data[1]) << 8);
        break;
    case ScalarType::Int32:
    case ScalarType::UInt32: {
        const uint32_t raw = static_cast<uint32_t>(data[0]) |
            (static_cast<uint32_t>(data[1]) << 8) |
            (static_cast<uint32_t>(data[2]) << 16) |
            (static_cast<uint32_t>(data[3]) << 24);
        value = type == ScalarType::Int32
            ? static_cast<double>(static_cast<int32_t>(raw))
            : static_cast<double>(raw);
        break;
    }
    case ScalarType::Float32: {
        const uint32_t raw = static_cast<uint32_t>(data[0]) |
            (static_cast<uint32_t>(data[1]) << 8) |
            (static_cast<uint32_t>(data[2]) << 16) |
            (static_cast<uint32_t>(data[3]) << 24);
        float number = 0.0f;
        std::memcpy(&number, &raw, sizeof(number));
        value = number;
        break;
    }
    case ScalarType::Float64: {
        uint64_t raw = 0;
        for (size_t byte = 0; byte < sizeof(raw); ++byte) {
            raw |= static_cast<uint64_t>(data[byte]) << (byte * 8);
        }
        std::memcpy(&value, &raw, sizeof(value));
        break;
    }
    }
    if (!std::isfinite(value)) {
        throw std::runtime_error("PLY contains a non-finite vertex attribute.");
    }
    return value;
}

inline double ReadAsciiScalar(std::istream& input) {
    double value = 0.0;
    if (!(input >> value) || !std::isfinite(value)) {
        throw std::runtime_error("ASCII PLY contains an invalid scalar.");
    }
    return value;
}

inline size_t ReadListCount(double value) {
    if (value < 0 || value > gbglb::kMaxOutputVertices ||
        std::floor(value) != value) {
        throw std::runtime_error("PLY face has an invalid list length.");
    }
    return static_cast<size_t>(value);
}

inline uint32_t ReadVertexIndex(double value, size_t vertexCount) {
    if (value < 0 || value >= vertexCount || std::floor(value) != value ||
        value > std::numeric_limits<uint32_t>::max()) {
        throw std::runtime_error("PLY face references an invalid vertex index.");
    }
    return static_cast<uint32_t>(value);
}

inline void AddFace(
    gbglb::Mesh& mesh, const std::vector<uint32_t>& face, size_t& triangleCount) {
    if (face.size() < 3) {
        throw std::runtime_error("PLY face has fewer than three vertices.");
    }
    const size_t triangles = face.size() - 2;
    if (triangles > gbglb::kMaxOutputVertices / 3 - triangleCount) {
        throw std::runtime_error("PLY exceeds the triangle import limit.");
    }
    for (size_t corner = 1; corner + 1 < face.size(); ++corner) {
        mesh.indices.push_back(face[0]);
        mesh.indices.push_back(face[corner]);
        mesh.indices.push_back(face[corner + 1]);
    }
    triangleCount += triangles;
}

inline void GenerateNormals(gbglb::Mesh& mesh) {
    std::vector<std::array<double, 3>> sums(mesh.vertices.size());
    for (size_t index = 0; index < mesh.indices.size(); index += 3) {
        const uint32_t ia = mesh.indices[index];
        const uint32_t ib = mesh.indices[index + 1];
        const uint32_t ic = mesh.indices[index + 2];
        const gbglb::Vertex& a = mesh.vertices[ia];
        const gbglb::Vertex& b = mesh.vertices[ib];
        const gbglb::Vertex& c = mesh.vertices[ic];
        const double ab[3] = {
            b.position[0] - a.position[0],
            b.position[1] - a.position[1],
            b.position[2] - a.position[2]
        };
        const double ac[3] = {
            c.position[0] - a.position[0],
            c.position[1] - a.position[1],
            c.position[2] - a.position[2]
        };
        const std::array<double, 3> normal{
            ab[1] * ac[2] - ab[2] * ac[1],
            ab[2] * ac[0] - ab[0] * ac[2],
            ab[0] * ac[1] - ab[1] * ac[0]
        };
        for (uint32_t vertex : { ia, ib, ic }) {
            for (size_t axis = 0; axis < 3; ++axis) sums[vertex][axis] += normal[axis];
        }
    }
    for (size_t index = 0; index < mesh.vertices.size(); ++index) {
        auto& normal = sums[index];
        const double length = std::sqrt(
            normal[0] * normal[0] + normal[1] * normal[1] + normal[2] * normal[2]);
        if (length > 1e-20 && std::isfinite(length)) {
            for (size_t axis = 0; axis < 3; ++axis) {
                mesh.vertices[index].normal[axis] =
                    static_cast<float>(normal[axis] / length);
            }
        } else {
            mesh.vertices[index].normal[0] = 0.0f;
            mesh.vertices[index].normal[1] = 1.0f;
            mesh.vertices[index].normal[2] = 0.0f;
        }
    }
}

inline size_t FindProperty(const Element& element, std::string_view name) {
    for (size_t index = 0; index < element.properties.size(); ++index) {
        if (element.properties[index].name == name) return index;
    }
    return std::numeric_limits<size_t>::max();
}

inline double NormalizeColor(double value, ScalarType type) {
    if (IsInteger(type)) {
        const double maximum = type == ScalarType::UInt8 ? 255.0
            : type == ScalarType::UInt16 ? 65535.0
            : type == ScalarType::UInt32 ? 4294967295.0
            : 1.0;
        if (type != ScalarType::UInt8 && type != ScalarType::UInt16 &&
            type != ScalarType::UInt32) {
            throw std::runtime_error("PLY colors must use unsigned integer or float properties.");
        }
        value /= maximum;
    }
    if (value < 0.0 || value > 1.0) {
        throw std::runtime_error("PLY color values must be between zero and one after normalization.");
    }
    return value;
}

inline float ToFloat(double value, std::string_view attribute) {
    if (!std::isfinite(value) ||
        std::abs(value) > std::numeric_limits<float>::max()) {
        throw std::runtime_error(
            "PLY contains an out-of-range " + std::string(attribute) + ".");
    }
    return static_cast<float>(value);
}

} // namespace detail

inline gbglb::Mesh ParsePly(std::string_view bytes) {
    using namespace detail;
    if (bytes.empty() || bytes.size() > gbglb::kMaxFileBytes) {
        throw std::runtime_error("PLY is empty or exceeds the 64 MiB file limit.");
    }
    std::istringstream input{ std::string(bytes) };
    std::string line;
    if (!std::getline(input, line) || (line != "ply" && line != "ply\r")) {
        throw std::runtime_error("PLY header must start with 'ply'.");
    }

    bool ascii = false;
    bool hasFormat = false;
    bool endedHeader = false;
    bool hasVertexElement = false;
    bool hasFaceElement = false;
    std::vector<Element> elements;
    Element* current = nullptr;
    while (std::getline(input, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        std::istringstream fields(line);
        std::string directive;
        fields >> directive;
        if (directive.empty() || directive == "comment" || directive == "obj_info") continue;
        if (directive == "format") {
            std::string format;
            std::string version;
            if (!(fields >> format >> version) || version != "1.0" || hasFormat) {
                throw std::runtime_error("PLY has an invalid or duplicate format declaration.");
            }
            if (format == "ascii") ascii = true;
            else if (format == "binary_little_endian") ascii = false;
            else throw std::runtime_error("PLY format must be ASCII or binary little-endian.");
            hasFormat = true;
        } else if (directive == "element") {
            std::string name;
            size_t count = 0;
            std::string extra;
            if (!(fields >> name >> count) || (fields >> extra) ||
                count > gbglb::kMaxOutputVertices) {
                throw std::runtime_error("PLY header has an invalid element declaration.");
            }
            if (name == "vertex") {
                if (hasVertexElement || hasFaceElement) {
                    throw std::runtime_error("PLY must declare vertices once before faces.");
                }
                hasVertexElement = true;
            } else if (name == "face") {
                if (hasFaceElement || !hasVertexElement) {
                    throw std::runtime_error("PLY must declare one face element after vertices.");
                }
                hasFaceElement = true;
            } else if (count != 0) {
                throw std::runtime_error("PLY contains an unsupported non-empty element.");
            }
            elements.push_back({ name, count, {} });
            current = &elements.back();
        } else if (directive == "property") {
            if (!current) throw std::runtime_error("PLY property appears before an element.");
            std::string typeOrList;
            if (!(fields >> typeOrList)) {
                throw std::runtime_error("PLY header contains an invalid property.");
            }
            Property property;
            if (typeOrList == "list") {
                std::string countType;
                std::string itemType;
                if (!(fields >> countType >> itemType >> property.name)) {
                    throw std::runtime_error("PLY header contains an invalid list property.");
                }
                property.isList = true;
                property.countType = ParseType(countType);
                property.itemType = ParseType(itemType);
                if (!IsInteger(property.countType) || !IsInteger(property.itemType) ||
                    current->name != "face" ||
                    (property.name != "vertex_indices" && property.name != "vertex_index")) {
                    throw std::runtime_error("PLY only supports integer face vertex-index lists.");
                }
            } else {
                if (!(fields >> property.name)) {
                    throw std::runtime_error("PLY header contains an invalid scalar property.");
                }
                property.valueType = ParseType(typeOrList);
            }
            std::string extra;
            if (fields >> extra) throw std::runtime_error("PLY property has unexpected fields.");
            current->properties.push_back(std::move(property));
        } else if (directive == "end_header") {
            endedHeader = true;
            break;
        } else {
            throw std::runtime_error("PLY header contains an unsupported directive.");
        }
    }
    if (!endedHeader || !hasFormat || !hasVertexElement || !hasFaceElement) {
        throw std::runtime_error("PLY header is missing format, vertex, face, or end_header.");
    }

    const Element* vertexElement = nullptr;
    const Element* faceElement = nullptr;
    for (const Element& element : elements) {
        if (element.name == "vertex") vertexElement = &element;
        if (element.name == "face") faceElement = &element;
    }
    if (!vertexElement || !faceElement || vertexElement->count == 0 ||
        vertexElement->count > gbglb::kMaxOutputVertices || faceElement->count == 0) {
        throw std::runtime_error("PLY must contain supported vertices and faces.");
    }
    const size_t xProperty = FindProperty(*vertexElement, "x");
    const size_t yProperty = FindProperty(*vertexElement, "y");
    const size_t zProperty = FindProperty(*vertexElement, "z");
    if (xProperty == std::numeric_limits<size_t>::max() ||
        yProperty == std::numeric_limits<size_t>::max() ||
        zProperty == std::numeric_limits<size_t>::max()) {
        throw std::runtime_error("PLY vertices must contain x, y, and z properties.");
    }
    for (const Property& property : vertexElement->properties) {
        if (property.isList) throw std::runtime_error("PLY vertex list properties are unsupported.");
    }
    const std::array<size_t, 3> normalProperties{
        FindProperty(*vertexElement, "nx"),
        FindProperty(*vertexElement, "ny"),
        FindProperty(*vertexElement, "nz")
    };
    const bool hasNormals = normalProperties[0] != std::numeric_limits<size_t>::max() &&
        normalProperties[1] != std::numeric_limits<size_t>::max() &&
        normalProperties[2] != std::numeric_limits<size_t>::max();
    if (!hasNormals && std::any_of(
            normalProperties.begin(), normalProperties.end(), [](size_t index) {
                return index != std::numeric_limits<size_t>::max();
            })) {
        throw std::runtime_error("PLY vertices must provide all three normal components.");
    }
    const size_t uProperty = FindProperty(*vertexElement, "u") != std::numeric_limits<size_t>::max()
        ? FindProperty(*vertexElement, "u")
        : FindProperty(*vertexElement, "s");
    const size_t vProperty = FindProperty(*vertexElement, "v") != std::numeric_limits<size_t>::max()
        ? FindProperty(*vertexElement, "v")
        : FindProperty(*vertexElement, "t");
    if ((uProperty == std::numeric_limits<size_t>::max()) !=
        (vProperty == std::numeric_limits<size_t>::max())) {
        throw std::runtime_error("PLY texture coordinates must contain both u and v (or s and t).");
    }
    const std::array<size_t, 4> colorProperties{
        FindProperty(*vertexElement, "red"),
        FindProperty(*vertexElement, "green"),
        FindProperty(*vertexElement, "blue"),
        FindProperty(*vertexElement, "alpha")
    };
    const bool hasRgb = std::all_of(
        colorProperties.begin(), colorProperties.begin() + 3, [](size_t index) {
            return index != std::numeric_limits<size_t>::max();
        });
    const bool hasAnyRgb = std::any_of(
        colorProperties.begin(), colorProperties.begin() + 3, [](size_t index) {
            return index != std::numeric_limits<size_t>::max();
        });
    if (hasAnyRgb && !hasRgb) throw std::runtime_error("PLY colors must provide red, green, and blue.");

    const auto vertexIndexProperty = std::find_if(
        faceElement->properties.begin(), faceElement->properties.end(),
        [](const Property& property) { return property.isList; });
    if (vertexIndexProperty == faceElement->properties.end()) {
        throw std::runtime_error("PLY faces must contain a vertex_indices list.");
    }
    if (std::count_if(
            faceElement->properties.begin(), faceElement->properties.end(),
            [](const Property& property) { return property.isList; }) != 1) {
        throw std::runtime_error("PLY faces may contain only one vertex-index list.");
    }

    gbglb::Mesh mesh;
    mesh.vertices.resize(vertexElement->count);
    size_t binaryOffset = static_cast<size_t>(input.tellg());
    for (size_t vertexIndex = 0; vertexIndex < vertexElement->count; ++vertexIndex) {
        std::vector<double> values(vertexElement->properties.size());
        for (size_t propertyIndex = 0; propertyIndex < vertexElement->properties.size(); ++propertyIndex) {
            const Property& property = vertexElement->properties[propertyIndex];
            values[propertyIndex] = ascii
                ? ReadAsciiScalar(input)
                : ReadBinaryScalar(bytes, binaryOffset, property.valueType);
        }
        gbglb::Vertex& vertex = mesh.vertices[vertexIndex];
        for (size_t axis = 0; axis < 3; ++axis) {
            const size_t propertyIndex = axis == 0 ? xProperty : axis == 1 ? yProperty : zProperty;
            vertex.position[axis] = ToFloat(values[propertyIndex], "vertex position");
        }
        if (hasNormals) {
            double normal[3] = {
                values[normalProperties[0]], values[normalProperties[1]], values[normalProperties[2]]
            };
            const double length = std::sqrt(
                normal[0] * normal[0] + normal[1] * normal[1] + normal[2] * normal[2]);
            if (length > 1e-20) {
                for (size_t axis = 0; axis < 3; ++axis) {
                    vertex.normal[axis] = static_cast<float>(normal[axis] / length);
                }
            } else {
                vertex.normal[1] = 1.0f;
            }
        }
        if (uProperty != std::numeric_limits<size_t>::max()) {
            vertex.texCoord[0] = ToFloat(values[uProperty], "texture coordinate");
            vertex.texCoord[1] = ToFloat(values[vProperty], "texture coordinate");
        }
        if (hasRgb) {
            for (size_t component = 0; component < 3; ++component) {
                const Property& property = vertexElement->properties[colorProperties[component]];
                vertex.color[component] = static_cast<float>(
                    NormalizeColor(values[colorProperties[component]], property.valueType));
            }
            vertex.color[3] = colorProperties[3] == std::numeric_limits<size_t>::max()
                ? 1.0f
                : static_cast<float>(NormalizeColor(
                    values[colorProperties[3]],
                    vertexElement->properties[colorProperties[3]].valueType));
        }
    }

    size_t triangleCount = 0;
    for (size_t faceIndex = 0; faceIndex < faceElement->count; ++faceIndex) {
        std::vector<uint32_t> face;
        for (const Property& property : faceElement->properties) {
            if (!property.isList) {
                static_cast<void>(ascii
                    ? ReadAsciiScalar(input)
                    : ReadBinaryScalar(bytes, binaryOffset, property.valueType));
                continue;
            }
            const double rawCount = ascii
                ? ReadAsciiScalar(input)
                : ReadBinaryScalar(bytes, binaryOffset, property.countType);
            const size_t count = ReadListCount(rawCount);
            if (count > bytes.size()) throw std::runtime_error("PLY face list exceeds file bounds.");
            face.reserve(count);
            for (size_t item = 0; item < count; ++item) {
                const double value = ascii
                    ? ReadAsciiScalar(input)
                    : ReadBinaryScalar(bytes, binaryOffset, property.itemType);
                face.push_back(ReadVertexIndex(value, mesh.vertices.size()));
            }
        }
        AddFace(mesh, face, triangleCount);
    }
    if (mesh.indices.empty()) throw std::runtime_error("PLY contains no triangle faces.");
    if (ascii) {
        std::string trailing;
        if (input >> trailing) throw std::runtime_error("ASCII PLY contains trailing data.");
    }
    if (!hasNormals) GenerateNormals(mesh);
    return mesh;
}

} // namespace gbply
