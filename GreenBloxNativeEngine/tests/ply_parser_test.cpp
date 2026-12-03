#include "../ply_parser.h"

#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <string>
#include <vector>

namespace {

void AppendU32(std::vector<uint8_t>& bytes, uint32_t value) {
    for (size_t shift = 0; shift < 32; shift += 8) {
        bytes.push_back(static_cast<uint8_t>(value >> shift));
    }
}

void AppendFloat(std::vector<uint8_t>& bytes, float value) {
    uint32_t bits = 0;
    std::memcpy(&bits, &value, sizeof(bits));
    AppendU32(bytes, bits);
}

bool Rejects(std::string_view input, std::string_view expected) {
    try {
        static_cast<void>(gbply::ParsePly(input));
    } catch (const std::runtime_error& error) {
        return std::string(error.what()).find(expected) != std::string::npos;
    }
    return false;
}

void TestAsciiWithAttributesAndPolygonFan() {
    const std::string source =
        "ply\n"
        "format ascii 1.0\n"
        "comment quad with vertex attributes\n"
        "element vertex 4\n"
        "property float x\n"
        "property float y\n"
        "property float z\n"
        "property float nx\n"
        "property float ny\n"
        "property float nz\n"
        "property float u\n"
        "property float v\n"
        "property uchar red\n"
        "property uchar green\n"
        "property uchar blue\n"
        "element face 1\n"
        "property list uchar int vertex_indices\n"
        "end_header\n"
        "0 0 0 0 0 2 0 0 255 0 0\n"
        "1 0 0 0 0 2 1 0 0 255 0\n"
        "1 1 0 0 0 2 1 1 0 0 255\n"
        "0 1 0 0 0 2 0 1 255 255 255\n"
        "4 0 1 2 3\n";
    const gbglb::Mesh mesh = gbply::ParsePly(source);
    assert(mesh.vertices.size() == 4);
    assert(mesh.indices.size() == 6);
    assert(mesh.indices[0] == 0 && mesh.indices[1] == 1 && mesh.indices[2] == 2);
    assert(mesh.indices[3] == 0 && mesh.indices[4] == 2 && mesh.indices[5] == 3);
    assert(mesh.vertices[2].texCoord[0] == 1.0f);
    assert(mesh.vertices[2].texCoord[1] == 1.0f);
    assert(mesh.vertices[0].color[0] == 1.0f);
    assert(mesh.vertices[1].color[1] == 1.0f);
    assert(std::abs(mesh.vertices[0].normal[2] - 1.0f) < 1e-6f);
}

void TestBinaryLittleEndianGeneratedNormals() {
    const std::string header =
        "ply\n"
        "format binary_little_endian 1.0\n"
        "element vertex 3\n"
        "property float x\n"
        "property float y\n"
        "property float z\n"
        "element face 1\n"
        "property list uchar uint vertex_indices\n"
        "end_header\n";
    std::vector<uint8_t> bytes(header.begin(), header.end());
    const float positions[] = { 0, 0, 0, 1, 0, 0, 0, 1, 0 };
    for (float value : positions) AppendFloat(bytes, value);
    bytes.push_back(3);
    AppendU32(bytes, 0);
    AppendU32(bytes, 1);
    AppendU32(bytes, 2);

    const std::string_view source(
        reinterpret_cast<const char*>(bytes.data()), bytes.size());
    const gbglb::Mesh mesh = gbply::ParsePly(source);
    assert(mesh.vertices.size() == 3 && mesh.indices.size() == 3);
    for (const gbglb::Vertex& vertex : mesh.vertices) {
        assert(vertex.normal[0] == 0.0f);
        assert(vertex.normal[1] == 0.0f);
        assert(vertex.normal[2] == 1.0f);
    }
}

void TestRejectsMalformedPly() {
    assert(Rejects("not ply\n", "start with 'ply'"));

    const std::string invalidIndex =
        "ply\n"
        "format ascii 1.0\n"
        "element vertex 3\n"
        "property float x\n"
        "property float y\n"
        "property float z\n"
        "element face 1\n"
        "property list uchar int vertex_indices\n"
        "end_header\n"
        "0 0 0\n1 0 0\n0 1 0\n"
        "3 0 1 9\n";
    assert(Rejects(invalidIndex, "invalid vertex index"));

    const std::string outOfRangePosition =
        "ply\n"
        "format ascii 1.0\n"
        "element vertex 3\n"
        "property double x\n"
        "property double y\n"
        "property double z\n"
        "element face 1\n"
        "property list uchar int vertex_indices\n"
        "end_header\n"
        "1e100 0 0\n1 0 0\n0 1 0\n"
        "3 0 1 2\n";
    assert(Rejects(outOfRangePosition, "out-of-range vertex position"));

    const std::string truncated =
        "ply\n"
        "format binary_little_endian 1.0\n"
        "element vertex 3\n"
        "property float x\n"
        "property float y\n"
        "property float z\n"
        "element face 1\n"
        "property list uchar int vertex_indices\n"
        "end_header\n";
    assert(Rejects(truncated, "truncated"));
}

} // namespace

int main() {
    TestAsciiWithAttributesAndPolygonFan();
    TestBinaryLittleEndianGeneratedNormals();
    TestRejectsMalformedPly();
    std::cout << "Native PLY parser tests passed.\n";
    return 0;
}
