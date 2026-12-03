#include "../gltf_parser.h"

#include <algorithm>
#include <cassert>
#include <cstring>
#include <iostream>
#include <limits>
#include <string>
#include <vector>

namespace {

void AppendU32(std::vector<uint8_t>& bytes, uint32_t value) {
    bytes.push_back(static_cast<uint8_t>(value));
    bytes.push_back(static_cast<uint8_t>(value >> 8));
    bytes.push_back(static_cast<uint8_t>(value >> 16));
    bytes.push_back(static_cast<uint8_t>(value >> 24));
}

void AppendFloat(std::vector<uint8_t>& bytes, float value) {
    const uint8_t* data = reinterpret_cast<const uint8_t*>(&value);
    bytes.insert(bytes.end(), data, data + sizeof(value));
}

void AppendU16(std::vector<uint8_t>& bytes, uint16_t value) {
    bytes.push_back(static_cast<uint8_t>(value));
    bytes.push_back(static_cast<uint8_t>(value >> 8));
}

std::vector<uint8_t> MakeGlb(const std::string& json, const std::vector<uint8_t>& binary) {
    std::vector<uint8_t> jsonChunk(json.begin(), json.end());
    while (jsonChunk.size() % 4) jsonChunk.push_back(' ');
    std::vector<uint8_t> binChunk = binary;
    while (binChunk.size() % 4) binChunk.push_back(0);

    std::vector<uint8_t> file;
    AppendU32(file, 0x46546C67);
    AppendU32(file, 2);
    AppendU32(file, static_cast<uint32_t>(12 + 8 + jsonChunk.size() + 8 + binChunk.size()));
    AppendU32(file, static_cast<uint32_t>(jsonChunk.size()));
    AppendU32(file, 0x4E4F534A);
    file.insert(file.end(), jsonChunk.begin(), jsonChunk.end());
    AppendU32(file, static_cast<uint32_t>(binChunk.size()));
    AppendU32(file, 0x004E4942);
    file.insert(file.end(), binChunk.begin(), binChunk.end());
    return file;
}

std::string BasicJson(size_t byteLength, std::string accessors = R"([{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3"}])",
    std::string views = R"([{"buffer":0,"byteOffset":0,"byteLength":36}])",
    std::string primitive = R"({"attributes":{"POSITION":0}})") {
    return std::string(R"({"asset":{"version":"2.0"},"buffers":[{"byteLength":)")
        + std::to_string(byteLength) + R"(}],"bufferViews":)" + views
        + R"(,"accessors":)" + accessors + R"(,"meshes":[{"primitives":[)"
        + primitive + R"(]}],"nodes":[{"mesh":0}],"scenes":[{"nodes":[0]}]})";
}

std::vector<uint8_t> TriangleBytes() {
    std::vector<uint8_t> bytes;
    const float positions[] = { 0, 0, 0, 1, 0, 0, 0, 1, 0 };
    for (float value : positions) AppendFloat(bytes, value);
    return bytes;
}

std::vector<uint8_t> QuadBytes() {
    std::vector<uint8_t> bytes;
    const float positions[] = {
        0, 0, 0,
        1, 0, 0,
        0, 1, 0,
        1, 1, 0
    };
    for (float value : positions) AppendFloat(bytes, value);
    return bytes;
}

std::string Base64(const std::vector<uint8_t>& bytes) {
    constexpr char alphabet[] =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string encoded;
    for (size_t offset = 0; offset < bytes.size(); offset += 3) {
        const uint32_t first = bytes[offset];
        const uint32_t second = offset + 1 < bytes.size() ? bytes[offset + 1] : 0;
        const uint32_t third = offset + 2 < bytes.size() ? bytes[offset + 2] : 0;
        const uint32_t block = (first << 16) | (second << 8) | third;
        encoded.push_back(alphabet[(block >> 18) & 63]);
        encoded.push_back(alphabet[(block >> 12) & 63]);
        encoded.push_back(offset + 1 < bytes.size() ? alphabet[(block >> 6) & 63] : '=');
        encoded.push_back(offset + 2 < bytes.size() ? alphabet[block & 63] : '=');
    }
    return encoded;
}

bool Rejects(const std::vector<uint8_t>& bytes, std::string_view expected) {
    try {
        static_cast<void>(gbglb::ParseGlb(bytes));
    } catch (const std::runtime_error& error) {
        return std::string(error.what()).find(expected) != std::string::npos;
    }
    return false;
}

void TestMinimalAndGeneratedNormals() {
    const gbglb::Mesh mesh = gbglb::ParseGlb(MakeGlb(BasicJson(36), TriangleBytes()));
    assert(mesh.vertices.size() == 3);
    assert(mesh.indices.size() == 3);
    assert(mesh.indices[0] == 0 && mesh.indices[1] == 1 && mesh.indices[2] == 2);
    for (const gbglb::Vertex& vertex : mesh.vertices) {
        assert(vertex.normal[0] == 0 && vertex.normal[1] == 0 && vertex.normal[2] == 1);
    }
}

void TestTriangleStripAndFanPrimitives() {
    const std::string stripJson =
        R"({"asset":{"version":"2.0"},"buffers":[{"byteLength":48}],)"
        R"("bufferViews":[{"buffer":0,"byteLength":48}],)"
        R"("accessors":[{"bufferView":0,"componentType":5126,"count":4,"type":"VEC3"}],)"
        R"("meshes":[{"primitives":[{"mode":5,"attributes":{"POSITION":0}}]}],)"
        R"("nodes":[{"mesh":0}],"scenes":[{"nodes":[0]}]})";
    const gbglb::Mesh strip = gbglb::ParseGlb(MakeGlb(stripJson, QuadBytes()));
    assert(strip.indices == std::vector<uint32_t>({ 0, 1, 2, 2, 1, 3 }));

    std::vector<uint8_t> fanBytes = QuadBytes();
    AppendU16(fanBytes, 0);
    AppendU16(fanBytes, 1);
    AppendU16(fanBytes, 2);
    AppendU16(fanBytes, 3);
    const std::string fanJson =
        R"({"asset":{"version":"2.0"},"buffers":[{"byteLength":56}],)"
        R"("bufferViews":[{"buffer":0,"byteLength":48},{"buffer":0,"byteOffset":48,"byteLength":8}],)"
        R"("accessors":[{"bufferView":0,"componentType":5126,"count":4,"type":"VEC3"},)"
        R"({"bufferView":1,"componentType":5123,"count":4,"type":"SCALAR"}],)"
        R"("meshes":[{"primitives":[{"mode":6,"attributes":{"POSITION":0},"indices":1}]}],)"
        R"("nodes":[{"mesh":0}],"scenes":[{"nodes":[0]}]})";
    const gbglb::Mesh fan = gbglb::ParseGlb(MakeGlb(fanJson, fanBytes));
    assert(fan.indices == std::vector<uint32_t>({ 0, 1, 2, 0, 2, 3 }));
}

void TestUnsupportedLinePrimitivesDoNotAbortSceneImport() {
    const std::string mixedJson =
        R"({"asset":{"version":"2.0"},"buffers":[{"byteLength":36}],)"
        R"("bufferViews":[{"buffer":0,"byteLength":36}],)"
        R"("accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3"}],)"
        R"("meshes":[{"primitives":[{"mode":1,"attributes":{"POSITION":0}},)"
        R"({"attributes":{"POSITION":0}}]}],"nodes":[{"mesh":0}],"scenes":[{"nodes":[0]}]})";
    const gbglb::Mesh mixed = gbglb::ParseGlb(MakeGlb(mixedJson, TriangleBytes()));
    assert(mixed.vertices.size() == 3);
    assert(mixed.indices.size() == 3);
    assert(mixed.warnings.size() == 1);
    assert(mixed.warnings[0].find("mode 1") != std::string::npos);

    const std::string linesOnlyJson = BasicJson(
        36,
        R"([{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3"}])",
        R"([{"buffer":0,"byteLength":36}])",
        R"({"mode":3,"attributes":{"POSITION":0}})");
    const gbglb::Mesh linesOnly = gbglb::ParseGlb(
        MakeGlb(linesOnlyJson, TriangleBytes()));
    assert(linesOnly.vertices.empty());
    assert(linesOnly.indices.empty());
    assert(linesOnly.warnings.size() == 1);

    const std::string invalidModeJson = BasicJson(
        36,
        R"([{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3"}])",
        R"([{"buffer":0,"byteLength":36}])",
        R"({"mode":7,"attributes":{"POSITION":0}})");
    assert(Rejects(MakeGlb(invalidModeJson, TriangleBytes()), "Invalid glTF primitive mode"));
}

void TestInterleavedAttributesAndShortIndices() {
    std::vector<uint8_t> binary;
    const float interleaved[] = {
        0, 0, 0, 0, 0,
        1, 0, 0, 1, 0,
        0, 1, 0, 0, 1
    };
    for (float value : interleaved) AppendFloat(binary, value);
    AppendU16(binary, 0);
    AppendU16(binary, 1);
    AppendU16(binary, 2);
    const std::string json =
        R"({"asset":{"version":"2.0"},"buffers":[{"byteLength":66}],)"
        R"("bufferViews":[{"buffer":0,"byteLength":60,"byteStride":20},{"buffer":0,"byteOffset":60,"byteLength":6}],)"
        R"("accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3"},)"
        R"({"bufferView":0,"byteOffset":12,"componentType":5126,"count":3,"type":"VEC2"},)"
        R"({"bufferView":1,"componentType":5123,"count":3,"type":"SCALAR"}],)"
        R"("meshes":[{"primitives":[{"attributes":{"POSITION":0,"TEXCOORD_0":1},"indices":2}]}],)"
        R"("nodes":[{"mesh":0}],"scenes":[{"nodes":[0]}]})";
    const gbglb::Mesh mesh = gbglb::ParseGlb(MakeGlb(json, binary));
    assert(mesh.vertices.size() == 3 && mesh.indices.size() == 3);
    assert(mesh.vertices[1].position[0] == 1);
    assert(mesh.vertices[1].texCoord[0] == 1);
    assert(mesh.vertices[2].texCoord[1] == 1);
    assert(mesh.indices[2] == 2);
    assert(mesh.vertices[0].normal[2] == 1);
}

void TestByteAndIntIndices() {
    for (uint32_t componentType : { 5121u, 5125u }) {
        std::vector<uint8_t> binary = TriangleBytes();
        if (componentType == 5121) {
            binary.push_back(0);
            binary.push_back(1);
            binary.push_back(2);
        } else {
            AppendU32(binary, 0);
            AppendU32(binary, 1);
            AppendU32(binary, 2);
        }
        const size_t indexBytes = componentType == 5121 ? 3 : 12;
        const std::string json =
            std::string(R"({"asset":{"version":"2.0"},"buffers":[{"byteLength":)")
            + std::to_string(binary.size())
            + R"(}],"bufferViews":[{"buffer":0,"byteLength":36},{"buffer":0,"byteOffset":36,"byteLength":)"
            + std::to_string(indexBytes)
            + R"(}],"accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3"},)"
            + R"({"bufferView":1,"componentType":)" + std::to_string(componentType)
            + R"(,"count":3,"type":"SCALAR"}],"meshes":[{"primitives":[{"attributes":{"POSITION":0},"indices":1}]}],)"
            + R"("nodes":[{"mesh":0}],"scenes":[{"nodes":[0]}]})";
        const gbglb::Mesh mesh = gbglb::ParseGlb(MakeGlb(json, binary));
        assert(mesh.indices.size() == 3);
        assert(mesh.indices[0] == 0 && mesh.indices[1] == 1 && mesh.indices[2] == 2);
    }
}

void TestNodeTrsAndSceneInstances() {
    std::vector<uint8_t> binary = TriangleBytes();
    const float normals[] = { 1, 1, 0, 1, 1, 0, 1, 1, 0 };
    for (float value : normals) AppendFloat(binary, value);
    const std::string json =
        R"({"asset":{"version":"2.0"},"buffers":[{"byteLength":72}],)"
        R"("bufferViews":[{"buffer":0,"byteLength":36},{"buffer":0,"byteOffset":36,"byteLength":36}],)"
        R"("accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3"},)"
        R"({"bufferView":1,"componentType":5126,"count":3,"type":"VEC3"}],)"
        R"("meshes":[{"primitives":[{"attributes":{"POSITION":0,"NORMAL":1}}]}],)"
        R"("nodes":[{"mesh":0,"translation":[10,20,30],"rotation":[0,0,0.7071067811865476,0.7071067811865476],"scale":[2,1,1]},)"
        R"({"mesh":0,"translation":[0,5,0]}],"scenes":[{"nodes":[0]},{"nodes":[0,1]}],"scene":1})";
    const gbglb::Mesh mesh = gbglb::ParseGlb(MakeGlb(json, binary));
    assert(mesh.vertices.size() == 6 && mesh.indices.size() == 6);
    assert(std::abs(mesh.vertices[0].position[0] - 10) < 0.0001f);
    assert(std::abs(mesh.vertices[0].position[1] - 20) < 0.0001f);
    assert(std::abs(mesh.vertices[1].position[0] - 10) < 0.0001f);
    assert(std::abs(mesh.vertices[1].position[1] - 22) < 0.0001f);
    assert(std::abs(mesh.vertices[0].normal[0] + 0.8944272f) < 0.0001f);
    assert(std::abs(mesh.vertices[0].normal[1] - 0.4472136f) < 0.0001f);
    assert(std::abs(mesh.vertices[3].position[0]) < 0.0001f);
    assert(std::abs(mesh.vertices[3].position[1] - 5) < 0.0001f);
    assert(std::abs(mesh.vertices[3].normal[0] - 0.7071068f) < 0.0001f);
    assert(mesh.indices[3] == 3 && mesh.indices[5] == 5);
}

void TestNodeMatrixAndGraphValidation() {
    std::string matrixJson = BasicJson(36);
    const size_t node = matrixJson.find(R"({"mesh":0})");
    matrixJson.replace(node, std::strlen(R"({"mesh":0})"),
        R"({"mesh":0,"matrix":[2,0,0,0,0,3,0,0,0,0,1,0,4,5,6,1]})");
    const gbglb::Mesh transformed = gbglb::ParseGlb(MakeGlb(matrixJson, TriangleBytes()));
    assert(transformed.vertices[1].position[0] == 6);
    assert(transformed.vertices[1].position[1] == 5);
    assert(transformed.vertices[1].position[2] == 6);

    std::string reflectedJson = BasicJson(36);
    const size_t reflectedNode = reflectedJson.find(R"({"mesh":0})");
    reflectedJson.replace(reflectedNode, std::strlen(R"({"mesh":0})"),
        R"({"mesh":0,"matrix":[-1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1]})");
    const gbglb::Mesh reflected = gbglb::ParseGlb(MakeGlb(reflectedJson, TriangleBytes()));
    assert(reflected.indices[0] == 0 && reflected.indices[1] == 2 && reflected.indices[2] == 1);

    std::string hierarchyJson = BasicJson(36);
    const size_t hierarchyNode = hierarchyJson.find(R"({"mesh":0})");
    hierarchyJson.replace(hierarchyNode, std::strlen(R"({"mesh":0})"),
        R"({"translation":[10,0,0],"children":[1]},{"mesh":0,"translation":[0,5,0]})");
    const gbglb::Mesh hierarchy = gbglb::ParseGlb(MakeGlb(hierarchyJson, TriangleBytes()));
    assert(hierarchy.vertices[0].position[0] == 10);
    assert(hierarchy.vertices[0].position[1] == 5);

    std::string cyclicJson = BasicJson(36);
    const size_t plainNode = cyclicJson.find(R"({"mesh":0})");
    cyclicJson.replace(plainNode, std::strlen(R"({"mesh":0})"), R"({"mesh":0,"children":[0]})");
    assert(Rejects(MakeGlb(cyclicJson, TriangleBytes()), "Cycle detected"));

    std::string invalidChildJson = BasicJson(36);
    const size_t anotherPlainNode = invalidChildJson.find(R"({"mesh":0})");
    invalidChildJson.replace(anotherPlainNode, std::strlen(R"({"mesh":0})"),
        R"({"mesh":0,"children":[4]})");
    assert(Rejects(MakeGlb(invalidChildJson, TriangleBytes()), "Node child index is out of range"));
}

void TestBaseColorFactorAndVertexColors() {
    std::vector<uint8_t> binary = TriangleBytes();
    const float vertexColors[] = {
        1, 0.5f, 0.25f,
        1, 0.5f, 0.25f,
        1, 0.5f, 0.25f
    };
    for (float value : vertexColors) AppendFloat(binary, value);
    const std::string json =
        R"({"asset":{"version":"2.0"},"buffers":[{"byteLength":72}],)"
        R"("bufferViews":[{"buffer":0,"byteLength":36},{"buffer":0,"byteOffset":36,"byteLength":36}],)"
        R"("accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3"},)"
        R"({"bufferView":1,"componentType":5126,"count":3,"type":"VEC3"}],)"
        R"("materials":[{"pbrMetallicRoughness":{"baseColorFactor":[0.5,0.25,0.75,0.8]}}],)"
        R"("meshes":[{"primitives":[{"attributes":{"POSITION":0,"COLOR_0":1},"material":0}]}],)"
        R"("nodes":[{"mesh":0}],"scenes":[{"nodes":[0]}]})";
    const gbglb::Mesh colored = gbglb::ParseGlb(MakeGlb(json, binary));
    assert(std::abs(colored.vertices[0].color[0] - 0.5f) < 1e-6f);
    assert(std::abs(colored.vertices[0].color[1] - 0.125f) < 1e-6f);
    assert(std::abs(colored.vertices[0].color[2] - 0.1875f) < 1e-6f);
    assert(std::abs(colored.vertices[0].color[3] - 0.8f) < 1e-6f);

    std::vector<uint8_t> byteBinary = TriangleBytes();
    const uint8_t normalizedColors[] = {
        255, 128, 64, 255,
        255, 128, 64, 255,
        255, 128, 64, 255
    };
    byteBinary.insert(
        byteBinary.end(), normalizedColors, normalizedColors + sizeof(normalizedColors));
    const std::string byteJson =
        R"({"asset":{"version":"2.0"},"buffers":[{"byteLength":48}],)"
        R"("bufferViews":[{"buffer":0,"byteLength":36},{"buffer":0,"byteOffset":36,"byteLength":12}],)"
        R"("accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3"},)"
        R"({"bufferView":1,"componentType":5121,"normalized":true,"count":3,"type":"VEC4"}],)"
        R"("meshes":[{"primitives":[{"attributes":{"POSITION":0,"COLOR_0":1}}]}],)"
        R"("nodes":[{"mesh":0}],"scenes":[{"nodes":[0]}]})";
    const gbglb::Mesh normalized =
        gbglb::ParseGlb(MakeGlb(byteJson, byteBinary));
    assert(normalized.vertices[0].color[0] == 1.0f);
    assert(std::abs(normalized.vertices[0].color[1] - 128.0f / 255.0f) < 1e-6f);
    assert(std::abs(normalized.vertices[0].color[2] - 64.0f / 255.0f) < 1e-6f);
    assert(normalized.vertices[0].color[3] == 1.0f);
}

void TestEmbeddedBaseColorTexture() {
    std::vector<uint8_t> binary = TriangleBytes();
    const uint8_t imageBytes[] = { 0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A };
    binary.insert(binary.end(), imageBytes, imageBytes + sizeof(imageBytes));
    const std::string json =
        R"({"asset":{"version":"2.0"},"buffers":[{"byteLength":44}],)"
        R"("bufferViews":[{"buffer":0,"byteLength":36},{"buffer":0,"byteOffset":36,"byteLength":8}],)"
        R"("accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3"}],)"
        R"("images":[{"bufferView":1,"mimeType":"image/png"}],"textures":[{"source":0}],)"
        R"("materials":[{"pbrMetallicRoughness":{"baseColorTexture":{"index":0}}}],)"
        R"("meshes":[{"primitives":[{"attributes":{"POSITION":0},"material":0}]}],)"
        R"("nodes":[{"mesh":0}],"scenes":[{"nodes":[0]}]})";
    const gbglb::Mesh mesh = gbglb::ParseGlb(MakeGlb(json, binary));
    assert(mesh.baseColorMimeType == "image/png");
    assert(mesh.baseColorImage.size() == sizeof(imageBytes));
    assert(std::equal(mesh.baseColorImage.begin(), mesh.baseColorImage.end(), imageBytes));

    const std::string invalidBufferView = [&] {
        std::string value = json;
        const size_t imageView = value.find(R"("bufferView":1)");
        value.replace(imageView, std::strlen(R"("bufferView":1)"), R"("bufferView":3)");
        return value;
    }();
    assert(Rejects(MakeGlb(invalidBufferView, binary), "Image bufferView index is out of range"));

    const std::string invalidSource = [&] {
        std::string value = json;
        const size_t source = value.find(R"("source":0)");
        value.replace(source, std::strlen(R"("source":0)"), R"("source":3)");
        return value;
    }();
    assert(Rejects(MakeGlb(invalidSource, binary), "Texture image source index is out of range"));

    const std::string unsupportedMime = [&] {
        std::string value = json;
        const size_t mime = value.find("image/png");
        value.replace(mime, std::strlen("image/png"), "image/gif");
        return value;
    }();
    assert(Rejects(MakeGlb(unsupportedMime, binary),
        "Embedded base color image must be PNG or JPEG"));
}

void TestMultipleMaterialBaseColorTextures() {
    const std::vector<uint8_t> firstImage = {
        0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A
    };
    const std::vector<uint8_t> secondImage = {
        0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A, 1
    };
    const std::string json =
        R"({"asset":{"version":"2.0"},"buffers":[{"byteLength":36}],)"
        R"("bufferViews":[{"buffer":0,"byteLength":36}],)"
        R"("accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3"}],)"
        R"("images":[{"uri":"data:image/png;base64,)"
        + Base64(firstImage)
        + R"("},{"uri":"data:image/png;base64,)"
        + Base64(secondImage)
        + R"("}],"textures":[{"source":0},{"source":1}],)"
        R"("materials":[{"pbrMetallicRoughness":{"baseColorTexture":{"index":0}}},)"
        R"({"pbrMetallicRoughness":{"baseColorTexture":{"index":1}}},{}],)"
        R"("meshes":[{"primitives":[{"attributes":{"POSITION":0},"material":0},)"
        R"({"attributes":{"POSITION":0},"material":1},{"attributes":{"POSITION":0},"material":2}]}],)"
        R"("nodes":[{"mesh":0}],"scenes":[{"nodes":[0]}]})";
    const gbglb::Mesh mesh = gbglb::ParseGlb(MakeGlb(json, TriangleBytes()));
    assert(mesh.materialSections.size() == 3);
    assert(mesh.materialSections[0].firstVertex == 0);
    assert(mesh.materialSections[0].vertexCount == 3);
    assert(mesh.materialSections[0].firstIndex == 0);
    assert(mesh.materialSections[0].indexCount == 3);
    assert(mesh.materialSections[0].baseColorImageIndex == 0);
    assert(mesh.materialSections[1].firstVertex == 3);
    assert(mesh.materialSections[1].firstIndex == 3);
    assert(mesh.materialSections[1].baseColorImageIndex == 1);
    assert(mesh.materialSections[2].firstVertex == 6);
    assert(mesh.materialSections[2].firstIndex == 6);
    assert(mesh.materialSections[2].baseColorImageIndex ==
        std::numeric_limits<size_t>::max());
    assert(mesh.materialImages.size() == 2);
    assert(mesh.materialImages[0].bytes == firstImage);
    assert(mesh.materialImages[1].bytes == secondImage);
    assert(mesh.baseColorImage == firstImage);
}

void TestStandaloneGltfWithEmbeddedDataUris() {
    const std::vector<uint8_t> imageBytes = {
        0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A
    };
    const std::string gltf =
        R"({"asset":{"version":"2.0"},"buffers":[{"byteLength":36,"uri":"data:application/octet-stream;base64,)"
        + Base64(TriangleBytes())
        + R"("}],"bufferViews":[{"buffer":0,"byteLength":36}],)"
        R"("accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3"}],)"
        R"("images":[{"uri":"data:image/png;base64,)"
        + Base64(imageBytes)
        + R"("}],"textures":[{"source":0}],)"
        R"("materials":[{"pbrMetallicRoughness":{"baseColorTexture":{"index":0}}}],)"
        R"("meshes":[{"primitives":[{"attributes":{"POSITION":0},"material":0}]}],)"
        R"("nodes":[{"mesh":0}],"scenes":[{"nodes":[0]}]})";
    const gbglb::Mesh mesh = gbglb::ParseGltf(gltf);
    assert(mesh.vertices.size() == 3 && mesh.indices.size() == 3);
    assert(mesh.vertices[1].position[0] == 1.0f);
    assert(mesh.baseColorMimeType == "image/png");
    assert(mesh.baseColorImage == imageBytes);

    std::string externalBuffer = gltf;
    const size_t dataUriStart = externalBuffer.find(
        "\"data:application/octet-stream;base64,") + 1;
    const size_t encodedEnd = externalBuffer.find('"', dataUriStart);
    externalBuffer.replace(dataUriStart, encodedEnd - dataUriStart, "mesh.bin");
    assert([&] {
        try {
            static_cast<void>(gbglb::ParseGltf(externalBuffer));
        } catch (const std::runtime_error& error) {
            return std::string(error.what()).find("External glTF buffers") != std::string::npos;
        }
        return false;
    }());

    std::string invalidBase64 = gltf;
    const size_t encodedBuffer = invalidBase64.find(
        "data:application/octet-stream;base64,") +
        std::strlen("data:application/octet-stream;base64,");
    invalidBase64.replace(encodedBuffer, 4, "%%%=");
    assert([&] {
        try {
            static_cast<void>(gbglb::ParseGltf(invalidBase64));
        } catch (const std::runtime_error& error) {
            return std::string(error.what()).find("base64") != std::string::npos;
        }
        return false;
    }());

    std::string invalidBufferLength = gltf;
    const size_t byteLength = invalidBufferLength.find(R"("byteLength":36)");
    invalidBufferLength.replace(byteLength, std::strlen(R"("byteLength":36)"),
        R"("byteLength":35)");
    assert([&] {
        try {
            static_cast<void>(gbglb::ParseGltf(invalidBufferLength));
        } catch (const std::runtime_error& error) {
            return std::string(error.what()).find(
                "Data URI buffer byteLength does not match") != std::string::npos;
        }
        return false;
    }());

    std::string externalImage = gltf;
    const size_t imageUriStart = externalImage.find(
        "\"data:image/png;base64,") + 1;
    const size_t imageUriEnd = externalImage.find('"', imageUriStart);
    externalImage.replace(imageUriStart, imageUriEnd - imageUriStart, "texture.png");
    assert([&] {
        try {
            static_cast<void>(gbglb::ParseGltf(externalImage));
        } catch (const std::runtime_error& error) {
            return std::string(error.what()).find(
                "External glTF image URIs are not supported") != std::string::npos;
        }
        return false;
    }());
}

void TestNamedCompoundCollisionNodes() {
    const std::string json =
        R"({"asset":{"version":"2.0"},"buffers":[{"byteLength":36}],)"
        R"("bufferViews":[{"buffer":0,"byteLength":36}],)"
        R"("accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3"}],)"
        R"("meshes":[{"primitives":[{"attributes":{"POSITION":0}}]},)"
        R"({"primitives":[{"attributes":{"POSITION":0}}]}],)"
        R"("nodes":[{"mesh":0},{"name":"COL_Wall","translation":[2,0,0],"children":[2]},)"
        R"({"mesh":1}],"scenes":[{"nodes":[0,1]}]})";
    const gbglb::Mesh mesh = gbglb::ParseGlb(MakeGlb(json, TriangleBytes()));
    assert(mesh.vertices.size() == 3);
    assert(mesh.indices.size() == 3);
    assert(mesh.collisionBoxes.size() == 1);
    assert(mesh.collisionBoxes[0].minimum[0] == 2.0f);
    assert(mesh.collisionBoxes[0].maximum[0] == 3.0f);
    assert(mesh.collisionBoxes[0].minimum[1] == 0.0f);
    assert(mesh.collisionBoxes[0].maximum[1] == 1.0f);

    std::string invalidPrimitive = BasicJson(
        36,
        R"([{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3"}])",
        R"([{"buffer":0,"byteLength":36}])",
        R"({"attributes":{"POSITION":7}})");
    const size_t node = invalidPrimitive.find(R"({"mesh":0})");
    invalidPrimitive.replace(
        node, std::strlen(R"({"mesh":0})"), R"({"name":"BrokenNode","mesh":0})");
    assert(Rejects(MakeGlb(invalidPrimitive, TriangleBytes()),
        "glTF node 0 ('BrokenNode'), mesh 0: Accessor index is out of range"));
}

void TestMalformedChunksAndAccessorIndices() {
    std::vector<uint8_t> valid = MakeGlb(BasicJson(36), TriangleBytes());
    std::vector<uint8_t> truncated = valid;
    truncated.pop_back();
    assert(Rejects(truncated, "declared length"));

    std::vector<uint8_t> badChunkLength = valid;
    badChunkLength[12] = 0xF0;
    badChunkLength[13] = 0xFF;
    badChunkLength[14] = 0xFF;
    badChunkLength[15] = 0xFF;
    assert(Rejects(badChunkLength, "Truncated GLB chunk data"));

    const std::string invalidAccessor = BasicJson(36,
        R"([{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3"}])",
        R"([{"buffer":0,"byteLength":36}])", R"({"attributes":{"POSITION":7}})");
    assert(Rejects(MakeGlb(invalidAccessor, TriangleBytes()), "Accessor index is out of range"));
}

void TestInvalidIndicesAndUnsupportedContent() {
    std::vector<uint8_t> binary;
    const float positions[] = { 0, 0, 0, 1, 0, 0, 0, 1, 0 };
    for (float value : positions) AppendFloat(binary, value);
    AppendU16(binary, 0);
    AppendU16(binary, 1);
    AppendU16(binary, 3);
    const std::string indexed =
        R"({"asset":{"version":"2.0"},"buffers":[{"byteLength":42}],)"
        R"("bufferViews":[{"buffer":0,"byteLength":36},{"buffer":0,"byteOffset":36,"byteLength":6}],)"
        R"("accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3"},)"
        R"({"bufferView":1,"componentType":5123,"count":3,"type":"SCALAR"}],)"
        R"("meshes":[{"primitives":[{"attributes":{"POSITION":0},"indices":1}]}],)"
        R"("nodes":[{"mesh":0}],"scenes":[{"nodes":[0]}]})";
    assert(Rejects(MakeGlb(indexed, binary), "outside POSITION accessor"));

    const std::string sparse = BasicJson(36,
        R"([{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3","sparse":{}}])");
    assert(Rejects(MakeGlb(sparse, TriangleBytes()), "Sparse accessors"));

    std::string external = BasicJson(36);
    const size_t buffer = external.find(R"({"byteLength":36})");
    external.replace(buffer, std::strlen(R"({"byteLength":36})"), R"({"byteLength":36,"uri":"mesh.bin"})");
    assert(Rejects(MakeGlb(external, TriangleBytes()), "External glTF buffers"));
}

void TestInputAndVertexLimits() {
    std::vector<uint8_t> tooLarge(gbglb::kMaxFileBytes + 1, 0);
    assert(Rejects(tooLarge, "64 MiB"));

    const uint32_t vertexCount = static_cast<uint32_t>(gbglb::kMaxOutputVertices + 1);
    std::vector<uint8_t> binary(static_cast<size_t>(vertexCount) * 12, 0);
    const std::string json = BasicJson(binary.size(),
        std::string(R"([{"bufferView":0,"componentType":5126,"count":)") + std::to_string(vertexCount)
            + R"(,"type":"VEC3"}])",
        std::string(R"([{"buffer":0,"byteLength":)") + std::to_string(binary.size()) + R"(}])");
    assert(Rejects(MakeGlb(json, binary), "500,000"));
}

} // namespace

int main() {
    TestMinimalAndGeneratedNormals();
    TestTriangleStripAndFanPrimitives();
    TestUnsupportedLinePrimitivesDoNotAbortSceneImport();
    TestInterleavedAttributesAndShortIndices();
    TestByteAndIntIndices();
    TestNodeTrsAndSceneInstances();
    TestNodeMatrixAndGraphValidation();
    TestBaseColorFactorAndVertexColors();
    TestEmbeddedBaseColorTexture();
    TestMultipleMaterialBaseColorTextures();
    TestStandaloneGltfWithEmbeddedDataUris();
    TestNamedCompoundCollisionNodes();
    TestMalformedChunksAndAccessorIndices();
    TestInvalidIndicesAndUnsupportedContent();
    TestInputAndVertexLimits();
    std::cout << "Native GLB parser tests passed.\n";
    return 0;
}
