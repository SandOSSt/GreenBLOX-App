#include "../stl_parser.h"

#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <string>
#include <vector>

namespace {

void AppendU16(std::vector<uint8_t>& bytes, uint16_t value) {
    bytes.push_back(static_cast<uint8_t>(value));
    bytes.push_back(static_cast<uint8_t>(value >> 8));
}

void AppendU32(std::vector<uint8_t>& bytes, uint32_t value) {
    bytes.push_back(static_cast<uint8_t>(value));
    bytes.push_back(static_cast<uint8_t>(value >> 8));
    bytes.push_back(static_cast<uint8_t>(value >> 16));
    bytes.push_back(static_cast<uint8_t>(value >> 24));
}

void AppendFloat(std::vector<uint8_t>& bytes, float value) {
    uint32_t bits = 0;
    static_assert(sizeof(bits) == sizeof(value));
    std::memcpy(&bits, &value, sizeof(bits));
    AppendU32(bytes, bits);
}

std::vector<uint8_t> BinaryTriangle() {
    std::vector<uint8_t> bytes(80, 0);
    AppendU32(bytes, 1);
    const float values[] = {
        0, 0, 1,
        0, 0, 0,
        1, 0, 0,
        0, 1, 0
    };
    for (float value : values) AppendFloat(bytes, value);
    AppendU16(bytes, 0);
    return bytes;
}

bool Rejects(std::string_view input, std::string_view expected) {
    try {
        static_cast<void>(gbstl::ParseStl(input));
    } catch (const std::runtime_error& error) {
        return std::string(error.what()).find(expected) != std::string::npos;
    }
    return false;
}

void TestBinaryStl() {
    const std::vector<uint8_t> bytes = BinaryTriangle();
    const gbglb::Mesh mesh = gbstl::ParseStl(std::string_view(
        reinterpret_cast<const char*>(bytes.data()), bytes.size()));
    assert(mesh.vertices.size() == 3);
    assert(mesh.indices.size() == 3);
    assert(mesh.indices[0] == 0 && mesh.indices[1] == 1 && mesh.indices[2] == 2);
    assert(mesh.vertices[1].position[0] == 1.0f);
    assert(mesh.vertices[2].position[1] == 1.0f);
    for (const gbglb::Vertex& vertex : mesh.vertices) {
        assert(vertex.normal[0] == 0.0f);
        assert(vertex.normal[1] == 0.0f);
        assert(vertex.normal[2] == 1.0f);
    }
}

void TestAsciiStlAndMultipleSolids() {
    const std::string text =
        "solid first\n"
        "facet normal 0 0 1\n"
        "outer loop\n"
        "vertex 0 0 0\n"
        "vertex 1 0 0\n"
        "vertex 0 1 0\n"
        "endloop\n"
        "endfacet\n"
        "endsolid first\n"
        "solid second\n"
        "facet normal 0 0 1\n"
        "outer loop\n"
        "vertex 0 0 1\n"
        "vertex 1 0 1\n"
        "vertex 0 1 1\n"
        "endloop\n"
        "endfacet\n"
        "endsolid second\n";
    const gbglb::Mesh mesh = gbstl::ParseStl(text);
    assert(mesh.vertices.size() == 6);
    assert(mesh.indices.size() == 6);
    assert(mesh.vertices[3].position[2] == 1.0f);
    assert(std::abs(mesh.vertices[0].normal[2] - 1.0f) < 1e-6f);
}

void TestRejectsMalformedStl() {
    const std::vector<uint8_t> truncated = { 's', 'o', 'l', 'i', 'd', ' ', 'x' };
    assert(Rejects(std::string_view(
        reinterpret_cast<const char*>(truncated.data()), truncated.size()), "ASCII STL"));

    const std::string incomplete =
        "solid broken\n"
        "facet normal 0 0 1\n"
        "outer loop\n"
        "vertex 0 0 0\n"
        "vertex 1 0 0\n"
        "endloop\n"
        "endfacet\n"
        "endsolid broken\n";
    assert(Rejects(incomplete, "exactly three vertices"));

    const std::vector<uint8_t> noTriangles(84, 0);
    assert(Rejects(std::string_view(
        reinterpret_cast<const char*>(noTriangles.data()), noTriangles.size()), "no triangles"));

    std::vector<uint8_t> nonFinite = BinaryTriangle();
    nonFinite[96] = 0;
    nonFinite[97] = 0;
    nonFinite[98] = 0xC0;
    nonFinite[99] = 0x7F;
    assert(Rejects(std::string_view(
        reinterpret_cast<const char*>(nonFinite.data()), nonFinite.size()), "non-finite"));
}

} // namespace

int main() {
    TestBinaryStl();
    TestAsciiStlAndMultipleSolids();
    TestRejectsMalformedStl();
    std::cout << "Native STL parser tests passed.\n";
    return 0;
}
