#pragma once

#include "gltf_parser.h"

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

namespace gbstl {

namespace detail {

inline uint32_t ReadU32(const uint8_t* bytes) {
    return static_cast<uint32_t>(bytes[0])
        | (static_cast<uint32_t>(bytes[1]) << 8)
        | (static_cast<uint32_t>(bytes[2]) << 16)
        | (static_cast<uint32_t>(bytes[3]) << 24);
}

inline float ReadFloat(const uint8_t* bytes) {
    const uint32_t bits = ReadU32(bytes);
    float value = 0.0f;
    static_assert(sizeof(value) == sizeof(bits));
    std::memcpy(&value, &bits, sizeof(value));
    if (!std::isfinite(value)) throw std::runtime_error("STL contains a non-finite vertex.");
    return value;
}

inline float ReadAsciiFloat(std::istream& input) {
    float value = 0.0f;
    if (!(input >> value) || !std::isfinite(value)) {
        throw std::runtime_error("ASCII STL contains an invalid number.");
    }
    return value;
}

inline void AppendTriangle(
    gbglb::Mesh& mesh,
    const std::array<float, 3>& a,
    const std::array<float, 3>& b,
    const std::array<float, 3>& c) {
    if (mesh.vertices.size() > gbglb::kMaxOutputVertices - 3) {
        throw std::runtime_error("STL exceeds the 500,000 output vertex limit.");
    }
    const double ab[3] = {
        static_cast<double>(b[0]) - a[0],
        static_cast<double>(b[1]) - a[1],
        static_cast<double>(b[2]) - a[2]
    };
    const double ac[3] = {
        static_cast<double>(c[0]) - a[0],
        static_cast<double>(c[1]) - a[1],
        static_cast<double>(c[2]) - a[2]
    };
    double normal[3] = {
        ab[1] * ac[2] - ab[2] * ac[1],
        ab[2] * ac[0] - ab[0] * ac[2],
        ab[0] * ac[1] - ab[1] * ac[0]
    };
    const double length = std::sqrt(
        normal[0] * normal[0] + normal[1] * normal[1] + normal[2] * normal[2]);
    if (length > 1e-20 && std::isfinite(length)) {
        for (double& component : normal) component /= length;
    } else {
        normal[0] = 0.0;
        normal[1] = 1.0;
        normal[2] = 0.0;
    }

    const std::array<std::array<float, 3>, 3> positions{ a, b, c };
    const uint32_t firstVertex = static_cast<uint32_t>(mesh.vertices.size());
    for (const auto& position : positions) {
        gbglb::Vertex vertex;
        for (size_t axis = 0; axis < 3; ++axis) {
            vertex.position[axis] = position[axis];
            vertex.normal[axis] = static_cast<float>(normal[axis]);
        }
        mesh.vertices.push_back(vertex);
    }
    mesh.indices.insert(mesh.indices.end(), {
        firstVertex, firstVertex + 1, firstVertex + 2
    });
}

inline void ParseBinary(std::string_view bytes, gbglb::Mesh& mesh, uint32_t triangleCount) {
    if (triangleCount == 0) throw std::runtime_error("STL contains no triangles.");
    if (triangleCount > gbglb::kMaxOutputVertices / 3) {
        throw std::runtime_error("STL exceeds the 500,000 output vertex limit.");
    }
    const auto* data = reinterpret_cast<const uint8_t*>(bytes.data());
    size_t offset = 84;
    for (uint32_t triangle = 0; triangle < triangleCount; ++triangle) {
        for (size_t component = 0; component < 3; ++component) {
            if (!std::isfinite(ReadFloat(data + offset + component * 4))) {
                throw std::runtime_error("Binary STL contains an invalid face normal.");
            }
        }
        offset += 12;
        std::array<std::array<float, 3>, 3> positions{};
        for (auto& position : positions) {
            for (float& component : position) {
                component = ReadFloat(data + offset);
                offset += 4;
            }
        }
        offset += 2;
        AppendTriangle(mesh, positions[0], positions[1], positions[2]);
    }
}

inline void ParseAscii(std::string_view bytes, gbglb::Mesh& mesh) {
    std::istringstream input{ std::string(bytes) };
    std::string token;
    if (!(input >> token) || token != "solid") {
        throw std::runtime_error("STL is neither a valid binary nor ASCII STL file.");
    }
    std::string line;
    std::getline(input, line);
    bool insideSolid = true;
    size_t triangleCount = 0;
    while (input >> token) {
        if (token == "endsolid") {
            std::getline(input, line);
            insideSolid = false;
            continue;
        }
        if (token == "solid" && !insideSolid) {
            std::getline(input, line);
            insideSolid = true;
            continue;
        }
        if (token != "facet" || !insideSolid) {
            throw std::runtime_error("ASCII STL contains an unexpected token.");
        }

        if (!(input >> token) || token != "normal") {
            throw std::runtime_error("ASCII STL facet is missing its normal.");
        }
        for (size_t component = 0; component < 3; ++component) {
            static_cast<void>(ReadAsciiFloat(input));
        }
        if (!(input >> token) || token != "outer" ||
            !(input >> token) || token != "loop") {
            throw std::runtime_error("ASCII STL facet is missing its outer loop.");
        }
        std::array<std::array<float, 3>, 3> positions{};
        for (auto& position : positions) {
            if (!(input >> token) || token != "vertex") {
                throw std::runtime_error("ASCII STL facet must contain exactly three vertices.");
            }
            for (float& component : position) component = ReadAsciiFloat(input);
        }
        if (!(input >> token) || token != "endloop" ||
            !(input >> token) || token != "endfacet") {
            throw std::runtime_error("ASCII STL facet is incomplete.");
        }
        AppendTriangle(mesh, positions[0], positions[1], positions[2]);
        ++triangleCount;
    }
    if (insideSolid) throw std::runtime_error("ASCII STL is missing endsolid.");
    if (triangleCount == 0) throw std::runtime_error("STL contains no triangles.");
}

} // namespace detail

inline gbglb::Mesh ParseStl(std::string_view bytes) {
    if (bytes.size() > gbglb::kMaxFileBytes) {
        throw std::runtime_error("STL exceeds 64 MiB file limit.");
    }
    gbglb::Mesh mesh;
    if (bytes.size() >= 84) {
        const auto* data = reinterpret_cast<const uint8_t*>(bytes.data());
        const uint32_t triangleCount = detail::ReadU32(data + 80);
        const uint64_t expectedLength = 84ULL + static_cast<uint64_t>(triangleCount) * 50ULL;
        if (expectedLength == bytes.size()) {
            detail::ParseBinary(bytes, mesh, triangleCount);
            return mesh;
        }
    }
    detail::ParseAscii(bytes, mesh);
    return mesh;
}

} // namespace gbstl
