#include "../model_collision.h"
#include "../geometry_transform.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <iterator>
#include <limits>
#include <stdexcept>
#include <vector>

namespace {

void Require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

void AddQuad(
    std::vector<gbcollision::Vec3>& vertices,
    std::vector<uint32_t>& indices,
    gbcollision::Vec3 a,
    gbcollision::Vec3 b,
    gbcollision::Vec3 c,
    gbcollision::Vec3 d) {
    const uint32_t first = static_cast<uint32_t>(vertices.size());
    vertices.insert(vertices.end(), { a, b, c, d });
    indices.insert(indices.end(), {
        first, first + 1, first + 2,
        first, first + 2, first + 3
    });
}

void AddBox(
    std::vector<gbcollision::Vec3>& vertices,
    std::vector<uint32_t>& indices,
    float minimum,
    float maximum) {
    AddQuad(vertices, indices,
        { minimum, minimum, minimum }, { maximum, minimum, minimum },
        { maximum, maximum, minimum }, { minimum, maximum, minimum });
    AddQuad(vertices, indices,
        { minimum, minimum, maximum }, { minimum, maximum, maximum },
        { maximum, maximum, maximum }, { maximum, minimum, maximum });
    AddQuad(vertices, indices,
        { minimum, minimum, minimum }, { minimum, maximum, minimum },
        { minimum, maximum, maximum }, { minimum, minimum, maximum });
    AddQuad(vertices, indices,
        { maximum, minimum, minimum }, { maximum, minimum, maximum },
        { maximum, maximum, maximum }, { maximum, maximum, minimum });
    AddQuad(vertices, indices,
        { minimum, minimum, minimum }, { minimum, minimum, maximum },
        { maximum, minimum, maximum }, { maximum, minimum, minimum });
    AddQuad(vertices, indices,
        { minimum, maximum, minimum }, { maximum, maximum, minimum },
        { maximum, maximum, maximum }, { minimum, maximum, maximum });
}

bool Contains(
    const gbglb::CollisionBox& box, float x, float y, float z) {
    return x >= box.minimum[0] && x <= box.maximum[0] &&
        y >= box.minimum[1] && y <= box.maximum[1] &&
        z >= box.minimum[2] && z <= box.maximum[2];
}

bool ContainsAny(
    const std::vector<gbglb::CollisionBox>& boxes,
    gbcollision::Vec3 point,
    float tolerance = 0.002f) {
    return std::any_of(boxes.begin(), boxes.end(), [&](const auto& box) {
        return point.x >= box.minimum[0] - tolerance &&
            point.x <= box.maximum[0] + tolerance &&
            point.y >= box.minimum[1] - tolerance &&
            point.y <= box.maximum[1] + tolerance &&
            point.z >= box.minimum[2] - tolerance &&
            point.z <= box.maximum[2] + tolerance;
    });
}

void RequireSurfaceCovered(
    const std::vector<gbcollision::Vec3>& vertices,
    const std::vector<uint32_t>& indices,
    const std::vector<gbglb::CollisionBox>& boxes,
    const char* message) {
    for (size_t index = 0; index + 2 < indices.size(); index += 3) {
        const gbcollision::Vec3 a = vertices[indices[index]];
        const gbcollision::Vec3 b = vertices[indices[index + 1]];
        const gbcollision::Vec3 c = vertices[indices[index + 2]];
        const gbcollision::Vec3 samples[] = {
            a, b, c,
            { (a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f, (a.z + b.z) * 0.5f },
            { (b.x + c.x) * 0.5f, (b.y + c.y) * 0.5f, (b.z + c.z) * 0.5f },
            { (c.x + a.x) * 0.5f, (c.y + a.y) * 0.5f, (c.z + a.z) * 0.5f },
            { (a.x + b.x + c.x) / 3.0f,
                (a.y + b.y + c.y) / 3.0f,
                (a.z + b.z + c.z) / 3.0f }
        };
        for (const gbcollision::Vec3 sample : samples) {
            Require(ContainsAny(boxes, sample, 0.0001f), message);
        }
    }
}

void DiagnoseImportedGlb(const char* path) {
    std::ifstream file(path, std::ios::binary);
    Require(file.good(), "Could not open the GLB collision diagnostic input.");
    const std::istreambuf_iterator<char> fileBegin(file);
    const std::istreambuf_iterator<char> fileEnd;
    const std::vector<char> raw(fileBegin, fileEnd);
    const std::vector<uint8_t> bytes(raw.begin(), raw.end());
    const gbglb::Mesh mesh = gbglb::ParseGlb(bytes);
    Require(!mesh.vertices.empty() && mesh.indices.size() >= 3,
        "The GLB contains no visible triangle geometry.");

    double minimum[3] = {
        std::numeric_limits<double>::max(),
        std::numeric_limits<double>::max(),
        std::numeric_limits<double>::max()
    };
    double maximum[3] = {
        std::numeric_limits<double>::lowest(),
        std::numeric_limits<double>::lowest(),
        std::numeric_limits<double>::lowest()
    };
    for (const gbglb::Vertex& vertex : mesh.vertices) {
        for (size_t axis = 0; axis < 3; ++axis) {
            minimum[axis] = std::min(minimum[axis], static_cast<double>(vertex.position[axis]));
            maximum[axis] = std::max(maximum[axis], static_cast<double>(vertex.position[axis]));
        }
    }
    double center[3]{};
    double size[3]{};
    for (size_t axis = 0; axis < 3; ++axis) {
        center[axis] = (minimum[axis] + maximum[axis]) * 0.5;
        size[axis] = std::max(maximum[axis] - minimum[axis], 0.0001);
    }

    std::vector<gbcollision::Vec3> positions;
    positions.reserve(mesh.vertices.size());
    for (const gbglb::Vertex& vertex : mesh.vertices) {
        positions.push_back({
            static_cast<float>((vertex.position[0] - center[0]) / size[0]),
            static_cast<float>((vertex.position[1] - center[1]) / size[1]),
            static_cast<float>((vertex.position[2] - center[2]) / size[2])
        });
    }

    std::vector<gbglb::CollisionBox> boxes = mesh.collisionBoxes;
    const bool authored = !boxes.empty();
    if (authored) {
        for (gbglb::CollisionBox& box : boxes) {
            for (size_t axis = 0; axis < 3; ++axis) {
                box.minimum[axis] = static_cast<float>(
                    (box.minimum[axis] - center[axis]) / size[axis]);
                box.maximum[axis] = static_cast<float>(
                    (box.maximum[axis] - center[axis]) / size[axis]);
            }
        }
    } else {
        boxes = gbcollision::BuildModelCollisionBoxes(positions, mesh.indices);
    }
    Require(!boxes.empty(), "The GLB produced no model collision boxes.");
    if (!authored) {
        RequireSurfaceCovered(positions, mesh.indices, boxes,
            "Generated model colliders do not cover the imported mesh surface.");
    }

    const size_t triangleCount = mesh.indices.size() / 3;
    const size_t triangleStride = std::max<size_t>(1, (triangleCount + 9999) / 10000);
    size_t testedSurfacePoints = 0;
    size_t coveredSurfacePoints = 0;
    double surfaceDistanceSum = 0.0;
    float maximumSurfaceDistance = 0.0f;
    for (size_t triangle = 0; triangle < triangleCount; triangle += triangleStride) {
        const gbcollision::Vec3 a = positions[mesh.indices[triangle * 3]];
        const gbcollision::Vec3 b = positions[mesh.indices[triangle * 3 + 1]];
        const gbcollision::Vec3 c = positions[mesh.indices[triangle * 3 + 2]];
        const gbcollision::Vec3 samples[] = {
            a, b, c,
            { (a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f, (a.z + b.z) * 0.5f },
            { (b.x + c.x) * 0.5f, (b.y + c.y) * 0.5f, (b.z + c.z) * 0.5f },
            { (c.x + a.x) * 0.5f, (c.y + a.y) * 0.5f, (c.z + a.z) * 0.5f },
            { (a.x + b.x + c.x) / 3.0f,
                (a.y + b.y + c.y) / 3.0f,
                (a.z + b.z + c.z) / 3.0f }
        };
        for (const gbcollision::Vec3 sample : samples) {
            ++testedSurfacePoints;
            if (ContainsAny(boxes, sample)) {
                ++coveredSurfacePoints;
                continue;
            }
            float nearestDistance = std::numeric_limits<float>::max();
            for (const gbglb::CollisionBox& box : boxes) {
                const float dx = std::max({
                    box.minimum[0] - sample.x, 0.0f, sample.x - box.maximum[0]
                });
                const float dy = std::max({
                    box.minimum[1] - sample.y, 0.0f, sample.y - box.maximum[1]
                });
                const float dz = std::max({
                    box.minimum[2] - sample.z, 0.0f, sample.z - box.maximum[2]
                });
                nearestDistance = std::min(nearestDistance,
                    std::sqrt(dx * dx + dy * dy + dz * dz));
            }
            surfaceDistanceSum += nearestDistance;
            maximumSurfaceDistance = std::max(maximumSurfaceDistance, nearestDistance);
        }
    }

    float colliderMinimum[3] = {
        std::numeric_limits<float>::max(),
        std::numeric_limits<float>::max(),
        std::numeric_limits<float>::max()
    };
    float colliderMaximum[3] = {
        std::numeric_limits<float>::lowest(),
        std::numeric_limits<float>::lowest(),
        std::numeric_limits<float>::lowest()
    };
    for (const gbglb::CollisionBox& box : boxes) {
        for (size_t axis = 0; axis < 3; ++axis) {
            colliderMinimum[axis] = std::min(colliderMinimum[axis], box.minimum[axis]);
            colliderMaximum[axis] = std::max(colliderMaximum[axis], box.maximum[axis]);
        }
    }

    constexpr size_t volumeSamplesPerAxis = 24;
    size_t occupiedVolumeSamples = 0;
    for (size_t z = 0; z < volumeSamplesPerAxis; ++z) {
        for (size_t y = 0; y < volumeSamplesPerAxis; ++y) {
            for (size_t x = 0; x < volumeSamplesPerAxis; ++x) {
                const gbcollision::Vec3 sample{
                    -0.5f + (static_cast<float>(x) + 0.5f) / volumeSamplesPerAxis,
                    -0.5f + (static_cast<float>(y) + 0.5f) / volumeSamplesPerAxis,
                    -0.5f + (static_cast<float>(z) + 0.5f) / volumeSamplesPerAxis
                };
                if (ContainsAny(boxes, sample, 0.0f)) ++occupiedVolumeSamples;
            }
        }
    }

    std::cout << "GLB collider diagnostic: vertices=" << mesh.vertices.size()
        << ", triangles=" << triangleCount
        << ", collision boxes=" << boxes.size()
        << ", source=" << (authored ? "authored" : "automatic")
        << ", sampled surface coverage=" << std::fixed << std::setprecision(1)
        << (100.0 * coveredSurfacePoints / std::max<size_t>(1, testedSurfacePoints))
        << "%, mean/max surface miss distance="
        << (surfaceDistanceSum / std::max<size_t>(1, testedSurfacePoints - coveredSurfacePoints))
        << "/" << maximumSurfaceDistance
        << ", collider bounds=("
        << colliderMinimum[0] << "," << colliderMinimum[1] << "," << colliderMinimum[2]
        << ")-(" << colliderMaximum[0] << "," << colliderMaximum[1] << "," << colliderMaximum[2]
        << "), collider volume occupancy="
        << (100.0 * occupiedVolumeSamples /
            (volumeSamplesPerAxis * volumeSamplesPerAxis * volumeSamplesPerAxis))
        << "% of normalized model bounds.\n";
}

void TestOpenModelKeepsItsPassage() {
    std::vector<gbcollision::Vec3> vertices;
    std::vector<uint32_t> indices;
    AddQuad(vertices, indices,
        { -1, 0, -1 }, { -0.65f, 0, -1 }, { -0.65f, 2, -1 }, { -1, 2, -1 });
    AddQuad(vertices, indices,
        { 0.65f, 0, -1 }, { 1, 0, -1 }, { 1, 2, -1 }, { 0.65f, 2, -1 });
    AddQuad(vertices, indices,
        { -1, 0, 0.65f }, { 1, 0, 0.65f }, { 1, 2, 0.65f }, { -1, 2, 0.65f });

    const std::vector<gbglb::CollisionBox> boxes =
        gbcollision::BuildModelCollisionBoxes(vertices, indices);
    Require(!boxes.empty(), "Model surface produced no collision boxes.");
    Require(boxes.size() < 900, "Voxel merging exceeded the configured box budget.");
    const float expectedMinimum[] = { -1.0f, 0.0f, -1.0f };
    const float expectedMaximum[] = { 1.0f, 2.0f, 0.65f };
    for (const gbglb::CollisionBox& box : boxes) {
        Require(!Contains(box, 0.0f, 1.0f, 0.0f),
            "The decomposed collider filled an open passage.");
        for (size_t axis = 0; axis < 3; ++axis) {
            Require(box.minimum[axis] >= expectedMinimum[axis] - 0.0001f &&
                box.maximum[axis] <= expectedMaximum[axis] + 0.0001f,
                "A generated collider exceeds the visible model bounds.");
        }
    }
}

void TestClosedModelFillsItsInterior() {
    std::vector<gbcollision::Vec3> vertices;
    std::vector<uint32_t> indices;
    AddBox(vertices, indices, -1.0f, 1.0f);

    const std::vector<gbglb::CollisionBox> boxes =
        gbcollision::BuildModelCollisionBoxes(vertices, indices);
    Require(!boxes.empty(), "Closed model produced no collision boxes.");
    Require(boxes.size() == 1, "A solid cube should collapse to one tight collider.");
    Require(std::any_of(boxes.begin(), boxes.end(), [](const auto& box) {
        return Contains(box, 0.0f, 0.0f, 0.0f);
    }), "Closed model has an empty collider interior.");
    Require(std::none_of(boxes.begin(), boxes.end(), [](const auto& box) {
        return Contains(box, 1.2f, 0.0f, 0.0f);
    }), "Closed model collider extends outside its visible geometry.");
}

void TestOverlappingTrianglesRemainCovered() {
    std::vector<gbcollision::Vec3> vertices;
    std::vector<uint32_t> indices;
    AddQuad(vertices, indices,
        { -1, -1, 0 }, { 1, -1, 0 }, { 1, 1, 0 }, { -1, 1, 0 });
    AddQuad(vertices, indices,
        { 0, -1, -0.05f }, { 0, 1, -0.05f },
        { 0, 1, 0.05f }, { 0, -1, 0.05f });
    AddQuad(vertices, indices,
        { -1, 0, -0.05f }, { 1, 0, -0.05f },
        { 1, 0, 0.05f }, { -1, 0, 0.05f });

    const std::vector<gbglb::CollisionBox> boxes =
        gbcollision::BuildModelCollisionBoxes(vertices, indices);
    Require(!boxes.empty(), "Intersecting model surfaces produced no colliders.");
    RequireSurfaceCovered(vertices, indices, boxes,
        "A later intersecting surface was lost while tightening colliders.");
}

void TestInvalidAndEmptyGeometry() {
    const std::vector<gbcollision::Vec3> vertices{
        { 0, 0, 0 }, { 1, 0, 0 }, { 0, 1, 0 }
    };
    const std::vector<uint32_t> invalidIndices{ 0, 1, 8 };
    Require(gbcollision::BuildModelCollisionBoxes(vertices, invalidIndices).empty(),
        "Invalid triangle indices produced a collider.");
    Require(gbcollision::BuildModelCollisionBoxes(vertices, {}).empty(),
        "Empty triangle data produced a collider.");
}

void TestRenderedModelAndTerrainKeepTheirNormalizedBounds() {
    const DirectX::XMMATRIX partWorld =
        DirectX::XMMatrixScaling(4.0f, 2.0f, 6.0f) *
        DirectX::XMMatrixTranslation(10.0f, 5.0f, -3.0f);
    const DirectX::XMMATRIX modelWorld =
        gbrender::InstanceWorldMatrix(partWorld, true);
    DirectX::XMFLOAT3 modelCorner{};
    DirectX::XMStoreFloat3(&modelCorner, DirectX::XMVector3TransformCoord(
        DirectX::XMVectorSet(0.5f, 0.5f, 0.5f, 1.0f), modelWorld));
    Require(std::abs(modelCorner.x - 12.0f) < 1e-5f &&
        std::abs(modelCorner.y - 6.0f) < 1e-5f &&
        std::abs(modelCorner.z) < 1e-5f,
        "Normalized imported geometry or Terrain was scaled differently from its collider.");

    const DirectX::XMMATRIX primitiveWorld =
        gbrender::InstanceWorldMatrix(partWorld, false);
    DirectX::XMFLOAT3 primitiveCorner{};
    DirectX::XMStoreFloat3(&primitiveCorner, DirectX::XMVector3TransformCoord(
        DirectX::XMVectorSet(1.0f, 1.0f, 1.0f, 1.0f), primitiveWorld));
    Require(std::abs(primitiveCorner.x - 12.0f) < 1e-5f &&
        std::abs(primitiveCorner.y - 6.0f) < 1e-5f &&
        std::abs(primitiveCorner.z) < 1e-5f,
        "Built-in unit geometry changed scale during model transform correction.");
}

} // namespace

int main(int argumentCount, char** arguments) {
    try {
        TestOpenModelKeepsItsPassage();
        TestClosedModelFillsItsInterior();
        TestOverlappingTrianglesRemainCovered();
        TestInvalidAndEmptyGeometry();
        TestRenderedModelAndTerrainKeepTheirNormalizedBounds();
        if (argumentCount > 1) DiagnoseImportedGlb(arguments[1]);
        std::cout << "Imported model collision tests passed.\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Imported model collision test failed: " << error.what() << '\n';
        return 1;
    }
}
