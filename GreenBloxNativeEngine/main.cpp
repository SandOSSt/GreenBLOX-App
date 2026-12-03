#define NOMINMAX
#include <windows.h>
#include <windowsx.h>
#include <d2d1.h>
#include <dwrite.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <DirectXMath.h>
#include <commdlg.h>
#include <shellapi.h>
#include <winhttp.h>
#include <wincodec.h>
#include <wrl/client.h>

#include "game_physics.h"
#include "avatar_definition.h"
#include "avatar_controller.h"
#include "avatar_rendering.h"
#include "avatar_equipment.h"
#include "dynamic_physics.h"
#include "fixed_timestep.h"
#include "gltf_parser.h"
#include "stl_parser.h"
#include "ply_parser.h"
#include "lua_runtime.h"
#include "terrain_seams.h"
#include "camera_collision.h"
#include "camera_framing.h"
#include "animation_math.h"
#include "frustum_culling.h"
#include "geometry_transform.h"
#include "model_collision.h"
#include "native_session_client.h"
#include "native_settings.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <cstdint>
#include <cstdio>
#include <cwchar>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iterator>
#include <limits>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <sstream>
#include <string_view>
#include <string>
#include <thread>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "json.h"

#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "d2d1.lib")
#pragma comment(lib, "dwrite.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "d3dcompiler.lib")
#pragma comment(lib, "comdlg32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "winhttp.lib")
#pragma comment(lib, "windowscodecs.lib")
#pragma comment(lib, "ole32.lib")

using Microsoft::WRL::ComPtr;
using namespace DirectX;

namespace {

void WriteEmbeddedOutputLine(const std::string& line);
extern bool g_externalHudEnabled;

std::string EscapeHudJsonString(std::string_view value) {
    std::string escaped;
    escaped.reserve(value.size() + 8);
    for (const unsigned char character : value) {
        switch (character) {
        case '"': escaped += "\\\""; break;
        case '\\': escaped += "\\\\"; break;
        case '\b': escaped += "\\b"; break;
        case '\f': escaped += "\\f"; break;
        case '\n': escaped += "\\n"; break;
        case '\r': escaped += "\\r"; break;
        case '\t': escaped += "\\t"; break;
        default:
            if (character < 0x20) {
                constexpr char digits[] = "0123456789abcdef";
                escaped += "\\u00";
                escaped.push_back(digits[character >> 4]);
                escaped.push_back(digits[character & 0x0f]);
            } else {
                escaped.push_back(static_cast<char>(character));
            }
        }
    }
    return escaped;
}

struct Vertex {
    XMFLOAT3 position;
    XMFLOAT3 normal;
    XMFLOAT4 color{ 1.0f, 1.0f, 1.0f, 1.0f };
    XMFLOAT2 uv{};
    XMFLOAT4 tangent{};
};

struct SceneConstants {
    XMFLOAT4X4 viewProjection;
    XMFLOAT4X4 shadowViewProjection;
    XMFLOAT4 sunDirection;
    XMFLOAT4 sunColor;
    XMFLOAT4 ambientColor;
    XMFLOAT4 groundAmbientColor;
    XMFLOAT4 fogColor;
    XMFLOAT4 fogParameters;
    XMFLOAT4 cameraPosition;
    XMFLOAT4 cameraForward;
    XMFLOAT4 lightPositionRange[16];
    XMFLOAT4 lightColorIntensity[16];
    XMFLOAT4 lightDirectionType[16];
    XMFLOAT4 lightParameters[16];
    XMFLOAT4 lightCount;
    XMFLOAT4 materialFlags;
    XMFLOAT4 shadowParameters;
    XMFLOAT4 localShadowLightIndices;
    XMFLOAT4X4 localShadowViewProjection[12];
    XMFLOAT4 waterParameters;
    XMFLOAT4 materialMapFlags;
    XMFLOAT4 environmentParameters;
    XMFLOAT4 volumetricParameters;
};

struct PostProcessConstants {
    XMFLOAT4 parameters{};
    XMFLOAT4 texelAndDirection{};
};

struct ParticleInstance {
    XMFLOAT3 position{};
    float size = 0.0f;
    XMFLOAT4 color{};
    uint32_t blendMode = 0;
};

struct ParticleState {
    XMFLOAT3 position{};
    XMFLOAT3 velocity{};
    float age = 0.0f;
    float lifetime = 0.0f;
};

struct ParticleEmitterState {
    XMFLOAT4X4 worldTransform{};
    XMFLOAT4 startColor{};
    XMFLOAT4 endColor{};
    std::vector<ParticleState> particles;
    size_t sourceEntityIndex = std::numeric_limits<size_t>::max();
    float rate = 0.0f;
    float speed = 0.0f;
    float lifetime = 1.0f;
    float size = 0.1f;
    float startSize = 0.1f;
    float endSize = 0.05f;
    float gravity = 0.0f;
    float drag = 0.0f;
    float spreadAngle = 25.0f;
    float emissiveIntensity = 0.0f;
    float spawnRemainder = 0.0f;
    uint32_t randomState = 1;
    size_t sourcePartIndex = std::numeric_limits<size_t>::max();
    uint8_t shape = 0;
    uint8_t blendMode = 0;
    bool active = true;
};

struct ParticleVertex {
    XMFLOAT2 corner{};
};

struct ParticleSceneConstants {
    XMFLOAT4X4 viewProjection{};
    XMFLOAT4 cameraRight{};
    XMFLOAT4 cameraUp{};
};

struct InstanceData {
    XMFLOAT4X4 world;
    XMFLOAT4X4 normal;
    XMFLOAT4 tint;
    XMFLOAT4 surface;
    XMFLOAT4 emissive;
    XMFLOAT4 textureTransform{ 1.0f, 1.0f, 0.0f, 0.0f };
};

static_assert(offsetof(InstanceData, tint) == 128);
static_assert(offsetof(InstanceData, surface) == 144);
static_assert(offsetof(InstanceData, emissive) == 160);
static_assert(offsetof(InstanceData, textureTransform) == 176);

enum class Shape : uint8_t {
    Block,
    Sphere,
    Capsule,
    Cylinder,
    Cone,
    Wedge,
    Plane,
    Terrain,
};

struct TerrainData {
    uint32_t resolution = 0;
    std::vector<float> heights;
    std::vector<XMFLOAT3> colors;
};

struct GeometryMaterialSection {
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    std::string baseColorTextureKey;
};

struct EmbeddedTextureData {
    std::string key;
    std::vector<uint8_t> bytes;
};

struct GeometryData {
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    std::vector<gbglb::CollisionBox> collisionBoxes;
    std::vector<GeometryMaterialSection> materialSections;
    std::vector<EmbeddedTextureData> embeddedBaseColorTextures;
    std::vector<uint8_t> embeddedBaseColorImage;
    std::string embeddedBaseColorTextureKey;
    bool hasAuthoredCollision = false;
};

struct GeometryBuffer {
    ComPtr<ID3D11Buffer> vertices;
    ComPtr<ID3D11Buffer> indices;
    UINT indexCount = 0;
};

struct AvatarEquipmentMaterialDraw {
    GeometryBuffer geometry;
    ComPtr<ID3D11ShaderResourceView> texture;
};

struct AvatarEquipmentRenderItem {
    gbavatar::EquipmentItem item;
    Shape shape = Shape::Block;
    XMFLOAT3 dimensions{ 0.34f, 0.34f, 0.34f };
    XMFLOAT3 localOffset{};
    XMFLOAT4 tint{ 1.0f, 1.0f, 1.0f, 1.0f };
    GeometryBuffer customGeometry;
    std::vector<AvatarEquipmentMaterialDraw> materialSections;
    ComPtr<ID3D11ShaderResourceView> texture;
    bool hasCustomGeometry = false;
};

struct CachedGlbGpuAsset {
    std::weak_ptr<const GeometryData> source;
    GeometryBuffer geometry;
};

using MaterialTextureUrls = std::array<std::string, 5>;

struct DrawBatch {
    Shape shape = Shape::Block;
    ComPtr<ID3D11Buffer> instances;
    ComPtr<ID3D11Buffer> visibleInstanceBuffer;
    UINT instanceCount = 0;
    UINT visibleInstanceCount = 0;
    bool transparent = false;
    XMFLOAT3 center{};
    bool hasGeometryBounds = false;
    gbrender::Sphere geometryBounds{};
    bool animatedCoins = false;
    bool dynamicInstances = false;
    std::vector<InstanceData> baseCoinInstances;
    std::vector<size_t> coinPartIndices;
    std::vector<InstanceData> baseDynamicInstances;
    std::vector<size_t> dynamicPartIndices;
    std::vector<InstanceData> cullingInstances;
    std::vector<InstanceData> visibleInstances;
    GeometryBuffer customGeometry;
    bool hasCustomGeometry = false;
    bool proceduralTerrain = false;
    ComPtr<ID3D11ShaderResourceView> texture;
    ComPtr<ID3D11ShaderResourceView> normalMapTexture;
    ComPtr<ID3D11ShaderResourceView> roughnessMapTexture;
    ComPtr<ID3D11ShaderResourceView> metalnessMapTexture;
    ComPtr<ID3D11ShaderResourceView> emissiveMapTexture;
};

struct TransparentPart {
    Shape shape = Shape::Block;
    InstanceData instance{};
    XMFLOAT3 center{};
    bool hasCustomGeometry = false;
    GeometryBuffer customGeometry;
    ComPtr<ID3D11ShaderResourceView> texture;
    ComPtr<ID3D11ShaderResourceView> normalMapTexture;
    ComPtr<ID3D11ShaderResourceView> roughnessMapTexture;
    ComPtr<ID3D11ShaderResourceView> metalnessMapTexture;
    ComPtr<ID3D11ShaderResourceView> emissiveMapTexture;
};

struct Camera {
    XMFLOAT3 position{ 0.0f, 2.4f, -8.0f };
    float yaw = 0.0f;
    float pitch = -0.3f;
    float yawTarget = 0.0f;
    float pitchTarget = -0.3f;
};

struct ScenePart {
    XMFLOAT3 position{};
    XMFLOAT3 size{ 1.0f, 1.0f, 1.0f };
    XMFLOAT3 rotation{};
    XMFLOAT4 color{ 0.6f, 0.65f, 0.7f, 1.0f };
    Shape shape = Shape::Block;
    TerrainData terrain;
    float roughness = 0.8f;
    float metalness = 0.0f;
    XMFLOAT4 emissive{};
    std::string textureUrl;
    std::string normalMapUrl;
    std::string roughnessMapUrl;
    std::string metalnessMapUrl;
    std::string emissiveMapUrl;
    XMFLOAT2 textureTiling{ 1.0f, 1.0f };
    XMFLOAT2 textureOffset{};
    XMFLOAT4 textureTint{};
    XMFLOAT4X4 worldTransform{};
    bool hasWorldTransform = false;
    std::shared_ptr<const GeometryData> customGeometry;
    std::string modelUrl;
    bool collidable = true;
    bool dynamicBody = false;
    bool scriptedPart = false;
    float bodyMass = 1.0f;
    float bodyRestitution = 0.0f;
    float bodyFriction = 0.6f;
    bool spawnLocation = false;
    bool coin = false;
    bool water = false;
    bool seat = false;
    bool hasTextureTint = false;
    bool visible = true;
    std::string entityId;
};

enum class GameplayTriggerKind {
    Coin,
    Kill,
    Checkpoint,
    Win
};

struct GameplayTrigger {
    GameplayTriggerKind kind = GameplayTriggerKind::Coin;
    gbphysics::Aabb bounds{};
    uint32_t stage = 0;
    gbphysics::Vec3 respawn{};
    size_t partIndex = 0;
    bool consumed = false;
};

struct DynamicBodyState {
    size_t partIndex = 0;
    std::string networkId;
    gbphysics::DynamicBody body{};
    gbphysics::Vec3 frameDisplacement{};
    gbphysics::Vec3 pendingNetworkDisplacement{};
    bool ownershipClaimSentDuringContact = false;
};

struct SceneLighting {
    struct Light {
        XMFLOAT4 positionRange{};
        XMFLOAT4 colorIntensity{};
        XMFLOAT4 directionType{};
        XMFLOAT4 parameters{};
    };

    XMFLOAT4 sunDirection{ -0.45f, 0.82f, -0.35f, 1.8f };
    XMFLOAT4 sunColor{ 1.0f, 1.0f, 1.0f, 1.8f };
    XMFLOAT4 ambientColor{ 0.62396f, 0.86316f, 1.0f, 0.8f };
    XMFLOAT4 groundAmbientColor{ 0.1441f, 0.2016f, 0.0844f, 0.8f };
    XMFLOAT4 skyColor{ 0.025f, 0.055f, 0.11f, 1.0f };
    XMFLOAT4 fogColor{ 0.025f, 0.055f, 0.11f, 1.0f };
    XMFLOAT4 fogParameters{};
    std::string skyboxUrl;
    float exposure = 1.02f;
    float bloomIntensity = 0.75f;
    float bloomThreshold = 1.0f;
    float ssaoIntensity = 0.55f;
    float volumetricIntensity = 0.65f;
    float volumetricAnisotropy = 0.25f;
    bool toneMapping = true;
    bool shadowsEnabled = true;
    bool bloomEnabled = true;
    bool ssaoEnabled = true;
    std::array<std::string, 7> playerColors{
        "#f5cd30", "#0a52a0", "#f5cd30", "#f5cd30", "#4b6b3b", "#4b6b3b", "#0a52a0"
    };
    gbavatar::EquipmentParseResult avatarEquipment;
    std::array<Light, 16> lights{};
    UINT lightCount = 0;
    UINT workspaceLightCount = 0;
    std::array<UINT, 2> localShadowLightIndices{};
    UINT localShadowLightCount = 0;
    bool volumetricEnabled = false;
};

constexpr wchar_t kWindowClass[] = L"GreenBloxNativeEngineWindow";
constexpr size_t kMaximumWorldBytes = 256 * 1024 * 1024;
constexpr size_t kMaximumWorldParts = 100000;
constexpr size_t kMaximumTransparentParts = 10000;
constexpr size_t kMaximumParticleEmitters = 32;
constexpr size_t kMaximumParticlesPerEmitter = 300;
constexpr size_t kMaximumParticleInstances =
    kMaximumParticleEmitters * kMaximumParticlesPerEmitter;
constexpr UINT kMaximumLocalShadowLights = 2;
constexpr UINT kLocalShadowFacesPerLight = 6;
constexpr UINT kLocalShadowArraySize =
    kMaximumLocalShadowLights * kLocalShadowFacesPerLight;
constexpr UINT kLocalShadowMapSize = 512;
constexpr size_t kMaximumTerrainResolution = 257;
constexpr size_t kMaximumTerrainVertices = 2000000;
constexpr uint64_t kCompoundColliderMask = uint64_t{ 1 } << 63;
constexpr size_t kMaximumModelBytes = 64 * 1024 * 1024;
constexpr size_t kMaximumTextureBytes = 16 * 1024 * 1024;
constexpr UINT kMaximumTextureDimension = 8192;
constexpr uint64_t kMaximumTexturePixels = 16ULL * 1024 * 1024;
constexpr size_t kMaximumModelVertices = 500000;
constexpr UINT kShadowMapSize = 1024;
constexpr UINT kPlayerAvatarPartCount =
    static_cast<UINT>(gbavatar::kAvatarPartCount);
constexpr UINT kMaximumSessionPlayers = 32;
constexpr UINT kAvatarEquipmentMaxInstanceCount =
    static_cast<UINT>(gbavatar::kMaxEquipmentItems * 3);
constexpr size_t kShapeCount = 7;
constexpr size_t kBatchShapeCount = kShapeCount + 1;
constexpr size_t kGlbInstancingThreshold = 4;
constexpr float kFixedPhysicsStep = 1.0f / 60.0f;
constexpr size_t kMaximumPhysicsStepsPerFrame = 4;

const std::string kShaderSource = std::string(R"(
cbuffer Scene : register(b0) {
    row_major float4x4 viewProjection;
    row_major float4x4 shadowViewProjection;
    float4 sunDirection;
    float4 sunColor;
    float4 ambientColor;
    float4 groundAmbientColor;
    float4 fogColor;
    float4 fogParameters;
    float4 cameraPosition;
    float4 cameraForward;
    float4 lightPositionRange[16];
    float4 lightColorIntensity[16];
    float4 lightDirectionType[16];
    float4 lightParameters[16];
    float4 lightCount;
    float4 materialFlags;
    float4 shadowParameters;
    float4 localShadowLightIndices;
    row_major float4x4 localShadowViewProjection[12];
    float4 waterParameters;
    float4 materialMapFlags;
    float4 environmentParameters;
    float4 volumetricParameters;
};

Texture2D baseColorTexture : register(t0);
Texture2D normalMapTexture : register(t1);
Texture2D roughnessMapTexture : register(t2);
Texture2D metalnessMapTexture : register(t3);
Texture2D emissiveMapTexture : register(t4);
Texture2D shadowMapTexture : register(t5);
Texture2D environmentTexture : register(t6);
Texture2DArray localShadowMapTexture : register(t7);
SamplerState baseColorSampler : register(s0);
SamplerComparisonState shadowSampler : register(s1);
SamplerState environmentSampler : register(s2);

float HashNoise(float2 samplePosition) {
    return frac(sin(dot(samplePosition, float2(127.1, 311.7))) * 43758.5453);
}

float ValueNoise(float2 samplePosition) {
    float2 cell = floor(samplePosition);
    float2 blend = frac(samplePosition);
    blend = blend * blend * (3.0 - 2.0 * blend);
    float lower = lerp(HashNoise(cell), HashNoise(cell + float2(1.0, 0.0)), blend.x);
    float upper = lerp(HashNoise(cell + float2(0.0, 1.0)), HashNoise(cell + float2(1.0, 1.0)), blend.x);
    return lerp(lower, upper, blend.y);
}

float3 LinearToSRGB(float3 color) {
    float3 low = color * 12.92;
    float3 high = 1.055 * pow(max(color, 0.0), 1.0 / 2.4) - 0.055;
    return lerp(high, low, step(color, 0.0031308));
}

float3 ACESFilmic(float3 color) {
    color = max(color, 0.0);
    return saturate((color * (2.51 * color + 0.03)) /
        (color * (2.43 * color + 0.59) + 0.14));
}

float3 EvaluateDirectBRDF(
    float3 albedo,
    float metalness,
    float roughness,
    float3 surfaceNormal,
    float3 viewDirection,
    float3 lightDirection,
    float3 radiance) {
    const float pi = 3.14159265359;
    float normalLight = saturate(dot(surfaceNormal, lightDirection));
    float normalView = max(saturate(dot(surfaceNormal, viewDirection)), 0.001);
    if (normalLight <= 0.0) return 0.0;

    float3 halfDirection = normalize(viewDirection + lightDirection);
    float normalHalf = saturate(dot(surfaceNormal, halfDirection));
    float viewHalf = saturate(dot(viewDirection, halfDirection));
    float alpha = max(roughness * roughness, 0.0025);
    float alphaSquared = alpha * alpha;
    float distributionDenominator = normalHalf * normalHalf * (alphaSquared - 1.0) + 1.0;
    float distribution = alphaSquared /
        max(pi * distributionDenominator * distributionDenominator, 0.0001);
    float geometryRemap = roughness + 1.0;
    float geometryK = geometryRemap * geometryRemap * 0.125;
    float geometryView = normalView /
        max(normalView * (1.0 - geometryK) + geometryK, 0.0001);
    float geometryLight = normalLight /
        max(normalLight * (1.0 - geometryK) + geometryK, 0.0001);
    float3 f0 = lerp(float3(0.04, 0.04, 0.04), albedo, metalness);
    float fresnelWeight = pow(1.0 - viewHalf, 5.0);
    float3 fresnel = f0 + (1.0 - f0) * fresnelWeight;
    float3 specular = distribution * geometryView * geometryLight * fresnel /
        max(4.0 * normalView * normalLight, 0.001);
    float3 diffuse = (1.0 - fresnel) * albedo * (1.0 - metalness) / pi;
    return (diffuse + specular) * radiance * normalLight;
}

struct VertexInput {
    float3 position : POSITION;
    float3 normal : NORMAL;
    float4 color : COLOR;
    float2 uv : TEXCOORD0;
    float4 tangent : TANGENT;
    float4 world0 : WORLD0;
    float4 world1 : WORLD1;
    float4 world2 : WORLD2;
    float4 world3 : WORLD3;
    float4 instanceNormal0 : INSTANCENORMAL0;
    float4 instanceNormal1 : INSTANCENORMAL1;
    float4 instanceNormal2 : INSTANCENORMAL2;
    float4 tint : TINT;
    float4 surface : SURFACE;
    float4 emissive : EMISSIVE;
    float4 textureTransform : UVTRANSFORM;
};

struct PixelInput {
    float4 position : SV_POSITION;
    float3 normal : NORMAL;
    float4 color : COLOR;
    float2 uv : TEXCOORD0;
    float4 tangent : TANGENT;
    float4 tint : TINT;
    float4 surface : SURFACE;
    float4 emissive : EMISSIVE;
    float4 mapFlags : MAPFLAGS;
    float4 shadowPosition : SHADOWPOSITION;
    float3 worldPosition : WORLDPOSITION;
    float fogDistance : FOGDISTANCE;
    float viewDepth : VIEWDEPTH;
};

struct PixelOutput {
    float4 color : SV_TARGET0;
    float linearDepth : SV_TARGET1;
};

PixelInput VSMain(VertexInput input) {
    PixelInput output;
    row_major float4x4 world = float4x4(input.world0, input.world1, input.world2, input.world3);
    row_major float3x3 normalMatrix = float3x3(input.instanceNormal0.xyz, input.instanceNormal1.xyz, input.instanceNormal2.xyz);
    float4 worldPosition = mul(float4(input.position, 1.0), world);
    output.position = mul(worldPosition, viewProjection);
    output.shadowPosition = mul(worldPosition, shadowViewProjection);
    if (materialFlags.y > 1.5) output.position.z = output.position.w * 0.99999;
    output.normal = normalize(mul(input.normal, normalMatrix));
    float orientation = determinant((float3x3)world) < 0.0 ? -1.0 : 1.0;
    output.tangent = float4(
        normalize(mul(input.tangent.xyz, (float3x3)world)),
        input.tangent.w * orientation);
    output.color = input.color;
    output.uv = input.uv * input.textureTransform.xy + input.textureTransform.zw;
    output.tint = input.tint;
    output.surface = input.surface;
    output.emissive = input.emissive;
    output.mapFlags = materialMapFlags;
    output.worldPosition = worldPosition.xyz;
    output.fogDistance = length(worldPosition.xyz - cameraPosition.xyz);
    output.viewDepth = dot(
        worldPosition.xyz - cameraPosition.xyz, cameraForward.xyz);
    return output;
}

float4 VSShadowMain(VertexInput input) : SV_POSITION {
    row_major float4x4 world = float4x4(input.world0, input.world1, input.world2, input.world3);
    return mul(mul(float4(input.position, 1.0), world), shadowViewProjection);
}

float ShadowVisibility(float4 shadowPosition) {
    if (shadowParameters.x < 0.5 || shadowPosition.w <= 0.0) return 1.0;
    float3 projected = shadowPosition.xyz / shadowPosition.w;
    float2 uv = float2(projected.x * 0.5 + 0.5, 0.5 - projected.y * 0.5);
    if (projected.z <= 0.0 || projected.z >= 1.0 ||
        any(uv <= 0.0) || any(uv >= 1.0)) return 1.0;
    float visibility = 0.0;
    [unroll]
    for (int y = -1; y <= 1; ++y) {
        [unroll]
        for (int x = -1; x <= 1; ++x) {
            float weight = (x == 0 ? 2.0 : 1.0) * (y == 0 ? 2.0 : 1.0);
            visibility += shadowMapTexture.SampleCmpLevelZero(
                shadowSampler,
                uv + float2(x, y) * shadowParameters.y,
                projected.z - shadowParameters.w) * weight;
        }
    }
    visibility /= 16.0;
    return lerp(1.0, visibility, shadowParameters.z);
}

float LocalShadowVisibility(int lightIndex, float3 worldPosition) {
    if (shadowParameters.x < 0.5) return 1.0;
    int shadowSlot = -1;
    if (abs(localShadowLightIndices.x - lightIndex) < 0.5) shadowSlot = 0;
    if (abs(localShadowLightIndices.y - lightIndex) < 0.5) shadowSlot = 1;
    if (shadowSlot < 0) return 1.0;

    int face = 0;
    if (lightDirectionType[lightIndex].w < 0.5) {
        float3 direction = worldPosition - lightPositionRange[lightIndex].xyz;
        float3 magnitude = abs(direction);
        if (magnitude.x >= magnitude.y && magnitude.x >= magnitude.z) {
            face = direction.x >= 0.0 ? 0 : 1;
        } else if (magnitude.y >= magnitude.z) {
            face = direction.y >= 0.0 ? 2 : 3;
        } else {
            face = direction.z >= 0.0 ? 4 : 5;
        }
    }

    float4 shadowPosition = mul(
        float4(worldPosition, 1.0),
        localShadowViewProjection[shadowSlot * 6 + face]);
    if (shadowPosition.w <= 0.0) return 1.0;
    float3 projected = shadowPosition.xyz / shadowPosition.w;
    float2 uv = float2(projected.x * 0.5 + 0.5, 0.5 - projected.y * 0.5);
    if (projected.z <= 0.0 || projected.z >= 1.0 ||
        any(uv <= 0.0) || any(uv >= 1.0)) return 1.0;
    float storedDepth = localShadowMapTexture.SampleLevel(
        environmentSampler, float3(uv, shadowSlot * 6 + face), 0.0).r;
    float visibility = projected.z - shadowParameters.w <= storedDepth ? 1.0 : 0.0;
    return lerp(1.0, visibility, shadowParameters.z);
}

float VolumetricShadowVisibility(float3 worldPosition) {
    if (shadowParameters.x < 0.5) return 1.0;
    float4 shadowPosition = mul(float4(worldPosition, 1.0), shadowViewProjection);
    if (shadowPosition.w <= 0.0) return 1.0;
    float3 projected = shadowPosition.xyz / shadowPosition.w;
    float2 uv = float2(projected.x * 0.5 + 0.5, 0.5 - projected.y * 0.5);
    if (projected.z <= 0.0 || projected.z >= 1.0 ||
        any(uv <= 0.0) || any(uv >= 1.0)) return 1.0;
    return shadowMapTexture.SampleCmpLevelZero(
        shadowSampler, uv, projected.z - shadowParameters.w);
}

float PhaseFunction(float cosine, float anisotropy) {
    const float pi = 3.14159265359;
    float g = clamp(anisotropy, -0.8, 0.8);
    float denominator = max(1.0 + g * g - 2.0 * g * cosine, 0.01);
    return (1.0 - g * g) / (denominator * sqrt(denominator));
}
)") + R"(
float3 VolumetricScattering(float3 worldPosition, float2 pixelPosition) {
    if (volumetricParameters.x < 0.5 || volumetricParameters.y <= 0.0 ||
        fogParameters.y < 0.5) return 0.0;
    const int sampleCount = 6;
    float3 ray = worldPosition - cameraPosition.xyz;
    float rayLength = length(ray);
    if (rayLength < 0.01) return 0.0;
    float3 rayDirection = ray / rayLength;
    float stepLength = rayLength / sampleCount;
    float density = max(fogParameters.x, 0.0);
    float jitter = HashNoise(pixelPosition) - 0.5;
    float3 scattering = 0.0;
    [loop]
    for (int sampleIndex = 0; sampleIndex < sampleCount; ++sampleIndex) {
        float travel = (sampleIndex + 0.5 + jitter * 0.8) * stepLength;
        float3 samplePosition = cameraPosition.xyz + rayDirection * travel;
        float transmittance = exp(-density * travel);
        float3 stepScattering = sunColor.rgb * sunColor.a *
            VolumetricShadowVisibility(samplePosition) *
            PhaseFunction(dot(-rayDirection, normalize(sunDirection.xyz)),
                volumetricParameters.z);
        [loop]
        for (int lightIndex = 0; lightIndex < 16; ++lightIndex) {
            if (lightIndex >= lightCount.x) break;
            float lightType = lightDirectionType[lightIndex].w;
            float3 toLight;
            float attenuation = 1.0;
            if (lightType > 1.5) {
                toLight = -lightDirectionType[lightIndex].xyz;
            } else {
                float3 lightOffset = lightPositionRange[lightIndex].xyz - samplePosition;
                float distanceToLight = length(lightOffset);
                float rangeRatio = distanceToLight / lightPositionRange[lightIndex].w;
                float rangeFade = saturate(1.0 - rangeRatio * rangeRatio);
                attenuation = rangeFade * rangeFade /
                    max(1.0 + distanceToLight * distanceToLight * 0.08, 0.1);
                toLight = lightOffset / max(distanceToLight, 0.0001);
                if (lightType > 0.5) {
                    float coneCosine = dot(-toLight,
                        normalize(lightDirectionType[lightIndex].xyz));
                    float coneFade = saturate((coneCosine - lightParameters[lightIndex].x) /
                        max(lightParameters[lightIndex].y - lightParameters[lightIndex].x, 0.0001));
                    attenuation *= coneFade * coneFade *
                        (3.0 - 2.0 * coneFade);
                }
            }
            stepScattering += lightColorIntensity[lightIndex].rgb *
                lightColorIntensity[lightIndex].a * attenuation *
                PhaseFunction(dot(-rayDirection, normalize(toLight)),
                    volumetricParameters.z);
        }
        scattering += stepScattering * transmittance;
    }
    return scattering * stepLength * density *
        volumetricParameters.y * 0.12;
}

PixelOutput PSMain(PixelInput input) {
    PixelOutput output;
    output.linearDepth = max(input.viewDepth, 0.1);
    if (materialFlags.y > 1.5) {
        float3 sky = materialFlags.x > 0.5
            ? baseColorTexture.Sample(baseColorSampler, input.uv).rgb
            : fogColor.rgb;
        if (environmentParameters.z > 0.5) {
            float3 skyDirection = normalize(input.worldPosition - cameraPosition.xyz);
            float2 cloudPosition = skyDirection.xz /
                max(skyDirection.y + 0.35, 0.2);
            float broadClouds = ValueNoise(cloudPosition * 3.0);
            float fineClouds = ValueNoise(cloudPosition * 8.5 + float2(13.7, 5.2));
            float cloudNoise = broadClouds * 0.72 + fineClouds * 0.28;
            float quality = saturate((environmentParameters.w - 1.0) / 9.0);
            float cloudCoverage = smoothstep(
                lerp(0.55, 0.47, quality), lerp(0.68, 0.61, quality), cloudNoise);
            float cloudBand = smoothstep(-0.15, 0.08, skyDirection.y) *
                (1.0 - smoothstep(0.52, 0.82, skyDirection.y));
            sky = lerp(sky, float3(0.94, 0.97, 1.0),
                cloudCoverage * cloudBand * 0.72);
        }
        sky += VolumetricScattering(input.worldPosition, input.position.xy);
        output.color = float4(sky, 1.0);
        output.linearDepth = 500.0;
        return output;
    }

    float4 baseColor = materialFlags.x > 0.5
        ? baseColorTexture.Sample(baseColorSampler, input.uv)
        : float4(1.0, 1.0, 1.0, 1.0);
    float3 albedo = input.tint.rgb * input.color.rgb * baseColor.rgb;
    if (input.surface.z > 0.5) {
        float waterTime = waterParameters.x;
        float phaseA = input.worldPosition.x * 0.075 + waterTime * 0.22
            + sin(input.worldPosition.z * 0.055 - waterTime * 0.16);
        float phaseB = input.worldPosition.z * 0.11
            - input.worldPosition.x * 0.035 - waterTime * 0.18;
        float waterVariation = sin(phaseA) * 0.55 + sin(phaseB) * 0.45;
        albedo *= 1.0 + waterVariation * 0.035;
    }
    float3 surfaceNormal = normalize(input.normal);
    if (input.mapFlags.x > 0.5) {
        float3 tangent = normalize(input.tangent.xyz -
            surfaceNormal * dot(input.tangent.xyz, surfaceNormal));
        float3 bitangent = normalize(cross(surfaceNormal, tangent)) * input.tangent.w;
        float3 sampledNormal = normalMapTexture.Sample(baseColorSampler, input.uv).xyz * 2.0 - 1.0;
        surfaceNormal = normalize(
            sampledNormal.x * tangent + sampledNormal.y * bitangent + sampledNormal.z * surfaceNormal);
    }
    float hemisphere = saturate(surfaceNormal.y * 0.5 + 0.5);
    float3 ambientLight = lerp(groundAmbientColor.rgb, ambientColor.rgb, hemisphere);
    float roughness = saturate(input.surface.x *
        (input.mapFlags.y > 0.5 ? roughnessMapTexture.Sample(baseColorSampler, input.uv).g : 1.0));
    float metalness = saturate(input.surface.y *
        (input.mapFlags.z > 0.5 ? metalnessMapTexture.Sample(baseColorSampler, input.uv).g : 1.0));
    float3 viewDirection = normalize(cameraPosition.xyz - input.worldPosition);
    float3 f0 = lerp(float3(0.04, 0.04, 0.04), albedo, metalness);
    float ambientFresnel = pow(1.0 - saturate(dot(surfaceNormal, viewDirection)), 5.0);
    float3 ambientDiffuse = albedo * (1.0 - metalness) *
        (1.0 - f0 - (1.0 - f0) * ambientFresnel);
    float3 reflectionDirection = normalize(reflect(-viewDirection, surfaceNormal));
    float reflectionHemisphere = saturate(reflectionDirection.y * 0.5 + 0.5);
    float3 environmentReflection = lerp(
        groundAmbientColor.rgb, ambientColor.rgb, reflectionHemisphere);
    if (environmentParameters.x > 0.5) {
        const float pi = 3.14159265359;
        float2 environmentUv = float2(
            atan2(reflectionDirection.z, reflectionDirection.x) / (2.0 * pi) + 0.5,
            acos(clamp(reflectionDirection.y, -1.0, 1.0)) / pi);
        environmentReflection = environmentTexture.SampleLevel(
            environmentSampler, environmentUv, roughness * environmentParameters.y).rgb;
    }
    float gloss = 0.12 + 0.48 * (1.0 - roughness) * (1.0 - roughness);
    float3 ambientSpecular = (f0 + (1.0 - f0) * ambientFresnel) *
        environmentReflection * ambientColor.a * gloss;
    float3 emissive = input.emissive.rgb * input.emissive.a;
    if (input.mapFlags.w > 0.5) {
        emissive *= emissiveMapTexture.Sample(baseColorSampler, input.uv).rgb;
    }
    float3 litColor = ambientDiffuse * ambientLight * ambientColor.a +
        ambientSpecular + emissive;
    litColor += EvaluateDirectBRDF(
        albedo,
        metalness,
        roughness,
        surfaceNormal,
        viewDirection,
        normalize(sunDirection.xyz),
        sunColor.rgb * sunColor.a * ShadowVisibility(input.shadowPosition));
    litColor += VolumetricScattering(input.worldPosition, input.position.xy);
    if (materialFlags.y > 0.5) {
        float coarse = ValueNoise(input.worldPosition.xz * 0.7);
        float detail = ValueNoise(input.worldPosition.xz * 5.0);
        litColor *= lerp(0.94, 1.06, coarse) * lerp(0.98, 1.02, detail);
    }
    [loop]
    for (int lightIndex = 0; lightIndex < 16; ++lightIndex) {
        if (lightIndex >= lightCount.x) break;
        float lightType = lightDirectionType[lightIndex].w;
        float3 toLight;
        float attenuation = 1.0;
        if (lightType > 1.5) {
            toLight = -lightDirectionType[lightIndex].xyz;
        } else {
            float3 lightOffset = lightPositionRange[lightIndex].xyz - input.worldPosition;
            float distanceToLight = length(lightOffset);
            toLight = lightOffset / max(distanceToLight, 0.0001);
            float rangeFade = saturate(
                1.0 - distanceToLight / lightPositionRange[lightIndex].w);
            attenuation = rangeFade * rangeFade * (3.0 - 2.0 * rangeFade) /
                (1.0 + distanceToLight * distanceToLight * 0.08);
            if (lightType > 0.5) {
                float coneCosine = dot(-toLight, normalize(lightDirectionType[lightIndex].xyz));
                float coneFade = saturate((coneCosine - lightParameters[lightIndex].x) /
                    max(lightParameters[lightIndex].y - lightParameters[lightIndex].x, 0.0001));
                coneFade *= coneFade * (3.0 - 2.0 * coneFade);
                attenuation *= coneFade;
            }
        }
        float3 lightColor = lightColorIntensity[lightIndex].rgb *
            lightColorIntensity[lightIndex].a * attenuation;
        lightColor *= LocalShadowVisibility(lightIndex, input.worldPosition);
        litColor += EvaluateDirectBRDF(
            albedo,
            metalness,
            roughness,
            surfaceNormal,
            viewDirection,
            normalize(toLight),
            lightColor);
    }
    float fogAmount = 1.0 - exp(-fogParameters.x * input.fogDistance);
    fogAmount *= fogParameters.y;
    float3 finalColor = lerp(litColor, fogColor.rgb, fogAmount);
    output.color = float4(finalColor, input.tint.a * input.color.a * baseColor.a);
    return output;
}
)";

const char* kPostShaderSource = R"(
cbuffer PostProcess : register(b1) {
    float4 parameters;
    float4 texelAndDirection;
};

Texture2D sourceTexture : register(t0);
Texture2D bloomTexture : register(t1);
Texture2D<float> linearDepthTexture : register(t2);
Texture2DMS<float> multisampledLinearDepth : register(t3);
SamplerState postSampler : register(s0);

struct PostInput {
    float4 position : SV_POSITION;
    float2 uv : TEXCOORD0;
};

PostInput VSPost(uint vertexId : SV_VertexID) {
    PostInput output;
    float2 position = float2((vertexId << 1) & 2, vertexId & 2);
    output.position = float4(position * float2(2.0, -2.0) + float2(-1.0, 1.0), 0.0, 1.0);
    output.uv = position;
    return output;
}

float PSResolveLinearDepth(PostInput input) : SV_TARGET {
    float resolvedDepth = 500.0;
    int sampleCount = (int)parameters.x;
    int2 pixelPosition = int2(input.position.xy);
    [unroll]
    for (int sampleIndex = 0; sampleIndex < 8; ++sampleIndex) {
        if (sampleIndex >= sampleCount) break;
        resolvedDepth = min(
            resolvedDepth,
            multisampledLinearDepth.Load(pixelPosition, sampleIndex));
    }
    return resolvedDepth;
}

float4 PSBloomExtract(PostInput input) : SV_TARGET {
    float3 color = sourceTexture.Sample(postSampler, input.uv).rgb;
    float brightness = max(color.r, max(color.g, color.b));
    float softKnee = max(parameters.y, 0.0001);
    float softContribution = clamp(
        brightness - parameters.x + softKnee, 0.0, softKnee * 2.0);
    softContribution = softContribution * softContribution /
        (4.0 * softKnee + 0.0001);
    float contribution = max(brightness - parameters.x, softContribution) /
        max(brightness, 0.0001);
    return float4(color * contribution, 1.0);
}

float4 PSBloomBlur(PostInput input) : SV_TARGET {
    float2 stepUv = texelAndDirection.xy * texelAndDirection.zw;
    float3 color = sourceTexture.Sample(postSampler, input.uv).rgb * 0.227027;
    color += sourceTexture.Sample(postSampler, input.uv + stepUv * 1.384615).rgb * 0.316216;
    color += sourceTexture.Sample(postSampler, input.uv - stepUv * 1.384615).rgb * 0.316216;
    color += sourceTexture.Sample(postSampler, input.uv + stepUv * 3.230769).rgb * 0.070270;
    color += sourceTexture.Sample(postSampler, input.uv - stepUv * 3.230769).rgb * 0.070270;
    return float4(color, 1.0);
}

float3 ACESFilmic(float3 color) {
    color = max(color, 0.0);
    return saturate((color * (2.51 * color + 0.03)) /
        (color * (2.43 * color + 0.59) + 0.14));
}

float3 LinearToSRGB(float3 color) {
    float3 low = color * 12.92;
    float3 high = 1.055 * pow(max(color, 0.0), 1.0 / 2.4) - 0.055;
    return lerp(high, low, step(color, 0.0031308));
}

float ScreenSpaceOcclusion(float2 uv, float centerDepth) {
    if (texelAndDirection.w <= 0.0 || centerDepth >= 499.0) return 0.0;
    const float pi = 3.14159265359;
    float radiusPixels = min(
        texelAndDirection.z + centerDepth * 0.012, 14.0);
    float2 radiusUv = texelAndDirection.xy * radiusPixels;
    float occlusion = 0.0;
    [unroll]
    for (int sampleIndex = 0; sampleIndex < 8; ++sampleIndex) {
        float angle = (sampleIndex + 0.5) * (2.0 * pi / 8.0);
        float2 offset = float2(cos(angle), sin(angle)) * radiusUv;
        float neighborDepth = linearDepthTexture.SampleLevel(
            postSampler, uv + offset, 0);
        if (neighborDepth >= 499.0) continue;
        float depthDelta = centerDepth - neighborDepth;
        float rangeFade = saturate(
            1.0 - abs(depthDelta) / max(centerDepth * 0.06, 0.15));
        occlusion += smoothstep(0.08, 0.3, depthDelta) * rangeFade;
    }
    return saturate(occlusion * 0.32);
}

float4 PSComposite(PostInput input) : SV_TARGET {
    float3 color = sourceTexture.Sample(postSampler, input.uv).rgb;
    if (texelAndDirection.w > 0.0) {
        float centerDepth = linearDepthTexture.SampleLevel(
            postSampler, input.uv, 0);
        float occlusion = ScreenSpaceOcclusion(input.uv, centerDepth);
        color *= 1.0 - occlusion * texelAndDirection.w;
    }
    if (parameters.y > 0.0) {
        color += bloomTexture.Sample(postSampler, input.uv).rgb * parameters.y;
    }
    color *= parameters.z;
    if (parameters.w > 0.5) color = ACESFilmic(color);
    else color = saturate(color);
    return float4(LinearToSRGB(color), 1.0);
}
)";

const char* kParticleShaderSource = R"(
cbuffer ParticleScene : register(b1) {
    row_major float4x4 viewProjection;
    float4 cameraRight;
    float4 cameraUp;
};

struct ParticleInput {
    float2 corner : CORNER;
    float3 center : CENTER;
    float size : SIZE;
    float4 color : COLOR;
    uint blendMode : BLENDMODE;
};

struct ParticleOutput {
    float4 position : SV_POSITION;
    float2 uv : TEXCOORD0;
    float4 color : COLOR;
    nointerpolation uint blendMode : BLENDMODE;
};

ParticleOutput VSParticle(ParticleInput input) {
    ParticleOutput output;
    float3 worldPosition = input.center +
        cameraRight.xyz * input.corner.x * input.size +
        cameraUp.xyz * input.corner.y * input.size;
    output.position = mul(float4(worldPosition, 1.0), viewProjection);
    output.uv = input.corner * 0.5 + 0.5;
    output.color = input.color;
    output.blendMode = input.blendMode;
    return output;
}

float4 PSParticle(ParticleOutput input) : SV_TARGET {
    float radius = length(input.uv - 0.5) * 2.0;
    float alpha = 1.0 - smoothstep(0.68, 1.0, radius);
    if (alpha < 0.01) discard;
    if (input.blendMode > 0) {
        return float4(input.color.rgb * input.color.a * alpha,
            input.color.a * alpha);
    }
    return float4(input.color.rgb, input.color.a * alpha);
}
)";

constexpr size_t kMaximumNativeErrorLogBytes = 256 * 1024;

void WriteNativeErrorLog(std::string_view message) {
    wchar_t errorLogPath[32768]{};
    const DWORD errorLogLength = GetEnvironmentVariableW(
        L"GREENBLOX_NATIVE_ERROR_LOG",
        errorLogPath,
        static_cast<DWORD>(std::size(errorLogPath)));
    if (errorLogLength == 0 || errorLogLength >= std::size(errorLogPath)) return;

    const std::filesystem::path logPath(errorLogPath);
    std::ofstream errorLog(logPath, std::ios::app | std::ios::binary);
    if (!errorLog) return;
    if (message.size() > kMaximumNativeErrorLogBytes) {
        message.remove_prefix(message.size() - kMaximumNativeErrorLogBytes);
    }
    errorLog.write(message.data(), static_cast<std::streamsize>(message.size()));
    if (message.empty() || message.back() != '\n') errorLog.put('\n');
    const std::streamoff logSize = static_cast<std::streamoff>(errorLog.tellp());
    errorLog.close();
    if (logSize <= static_cast<std::streamoff>(kMaximumNativeErrorLogBytes)) return;

    std::ifstream currentLog(logPath, std::ios::binary);
    if (!currentLog) return;
    currentLog.seekg(logSize - static_cast<std::streamoff>(kMaximumNativeErrorLogBytes));
    std::vector<char> tail(kMaximumNativeErrorLogBytes);
    currentLog.read(tail.data(), static_cast<std::streamsize>(tail.size()));
    const std::streamsize tailSize = currentLog.gcount();
    currentLog.close();
    if (tailSize <= 0) return;
    std::ofstream trimmedLog(logPath, std::ios::binary | std::ios::trunc);
    if (trimmedLog) trimmedLog.write(tail.data(), tailSize);
}

void WriteNativeErrorLog(std::wstring_view message) {
    if (message.empty() || message.size() > static_cast<size_t>(std::numeric_limits<int>::max())) return;
    const int messageLength = static_cast<int>(message.size());
    const int byteCount = WideCharToMultiByte(
        CP_UTF8, WC_ERR_INVALID_CHARS, message.data(), messageLength, nullptr, 0, nullptr, nullptr);
    if (byteCount <= 0) return;

    std::string utf8(static_cast<size_t>(byteCount), '\0');
    if (WideCharToMultiByte(
        CP_UTF8, WC_ERR_INVALID_CHARS, message.data(), messageLength,
        utf8.data(), byteCount, nullptr, nullptr) == byteCount) {
        WriteNativeErrorLog(utf8);
    }
}

std::filesystem::path NativeSettingsPath(std::string& error) {
    std::array<wchar_t, 32768> localAppData{};
    const DWORD length = GetEnvironmentVariableW(
        L"LOCALAPPDATA",
        localAppData.data(),
        static_cast<DWORD>(localAppData.size()));
    if (length == 0 || length >= localAppData.size()) {
        error = "Could not locate the local application data directory.";
        return {};
    }
    return std::filesystem::path(localAppData.data()) /
        L"GreenBlox" / L"NativeEngineSettings.cfg";
}

std::wstring Utf8ToWideForTitle(std::string_view text) {
    if (text.empty() || text.size() > static_cast<size_t>(std::numeric_limits<int>::max())) return {};
    const int count = MultiByteToWideChar(
        CP_UTF8, MB_ERR_INVALID_CHARS, text.data(),
        static_cast<int>(text.size()), nullptr, 0);
    if (count <= 0) return {};
    std::wstring result(static_cast<size_t>(count), L'\0');
    if (MultiByteToWideChar(
            CP_UTF8, MB_ERR_INVALID_CHARS, text.data(),
            static_cast<int>(text.size()), result.data(), count) != count) {
        return {};
    }
    return result;
}

std::wstring ReadEnvironmentVariable(const wchar_t* name) {
    const DWORD length = GetEnvironmentVariableW(name, nullptr, 0);
    if (length == 0) return {};
    std::wstring value(static_cast<size_t>(length), L'\0');
    const DWORD read = GetEnvironmentVariableW(name, value.data(), length);
    if (read == 0 || read >= length) return {};
    value.resize(read);
    return value;
}

std::string WideToUtf8(std::wstring_view text) {
    if (text.empty()) return {};
    if (text.size() > static_cast<size_t>(std::numeric_limits<int>::max())) {
        throw std::runtime_error("Native launch value exceeds the Windows string limit.");
    }
    const int count = WideCharToMultiByte(
        CP_UTF8, WC_ERR_INVALID_CHARS, text.data(),
        static_cast<int>(text.size()), nullptr, 0, nullptr, nullptr);
    if (count <= 0) throw std::runtime_error("Native launch value is not valid UTF-16.");
    std::string result(static_cast<size_t>(count), '\0');
    if (WideCharToMultiByte(
            CP_UTF8, WC_ERR_INVALID_CHARS, text.data(),
            static_cast<int>(text.size()), result.data(), count, nullptr, nullptr) != count) {
        throw std::runtime_error("Could not encode a native launch value.");
    }
    return result;
}

bool ReadBooleanEnvironment(const wchar_t* name, bool fallback) {
    const std::wstring value = ReadEnvironmentVariable(name);
    if (value.empty()) return fallback;
    if (value == L"1") return true;
    if (value == L"0") return false;
    throw std::runtime_error("Invalid boolean native engine setting.");
}

double ReadNumberEnvironment(
    const wchar_t* name, double fallback, double minimum, double maximum) {
    const std::wstring value = ReadEnvironmentVariable(name);
    if (value.empty()) return fallback;
    wchar_t* end = nullptr;
    const double number = std::wcstod(value.c_str(), &end);
    if (!end || end == value.c_str() || *end != L'\0' || !std::isfinite(number) ||
        number < minimum || number > maximum) {
        throw std::runtime_error("Native engine numeric setting is outside its supported range.");
    }
    return number;
}

void SetNativeLoadingProgress(int progress, std::wstring_view message);

class Engine {
public:
    bool Initialize(HWND window) {
        window_ = window;
        wchar_t qualitySetting[32]{};
        const DWORD qualityLength = GetEnvironmentVariableW(
            L"GREENBLOX_GRAPHICS_QUALITY",
            qualitySetting,
            static_cast<DWORD>(std::size(qualitySetting)));
        const std::wstring_view quality = qualityLength < std::size(qualitySetting)
            ? std::wstring_view(qualitySetting, qualityLength)
            : std::wstring_view{};
        graphicsQuality_ = quality == L"low" ? 2 :
            quality == L"medium" ? 4 :
            quality == L"high" ? 7 :
            quality == L"ultra" ? 10 : 6;
        antiAliasingEnabled_ = ReadBooleanEnvironment(
            L"GREENBLOX_NATIVE_ANTIALIASING", true);
        vsyncEnabled_ = ReadBooleanEnvironment(L"GREENBLOX_NATIVE_VSYNC", true);
        const std::wstring fpsSetting = ReadEnvironmentVariable(L"GREENBLOX_NATIVE_FPS_LIMIT");
        if (fpsSetting == L"30") maximumFps_ = 30;
        else if (fpsSetting == L"60") maximumFps_ = 60;
        else if (fpsSetting == L"120") maximumFps_ = 120;
        else if (fpsSetting.empty() || fpsSetting == L"unlimited") maximumFps_ = 0;
        else throw std::runtime_error("Invalid native engine FPS limit setting.");
        fieldOfViewDegrees_ = static_cast<float>(ReadNumberEnvironment(
            L"GREENBLOX_NATIVE_FOV", 65.0, 55.0, 120.0));
        nativeSensitivity_ = static_cast<float>(ReadNumberEnvironment(
            L"GREENBLOX_NATIVE_MOUSE_SENSITIVITY", 0.0018, 0.0006, 0.0042));
        particleEffectsPreference_ = ReadBooleanEnvironment(
            L"GREENBLOX_NATIVE_PARTICLES", true);
        particleEffectsEnabled_ = particleEffectsPreference_ && graphicsQuality_ > 2;
        cloudsEnabled_ = graphicsQuality_ > 2;
        const std::array<UINT, 3> samplePreference = !antiAliasingEnabled_ || quality == L"low"
            ? std::array<UINT, 3>{ 1u, 1u, 1u }
            : quality == L"medium"
                ? std::array<UINT, 3>{ 2u, 1u, 1u }
                : std::array<UINT, 3>{ 4u, 2u, 1u };
        RECT client{};
        GetClientRect(window_, &client);
        width_ = static_cast<UINT>(std::max<LONG>(1, client.right - client.left));
        height_ = static_cast<UINT>(std::max<LONG>(1, client.bottom - client.top));

        DXGI_SWAP_CHAIN_DESC swapDescription{};
        swapDescription.BufferDesc.Width = width_;
        swapDescription.BufferDesc.Height = height_;
        swapDescription.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        swapDescription.BufferDesc.RefreshRate.Numerator = 60;
        swapDescription.BufferDesc.RefreshRate.Denominator = 1;
        swapDescription.SampleDesc.Count = 1;
        swapDescription.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        swapDescription.BufferCount = 2;
        swapDescription.OutputWindow = window_;
        swapDescription.Windowed = TRUE;
        swapDescription.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

        constexpr D3D_FEATURE_LEVEL featureLevels[] = {
            D3D_FEATURE_LEVEL_11_0,
            D3D_FEATURE_LEVEL_10_1,
            D3D_FEATURE_LEVEL_10_0
        };
        D3D_FEATURE_LEVEL obtainedLevel{};
        const HRESULT deviceResult = D3D11CreateDeviceAndSwapChain(
            nullptr,
            D3D_DRIVER_TYPE_HARDWARE,
            nullptr,
            D3D11_CREATE_DEVICE_BGRA_SUPPORT,
            featureLevels,
            static_cast<UINT>(std::size(featureLevels)),
            D3D11_SDK_VERSION,
            &swapDescription,
            swapChain_.GetAddressOf(),
            device_.GetAddressOf(),
            &obtainedLevel,
            context_.GetAddressOf());
        if (FAILED(deviceResult)) {
            ShowFailure(L"Direct3D 11 hardware initialization failed.", deviceResult);
            return false;
        }
        WriteNativeErrorLog("startup: Direct3D device and swap chain created");
        multisampledDepthResolveSupported_ =
            obtainedLevel >= D3D_FEATURE_LEVEL_10_1;
        if (!CreateGpuProfileQueries()) return false;
        WriteNativeErrorLog("startup: GPU profiling queries created");

        for (const UINT sampleCount : samplePreference) {
            if (sampleCount == 1) break;
            if (sampleCount > 1 && obtainedLevel < D3D_FEATURE_LEVEL_10_1) continue;
            UINT colorQualityLevels = 0;
            UINT depthQualityLevels = 0;
            const HRESULT colorResult = device_->CheckMultisampleQualityLevels(
                DXGI_FORMAT_R16G16B16A16_FLOAT, sampleCount, &colorQualityLevels);
            const HRESULT depthResult = device_->CheckMultisampleQualityLevels(
                DXGI_FORMAT_D24_UNORM_S8_UINT, sampleCount, &depthQualityLevels);
            UINT linearDepthQualityLevels = 0;
            const HRESULT linearDepthResult = device_->CheckMultisampleQualityLevels(
                DXGI_FORMAT_R32_FLOAT, sampleCount, &linearDepthQualityLevels);
            if (SUCCEEDED(colorResult) && SUCCEEDED(depthResult) &&
                SUCCEEDED(linearDepthResult) && colorQualityLevels > 0 &&
                depthQualityLevels > 0 && linearDepthQualityLevels > 0) {
                sampleCount_ = sampleCount;
                sampleQuality_ = std::min(
                    colorQualityLevels,
                    std::min(depthQualityLevels, linearDepthQualityLevels)) - 1;
                break;
            }
        }

        if (!CreateHudFactories()) return false;
        WriteNativeErrorLog("startup: HUD factories created");
        if (!CreateRenderTargets()) return false;
        WriteNativeErrorLog("startup: render targets created");
        if (!CreateShadowResources()) return false;
        WriteNativeErrorLog("startup: shadow resources created");
        if (!CreatePipeline()) return false;
        WriteNativeErrorLog("startup: shader pipeline created");
        if (!CreateGeometries()) return false;
        WriteNativeErrorLog("startup: render geometries created");
        if (!CreateParticleResources()) return false;
        WriteNativeErrorLog("startup: particle resources created");
        if (!CreatePlayerInstanceBuffer()) return false;
        WriteNativeErrorLog("startup: player instance buffer created");
        if (!CreateAvatarEquipmentInstanceBuffer()) return false;
        WriteNativeErrorLog("startup: avatar equipment buffer created");
        if (!CreateSkyboxInstanceBuffer()) return false;
        WriteNativeErrorLog("startup: skybox buffer created");
        RAWINPUTDEVICE mouseDevice{};
        mouseDevice.usUsagePage = 0x01;
        mouseDevice.usUsage = 0x02;
        mouseDevice.hwndTarget = window_;
        if (!RegisterRawInputDevices(&mouseDevice, 1, sizeof(mouseDevice))) {
            ShowFailure(L"Could not initialize raw mouse input.", HRESULT_FROM_WIN32(GetLastError()));
            return false;
        }
        CreateDemoScene();
        WriteNativeErrorLog("startup: demo scene created");
        if (!BuildBatches(parts_, batches_, transparentParts_, transparentInstanceBuffer_)) return false;
        WriteNativeErrorLog("startup: demo scene batches created");

        D3D11_DEPTH_STENCIL_DESC depthDescription{};
        depthDescription.DepthEnable = TRUE;
        depthDescription.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
        depthDescription.DepthFunc = D3D11_COMPARISON_LESS;
        if (FAILED(device_->CreateDepthStencilState(&depthDescription, depthState_.GetAddressOf()))) {
            ShowFailure(L"Could not create the depth state.", E_FAIL);
            return false;
        }
        D3D11_DEPTH_STENCIL_DESC studioGizmoDepthDescription{};
        studioGizmoDepthDescription.DepthEnable = FALSE;
        studioGizmoDepthDescription.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
        studioGizmoDepthDescription.DepthFunc = D3D11_COMPARISON_ALWAYS;
        if (FAILED(device_->CreateDepthStencilState(
                &studioGizmoDepthDescription, studioGizmoDepthState_.GetAddressOf()))) {
            ShowFailure(L"Could not create the Studio gizmo depth state.", E_FAIL);
            return false;
        }

        D3D11_DEPTH_STENCIL_DESC transparentDepthDescription = depthDescription;
        transparentDepthDescription.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
        if (FAILED(device_->CreateDepthStencilState(
            &transparentDepthDescription, transparentDepthState_.GetAddressOf()))) {
            ShowFailure(L"Could not create the transparent depth state.", E_FAIL);
            return false;
        }

        D3D11_BLEND_DESC blendDescription{};
        blendDescription.IndependentBlendEnable = TRUE;
        blendDescription.RenderTarget[0].BlendEnable = TRUE;
        blendDescription.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA;
        blendDescription.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
        blendDescription.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
        blendDescription.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
        blendDescription.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
        blendDescription.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
        blendDescription.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
        blendDescription.RenderTarget[1].RenderTargetWriteMask = 0;
        if (FAILED(device_->CreateBlendState(&blendDescription, blendState_.GetAddressOf()))) {
            ShowFailure(L"Could not create the transparency blend state.", E_FAIL);
            return false;
        }
        D3D11_BLEND_DESC additiveBlendDescription = blendDescription;
        additiveBlendDescription.RenderTarget[0].SrcBlend = D3D11_BLEND_ONE;
        additiveBlendDescription.RenderTarget[0].DestBlend = D3D11_BLEND_ONE;
        additiveBlendDescription.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
        additiveBlendDescription.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ONE;
        if (FAILED(device_->CreateBlendState(
            &additiveBlendDescription, additiveBlendState_.GetAddressOf()))) {
            ShowFailure(L"Could not create the additive particle blend state.", E_FAIL);
            return false;
        }

        D3D11_RASTERIZER_DESC rasterizerDescription{};
        rasterizerDescription.FillMode = D3D11_FILL_SOLID;
        rasterizerDescription.CullMode = D3D11_CULL_NONE;
        rasterizerDescription.MultisampleEnable = TRUE;
        rasterizerDescription.DepthClipEnable = TRUE;
        if (FAILED(device_->CreateRasterizerState(&rasterizerDescription, rasterizerState_.GetAddressOf()))) {
            ShowFailure(L"Could not create the rasterizer state.", E_FAIL);
            return false;
        }
        D3D11_RASTERIZER_DESC shadowRasterizerDescription = rasterizerDescription;
        shadowRasterizerDescription.DepthBias = 1000;
        shadowRasterizerDescription.SlopeScaledDepthBias = 1.5f;
        if (FAILED(device_->CreateRasterizerState(
            &shadowRasterizerDescription, shadowRasterizerState_.GetAddressOf()))) {
            ShowFailure(L"Could not create the shadow rasterizer state.", E_FAIL);
            return false;
        }
        D3D11_RASTERIZER_DESC collisionDebugRasterizerDescription = rasterizerDescription;
        collisionDebugRasterizerDescription.FillMode = D3D11_FILL_WIREFRAME;
        if (FAILED(device_->CreateRasterizerState(
            &collisionDebugRasterizerDescription,
            collisionDebugRasterizerState_.GetAddressOf()))) {
            ShowFailure(L"Could not create the collision debug rasterizer state.", E_FAIL);
            return false;
        }

        context_->OMSetDepthStencilState(depthState_.Get(), 0);
        context_->RSSetState(rasterizerState_.Get());
        context_->IASetInputLayout(inputLayout_.Get());
        context_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        context_->VSSetShader(vertexShader_.Get(), nullptr, 0);
        context_->PSSetShader(pixelShader_.Get(), nullptr, 0);
        context_->VSSetConstantBuffers(0, 1, constantBuffer_.GetAddressOf());
        context_->PSSetConstantBuffers(0, 1, constantBuffer_.GetAddressOf());

        const auto now = Clock::now();
        previousFrame_ = now;
        fpsWindowStart_ = now;
        return true;
    }

    void Resize(UINT width, UINT height) {
        if (!swapChain_ || width == 0 || height == 0) return;
        if (width_ != width || height_ != height) {
            gpuProfileEmaMs_.fill(0.0);
            gpuProfileEmaInitialized_.fill(false);
        }
        width_ = width;
        height_ = height;
        if (firstPersonMouseLocked_) CenterFirstPersonMouseCursor();
        context_->OMSetRenderTargets(0, nullptr, nullptr);
        ID3D11ShaderResourceView* noResources[8]{};
        context_->PSSetShaderResources(0, static_cast<UINT>(std::size(noResources)), noResources);
        hudDimBrush_.Reset();
        hudPanelBrush_.Reset();
        hudButtonBrush_.Reset();
        hudBorderBrush_.Reset();
        hudTextBrush_.Reset();
        hudNameOutlineBrush_.Reset();
        hudBubbleBrush_.Reset();
        hudBubbleTextBrush_.Reset();
        hudAccentBrush_.Reset();
        hudWarningBrush_.Reset();
        renderTarget_.Reset();
        hudRenderTarget_.Reset();
        renderTargetTexture_.Reset();
        backBuffer_.Reset();
        backBufferRenderTarget_.Reset();
        sceneTexture_.Reset();
        sceneShaderView_.Reset();
        linearDepthMsaaTexture_.Reset();
        linearDepthMsaaShaderView_.Reset();
        linearDepthTexture_.Reset();
        linearDepthRenderTarget_.Reset();
        linearDepthResolveRenderTarget_.Reset();
        linearDepthShaderView_.Reset();
        bloomTextureA_.Reset();
        bloomTextureB_.Reset();
        bloomRenderTargetA_.Reset();
        bloomRenderTargetB_.Reset();
        bloomShaderViewA_.Reset();
        bloomShaderViewB_.Reset();
        depthView_.Reset();
        depthTexture_.Reset();

        const HRESULT resizeResult = swapChain_->ResizeBuffers(0, width_, height_, DXGI_FORMAT_UNKNOWN, 0);
        if (FAILED(resizeResult)) {
            ShowFailure(L"Could not resize the Direct3D buffers.", resizeResult);
            PostQuitMessage(1);
        } else if (!CreateRenderTargets()) {
            PostQuitMessage(1);
        }
    }

    void Look(float dx, float dy) {
        camera_.yawTarget -= dx * nativeSensitivity_;
        camera_.pitchTarget = std::clamp(
            camera_.pitchTarget - dy * nativeSensitivity_, -1.35f, 1.35f);
    }

    void Zoom(float wheelDelta) {
        if (!applicationActive_ || !playerMode_ || wheelDelta == 0.0f) return;
        const float steps = wheelDelta / static_cast<float>(WHEEL_DELTA);
        const float magnitude = std::max(0.25f, cameraFollowTargetDistance_ * 0.16f);
        cameraFollowTargetDistance_ = std::clamp(
            cameraFollowTargetDistance_ - steps * magnitude, 0.0f, 22.0f);
    }

    bool FirstPersonMouseLocked() const {
        return firstPersonMouseLocked_;
    }

    void CenterFirstPersonMouseCursor() const {
        RECT client{};
        if (!window_ || !GetClientRect(window_, &client)) return;
        POINT clipTopLeft{ client.left, client.top };
        POINT clipBottomRight{ client.right, client.bottom };
        if (ClientToScreen(window_, &clipTopLeft) &&
            ClientToScreen(window_, &clipBottomRight)) {
            const RECT clipBounds{
                clipTopLeft.x,
                clipTopLeft.y,
                clipBottomRight.x,
                clipBottomRight.y
            };
            ClipCursor(&clipBounds);
        }
        POINT center{
            (client.left + client.right) / 2,
            (client.top + client.bottom) / 2
        };
        if (ClientToScreen(window_, &center)) SetCursorPos(center.x, center.y);
    }

    void SynchronizeFirstPersonMouseLock() {
        const bool shouldLock = applicationActive_ && playerMode_ &&
            !menuOpen_ && !chatInputActive_ &&
            gbphysics::IsFirstPersonCameraRequested(cameraFollowTargetDistance_);
        if (shouldLock == firstPersonMouseLocked_) return;
        firstPersonMouseLocked_ = shouldLock;
        if (firstPersonMouseLocked_) {
            previousCursor_ = SetCursor(nullptr);
            cursorDisplayShowCalls_ = 0;
            int displayCount = 0;
            do {
                displayCount = ShowCursor(FALSE);
                ++cursorDisplayShowCalls_;
            } while (displayCount >= 0);
            CenterFirstPersonMouseCursor();
        } else {
            ClipCursor(nullptr);
            for (int i = 0; i < cursorDisplayShowCalls_; ++i) {
                ShowCursor(TRUE);
            }
            cursorDisplayShowCalls_ = 0;
            SetCursor(previousCursor_ ? previousCursor_ : LoadCursorW(nullptr, IDC_ARROW));
            previousCursor_ = nullptr;
        }
    }

    bool LoadWorld(const std::filesystem::path& path, bool showFailureDialog = true) {
        SetNativeLoadingProgress(3, L"Reading Studio project...");
        const Camera previousCamera = camera_;
        const bool preserveCamera = studioEditorMode_ && worldLoaded_;
        lastLoadError_.clear();
        textureCache_.clear();
        failedTextureCache_.clear();
        embeddedTextureImages_.clear();
        textureWarningCount_ = 0;
        try {
            const uintmax_t byteCount = std::filesystem::file_size(path);
            if (byteCount == 0 || byteCount > kMaximumWorldBytes) {
                throw std::runtime_error("The project file is empty or larger than 256 MiB.");
            }

            std::ifstream file(path, std::ios::binary);
            if (!file) throw std::runtime_error("Could not open the project file.");
            std::string source(static_cast<size_t>(byteCount), '\0');
            file.read(source.data(), static_cast<std::streamsize>(source.size()));
            if (!file || static_cast<size_t>(file.gcount()) != source.size()) {
                throw std::runtime_error("Could not read the entire project file.");
            }

            SetNativeLoadingProgress(10, L"Parsing project data...");
            const gbjson::Value project = gbjson::Parser(source).Parse();
            const gbjson::Value* sceneData = project.Find("sceneData");
            const gbjson::Value* entities = sceneData ? sceneData->Find("rootEntities") : nullptr;
            if (!entities || !entities->IsArray()) {
                throw std::runtime_error("This file is not a Studio project with sceneData.rootEntities.");
            }
            std::vector<gblua::Entity> scriptEntities;
            std::vector<gblua::Script> scripts;
            const auto& entityArray = std::get<gbjson::Value::Array>(entities->data);
            scriptEntities.reserve(entityArray.size());
            for (const gbjson::Value& entity : entityArray) {
                const gbjson::Value* service = entity.Find("service");
                if (service && !service->String().empty() && service->String() != "Workspace") continue;
                const gbjson::Value* name = entity.Find("name");
                const gbjson::Value* className = entity.Find("className");
                if (name && !name->String().empty()) {
                    scriptEntities.push_back({
                        std::string(name->String()),
                        className && !className->String().empty()
                            ? std::string(className->String())
                            : "Instance"
                    });
                }
            }
            if (const gbjson::Value* scriptsValue = project.Find("luaScripts");
                scriptsValue && scriptsValue->IsArray()) {
                const auto& scriptArray = std::get<gbjson::Value::Array>(scriptsValue->data);
                scripts.reserve(scriptArray.size());
                for (size_t index = 0; index < scriptArray.size(); ++index) {
                    const gbjson::Value& value = scriptArray[index];
                    const gbjson::Value* name = value.Find("name");
                    const gbjson::Value* type = value.Find("type");
                    const gbjson::Value* code = value.Find("code");
                    const gbjson::Value* scriptPath = value.Find("path");
                    scripts.push_back({
                        name && !name->String().empty()
                            ? std::string(name->String())
                            : "Script_" + std::to_string(index + 1),
                        type ? std::string(type->String()) : std::string{},
                        code ? std::string(code->String()) : std::string{},
                        scriptPath ? std::string(scriptPath->String()) : std::string{}
                    });
                }
            }
            const SceneLighting loadedLighting = ReadSceneLighting(
                sceneData ? sceneData->Find("environment") : nullptr);
            float loadedVoidLevel = -30.0f;
            float loadedWaterLevel = -100.0f;
            XMFLOAT4 loadedWaterColor = ParseColor("#0284c7", {});
            if (const gbjson::Value* environment = sceneData ? sceneData->Find("environment") : nullptr) {
                if (const gbjson::Value* voidLevel = environment->Find("voidLevel")) {
                    const double level = voidLevel->Number(-30.0);
                    if (!std::isfinite(level) ||
                        std::abs(level) > std::numeric_limits<float>::max()) {
                        throw std::runtime_error("The project contains a non-finite void level.");
                    }
                    loadedVoidLevel = static_cast<float>(level);
                }
                if (const gbjson::Value* waterLevel = environment->Find("waterLevel")) {
                    const double level = waterLevel->Number(-100.0);
                    if (!std::isfinite(level) ||
                        std::abs(level) > std::numeric_limits<float>::max()) {
                        throw std::runtime_error("The project contains a non-finite water level.");
                    }
                    loadedWaterLevel = static_cast<float>(level);
                }
                if (const gbjson::Value* waterColor = environment->Find("waterColor")) {
                    if (!std::get_if<std::string>(&waterColor->data)) {
                        throw std::runtime_error("The project water color must be a color string.");
                    }
                    loadedWaterColor = ParseColor(waterColor->String(), loadedWaterColor);
                }
            }
            std::optional<ScenePart> loadedWorldWater;
            if (loadedWaterLevel > -50.0f) {
                ScenePart water;
                water.position = { 0.0f, loadedWaterLevel, 0.0f };
                water.size = { 1200.0f, 1.0f, 1200.0f };
                water.color = loadedWaterColor;
                water.color.w = 0.84f;
                water.shape = Shape::Plane;
                water.water = true;
                water.collidable = false;
                water.roughness = 0.38f;
                loadedWorldWater = std::move(water);
            }
            SceneLighting worldLighting = loadedLighting;
            ComPtr<ID3D11ShaderResourceView> newSkyboxTexture;
            if (!worldLighting.skyboxUrl.empty())
                CreateTextureFromStudioUrl(worldLighting.skyboxUrl, newSkyboxTexture);

            std::vector<ScenePart> loaded;
            loaded.reserve(std::min(entityArray.size(), kMaximumWorldParts));
            std::unordered_map<std::string, size_t> entityIndices;
            entityIndices.reserve(entityArray.size());
            std::vector<const gbjson::Value*> transforms(entityArray.size(), nullptr);
            for (size_t index = 0; index < entityArray.size(); ++index) {
                const gbjson::Value& entity = entityArray[index];
                const gbjson::Value* id = entity.Find("id");
                if (id && !id->String().empty() &&
                    !entityIndices.emplace(std::string(id->String()), index).second) {
                    throw std::runtime_error("The project contains duplicate entity IDs.");
                }
                const gbjson::Value* components = entity.Find("components");
                if (!components || !components->IsArray()) continue;
                for (const gbjson::Value& component : std::get<gbjson::Value::Array>(components->data)) {
                    const gbjson::Value* type = component.Find("type");
                    const gbjson::Value* enabled = component.Find("enabled");
                    if (!type || type->String() != "Transform" ||
                        (enabled && std::get_if<bool>(&enabled->data) && !std::get<bool>(enabled->data))) {
                        continue;
                    }
                    transforms[index] = &component;
                    break;
                }
            }
            std::vector<XMFLOAT4X4> worldTransforms(entityArray.size());
            std::vector<size_t> entityPartIndices(
                entityArray.size(), std::numeric_limits<size_t>::max());
            std::vector<uint8_t> transformStates(entityArray.size(), 0);
            std::vector<size_t> transformPath;
            transformPath.reserve(64);
            SetNativeLoadingProgress(18, L"Resolving scene hierarchy...");
            int lastHierarchyProgress = 17;
            for (size_t start = 0; start < entityArray.size(); ++start) {
                if (!entityArray.empty()) {
                    const int progress = 18 + static_cast<int>(
                        (start * 12) / entityArray.size());
                    if (progress > lastHierarchyProgress) {
                        lastHierarchyProgress = progress;
                        SetNativeLoadingProgress(progress, L"Resolving scene hierarchy...");
                    }
                }
                if (transformStates[start] == 2) continue;
                transformPath.clear();
                size_t current = start;
                while (transformStates[current] != 2) {
                    if (transformStates[current] == 1) {
                        throw std::runtime_error("The project contains a cycle in its entity hierarchy.");
                    }
                    transformStates[current] = 1;
                    transformPath.push_back(current);
                    const gbjson::Value* transform = transforms[current];
                    if (!transform) break;
                    const gbjson::Value* parent = transform->Find("parentEntityId");
                    if (!parent || parent->String().empty()) break;
                    const auto parentIndex = entityIndices.find(std::string(parent->String()));
                    if (parentIndex == entityIndices.end()) {
                        throw std::runtime_error("The project references a missing parent entity.");
                    }
                    current = parentIndex->second;
                }
                for (auto pathEntry = transformPath.rbegin(); pathEntry != transformPath.rend(); ++pathEntry) {
                    const size_t index = *pathEntry;
                    const gbjson::Value* transform = transforms[index];
                    XMMATRIX local = XMMatrixIdentity();
                    if (transform) {
                        XMFLOAT3 position{};
                        XMFLOAT3 scale{ 1.0f, 1.0f, 1.0f };
                        XMFLOAT3 rotation{};
                        ReadVector(transform->Find("position"), position, {});
                        ReadVector(transform->Find("scale"), scale, { 1.0f, 1.0f, 1.0f });
                        ReadVector(transform->Find("rotation"), rotation, {});
                        if (!std::isfinite(position.x) || !std::isfinite(position.y) ||
                            !std::isfinite(position.z) || !std::isfinite(scale.x) ||
                            !std::isfinite(scale.y) || !std::isfinite(scale.z) ||
                            !std::isfinite(rotation.x) || !std::isfinite(rotation.y) ||
                            !std::isfinite(rotation.z)) {
                            throw std::runtime_error("The project contains a non-finite entity transform.");
                        }
                        local = XMMatrixScaling(scale.x, scale.y, scale.z) *
                            XMMatrixRotationRollPitchYaw(rotation.x, rotation.y, rotation.z) *
                            XMMatrixTranslation(position.x, position.y, position.z);
                        const gbjson::Value* parent = transform->Find("parentEntityId");
                        if (parent && !parent->String().empty()) {
                            const auto parentIndex = entityIndices.find(std::string(parent->String()));
                            local *= XMLoadFloat4x4(&worldTransforms[parentIndex->second]);
                        }
                    }
                    XMStoreFloat4x4(&worldTransforms[index], local);
                    transformStates[index] = 2;
                }
            }
            size_t terrainVertexCount = 0;
            size_t parentedEntityCount = 0;
            size_t customModelCount = 0;
            std::set<std::tuple<float, float, float, float, float, float, MaterialTextureUrls>>
                texturedModelGroups;
            std::vector<gbphysics::Aabb> collisionBounds;
            std::vector<size_t> collisionPartIndices;
            std::vector<gbphysics::Aabb> waterVolumes;
            std::vector<gbphysics::TerrainSurface> terrainSurfaces;
            std::vector<std::pair<uint64_t, size_t>> loadedLuaPartIndices;
            uint64_t nextCompoundColliderId = uint64_t{ 1 } << 63;
            std::unordered_map<std::string, std::shared_ptr<const GeometryData>> modelGeometryCache;
            std::optional<gbphysics::Vec3> explicitSpawn;
            std::optional<gbphysics::Vec3> terrainSpawn;
            float terrainSpawnArea = -1.0f;
            std::vector<GameplayTrigger> gameplayTriggers;
            std::vector<gbavatar::SeatSurface> loadedSeatSurfaces;
            std::vector<DynamicBodyState> loadedDynamicBodies;
            std::vector<ParticleEmitterState> loadedParticleEmitters;
            gblua::RuntimeSession loadedLuaSession;
            SetNativeLoadingProgress(31, L"Loading scene objects and assets...");
            int lastObjectProgress = 30;
            for (size_t entityIndex = 0; entityIndex < entityArray.size(); ++entityIndex) {
                if (!entityArray.empty()) {
                    const int progress = 31 + static_cast<int>(
                        (entityIndex * 53) / entityArray.size());
                    if (progress > lastObjectProgress) {
                        lastObjectProgress = progress;
                        SetNativeLoadingProgress(progress, L"Loading scene objects and assets...");
                    }
                }
                const gbjson::Value& entity = entityArray[entityIndex];
                if (loaded.size() >= kMaximumWorldParts) {
                    throw std::runtime_error("The project contains more than 100,000 renderable parts.");
                }

                const gbjson::Value* service = entity.Find("service");
                if (service && !service->String().empty() && service->String() != "Workspace") continue;
                const gbjson::Value* hidden = entity.Find("isHidden");
                if (hidden && std::get_if<bool>(&hidden->data) && std::get<bool>(hidden->data)) continue;
                const gbjson::Value* components = entity.Find("components");
                if (!components || !components->IsArray()) continue;

                const gbjson::Value* transform = nullptr;
                const gbjson::Value* mesh = nullptr;
                const gbjson::Value* light = nullptr;
                const gbjson::Value* rigidBody = nullptr;
                const gbjson::Value* gameplayComponent = nullptr;
                const gbjson::Value* particleEmitter = nullptr;
                for (const gbjson::Value& component : std::get<gbjson::Value::Array>(components->data)) {
                    const gbjson::Value* type = component.Find("type");
                    if (!type) continue;
                    const gbjson::Value* enabled = component.Find("enabled");
                    if (enabled && std::get_if<bool>(&enabled->data) && !std::get<bool>(enabled->data)) continue;
                    if (type->String() == "Transform") transform = &component;
                    else if (type->String() == "Mesh") mesh = &component;
                    else if (type->String() == "Light") light = &component;
                    else if (type->String() == "RigidBody") rigidBody = &component;
                    else if (type->String() == "GameplayTrigger") gameplayComponent = &component;
                    else if (type->String() == "ParticleEmitter") particleEmitter = &component;
                }
                if (transform) {
                    const gbjson::Value* parent = transform->Find("parentEntityId");
                    if (parent && !parent->String().empty()) ++parentedEntityCount;
                }
                const XMMATRIX entityWorld = XMLoadFloat4x4(&worldTransforms[entityIndex]);
                if (light && transform) ReadLight(light, entityWorld, worldLighting);
                if (particleEmitter) {
                    if (!transform) {
                        throw std::runtime_error(
                            "ParticleEmitter components require an enabled Transform component.");
                    }
                    if (loadedParticleEmitters.size() >= kMaximumParticleEmitters) {
                        throw std::runtime_error(
                            "The project contains more than 32 native particle emitters.");
                    }
                    ParticleEmitterState emitter;
                    XMStoreFloat4x4(&emitter.worldTransform, entityWorld);
                    emitter.sourceEntityIndex = entityIndex;
                    const auto readEmitterNumber = [&](const char* key, double fallback,
                        double minimum, double maximum) {
                        const gbjson::Value* value = particleEmitter->Find(key);
                        if (value && !std::get_if<double>(&value->data)) {
                            throw std::runtime_error(
                                std::string("ParticleEmitter.") + key + " must be a number.");
                        }
                        const double number = value ? value->Number(fallback) : fallback;
                        if (!std::isfinite(number)) {
                            throw std::runtime_error(
                                std::string("ParticleEmitter.") + key + " must be finite.");
                        }
                        return std::clamp(number, minimum, maximum);
                    };
                    emitter.rate = static_cast<float>(
                        readEmitterNumber("rate", 0.0, 0.0, 300.0));
                    emitter.speed = static_cast<float>(
                        readEmitterNumber("speed", 0.0, 0.0, 50.0));
                    emitter.lifetime = static_cast<float>(
                        readEmitterNumber("lifetime", 1.0, 0.1, 20.0));
                    emitter.size = static_cast<float>(
                        readEmitterNumber("size", 0.1, 0.02, 3.0));
                    emitter.startSize = static_cast<float>(
                        readEmitterNumber("startSize", emitter.size, 0.02, 3.0));
                    emitter.endSize = static_cast<float>(
                        readEmitterNumber("endSize", emitter.size * 0.5, 0.0, 3.0));
                    emitter.gravity = static_cast<float>(
                        readEmitterNumber("gravity", 0.0, -50.0, 50.0));
                    emitter.drag = static_cast<float>(
                        readEmitterNumber("drag", 0.0, 0.0, 20.0));
                    emitter.spreadAngle = static_cast<float>(
                        readEmitterNumber("spreadAngle", 25.0, 0.0, 90.0));
                    emitter.emissiveIntensity = static_cast<float>(
                        readEmitterNumber("emissiveIntensity", 0.0, 0.0, 8.0));
                    const gbjson::Value* active = particleEmitter->Find("active");
                    if (active) {
                        const bool* value = std::get_if<bool>(&active->data);
                        if (!value) {
                            throw std::runtime_error("ParticleEmitter.active must be a boolean.");
                        }
                        emitter.active = *value;
                    }
                    const gbjson::Value* shape = particleEmitter->Find("shape");
                    const std::string_view shapeName = shape
                        ? shape->String()
                        : std::string_view("box");
                    if (shapeName == "sphere") emitter.shape = 1;
                    else if (shapeName == "cone") emitter.shape = 2;
                    else if (shapeName != "box") {
                        throw std::runtime_error(
                            "ParticleEmitter.shape must be box, sphere, or cone.");
                    }
                    const gbjson::Value* blendMode = particleEmitter->Find("blendMode");
                    if (blendMode && !std::get_if<std::string>(&blendMode->data)) {
                        throw std::runtime_error(
                            "ParticleEmitter.blendMode must be a string.");
                    }
                    const std::string_view blendModeName = blendMode
                        ? blendMode->String()
                        : std::string_view("alpha");
                    if (blendModeName == "additive") emitter.blendMode = 1;
                    else if (blendModeName != "alpha") {
                        throw std::runtime_error(
                            "ParticleEmitter.blendMode must be alpha or additive.");
                    }
                    const gbjson::Value* startColor = particleEmitter->Find("startColor");
                    const gbjson::Value* endColor = particleEmitter->Find("endColor");
                    if ((startColor && !std::get_if<std::string>(&startColor->data)) ||
                        (endColor && !std::get_if<std::string>(&endColor->data))) {
                        throw std::runtime_error(
                            "ParticleEmitter startColor and endColor must be color strings.");
                    }
                    emitter.startColor = ParseColor(
                        startColor ? startColor->String() : std::string_view("#ffffff"),
                        { 1.0f, 1.0f, 1.0f, 1.0f });
                    emitter.endColor = ParseColor(
                        endColor ? endColor->String() : std::string_view("#ffffff"),
                        { 1.0f, 1.0f, 1.0f, 1.0f });
                    const gbjson::Value* seedValue = particleEmitter->Find("seed");
                    if (seedValue) {
                        const double* seed = std::get_if<double>(&seedValue->data);
                        if (!seed || !std::isfinite(*seed) ||
                            *seed < 0.0 || *seed > std::numeric_limits<uint32_t>::max() ||
                            std::floor(*seed) != *seed) {
                            throw std::runtime_error(
                                "ParticleEmitter.seed must be an unsigned 32-bit integer.");
                        }
                        emitter.randomState = static_cast<uint32_t>(*seed);
                    } else {
                        emitter.randomState = static_cast<uint32_t>(
                            (entityIndex + 1) * 747796405u + 2891336453u);
                    }
                    if (emitter.randomState == 0) emitter.randomState = 1;
                    const double maximumParticleValue = readEmitterNumber(
                        "maxParticles",
                        static_cast<double>(kMaximumParticlesPerEmitter),
                        1.0, static_cast<double>(kMaximumParticlesPerEmitter));
                    if (std::floor(maximumParticleValue) != maximumParticleValue) {
                        throw std::runtime_error(
                            "ParticleEmitter.maxParticles must be an integer.");
                    }
                    const size_t maxParticles =
                        static_cast<size_t>(maximumParticleValue);
                    const size_t capacity = emitter.rate > 0.0f
                        ? std::min<size_t>(
                            maxParticles,
                            static_cast<size_t>(std::ceil(
                                emitter.rate * emitter.lifetime * 1.2f)))
                        : 0;
                    emitter.particles.resize(capacity);
                    for (ParticleState& particle : emitter.particles) particle.age = -1.0f;
                    loadedParticleEmitters.push_back(std::move(emitter));
                }
                if (!transform || !mesh) continue;

                const gbjson::Value* geometry = mesh->Find("geometry");
                const bool isCustomGeometry = geometry && geometry->String() == "custom";
                const gbjson::Value* transparencyValue = mesh->Find("transparency");
                const double transparency = transparencyValue
                    ? std::clamp(transparencyValue->Number(0.0), 0.0, 1.0)
                    : 0.0;
                if (transparency >= 1.0) continue;

                ScenePart part;
                const gbjson::Value* studioEntityId = entity.Find("id");
                if (studioEntityId) part.entityId = std::string(studioEntityId->String());
                const gbjson::Value* className = entity.Find("className");
                part.spawnLocation = className && className->String() == "SpawnLocation";
                if (const gbjson::Value* seat = mesh->Find("seat")) {
                    const bool* enabled = std::get_if<bool>(&seat->data);
                    if (!enabled) throw std::runtime_error("Mesh.seat must be a boolean.");
                    part.seat = *enabled;
                }
                part.collidable = gameplayComponent == nullptr;
                bool triggerBody = false;
                bool rigidBodyEnabled = true;
                if (rigidBody) {
                    const gbjson::Value* trigger = rigidBody->Find("isTrigger");
                    const gbjson::Value* enabled = rigidBody->Find("enabled");
                    const gbjson::Value* layer = rigidBody->Find("collisionLayer");
                    if (enabled) {
                        const bool* value = std::get_if<bool>(&enabled->data);
                        if (!value) {
                            throw std::runtime_error("RigidBody.enabled must be a boolean.");
                        }
                        rigidBodyEnabled = *value;
                    }
                    if (trigger) {
                        const bool* value = std::get_if<bool>(&trigger->data);
                        if (!value) throw std::runtime_error("RigidBody.isTrigger must be a boolean.");
                        triggerBody = *value;
                    }
                    triggerBody = triggerBody || (layer && layer->String() == "Trigger");
                    part.collidable = part.collidable &&
                        rigidBodyEnabled &&
                        !triggerBody;
                }
                part.shape = isCustomGeometry
                    ? Shape::Block
                    : ParseShape(geometry ? geometry->String() : std::string_view{});
                if (gameplayComponent && part.shape == Shape::Terrain) {
                    throw std::runtime_error("GameplayTrigger cannot be attached to a Terrain heightfield.");
                }
                XMFLOAT3 initialBodyVelocity{};
                XMFLOAT3 initialBodyAngularVelocity{};
                bool bodyUseGravity = true;
                if (rigidBody && rigidBodyEnabled && !triggerBody) {
                    const gbjson::Value* massValue = rigidBody->Find("mass");
                    if (massValue && !std::get_if<double>(&massValue->data)) {
                        throw std::runtime_error("RigidBody.mass must be a number.");
                    }
                    const double mass = massValue ? massValue->Number(0.0) : 0.0;
                    if (!std::isfinite(mass)) {
                        throw std::runtime_error("RigidBody.mass must be finite.");
                    }
                    part.dynamicBody = mass > 0.0;
                    if (part.dynamicBody || part.scriptedPart) {
                        if (part.shape == Shape::Terrain || transparency > 0.0) {
                            throw std::runtime_error(
                                "Native dynamic rigid bodies require opaque non-Terrain parts; Terrain and transparent parts are not supported.");
                        }
                        const gbjson::Value* parent = transform->Find("parentEntityId");
                        if (parent && !parent->String().empty()) {
                            throw std::runtime_error(
                                "Native dynamic rigid bodies cannot be parented.");
                        }
                        part.collidable = false;
                        part.bodyMass = static_cast<float>(std::clamp(
                            mass, 0.01, 10000.0));
                        const auto readBodyValue = [&](const char* key, double fallback) {
                            const gbjson::Value* value = rigidBody->Find(key);
                            if (value && !std::get_if<double>(&value->data)) {
                                throw std::runtime_error(
                                    std::string("RigidBody.") + key + " must be a number.");
                            }
                            const double number = value ? value->Number(fallback) : fallback;
                            if (!std::isfinite(number)) {
                                throw std::runtime_error(
                                    std::string("RigidBody.") + key + " must be finite.");
                            }
                            return number;
                        };
                        part.bodyRestitution = static_cast<float>(std::clamp(
                            readBodyValue("bounciness", 0.0), 0.0, 1.0));
                        part.bodyFriction = static_cast<float>(std::clamp(
                            readBodyValue("friction", 0.6), 0.0, 1.0));
                        if (const gbjson::Value* useGravity = rigidBody->Find("useGravity")) {
                            const bool* value = std::get_if<bool>(&useGravity->data);
                            if (!value) {
                                throw std::runtime_error("RigidBody.useGravity must be a boolean.");
                            }
                            bodyUseGravity = *value;
                        }
                        ReadVector(rigidBody->Find("velocity"), initialBodyVelocity, {});
                        ReadVector(
                            rigidBody->Find("angularVelocity"), initialBodyAngularVelocity, {});
                        if (!std::isfinite(initialBodyVelocity.x) ||
                            !std::isfinite(initialBodyVelocity.y) ||
                            !std::isfinite(initialBodyVelocity.z) ||
                            !std::isfinite(initialBodyAngularVelocity.x) ||
                            !std::isfinite(initialBodyAngularVelocity.y) ||
                            !std::isfinite(initialBodyAngularVelocity.z)) {
                            throw std::runtime_error("RigidBody velocities must be finite.");
                        }
                    }
                }
                if (part.shape == Shape::Terrain) part.color = { 1.0f, 1.0f, 1.0f, 1.0f };
                if (isCustomGeometry) {
                    const gbjson::Value* modelUrl = mesh->Find("modelUrl");
                    if (!modelUrl || modelUrl->String().empty()) {
                        const gbjson::Value* entityName = entity.Find("name");
                        const gbjson::Value* entityId = entity.Find("id");
                        const std::string name = entityName && !entityName->String().empty()
                            ? std::string(entityName->String())
                            : std::string("(unnamed)");
                        const std::string id = entityId && !entityId->String().empty()
                            ? std::string(entityId->String())
                            : std::string("(no id)");
                        throw std::runtime_error(
                            "Custom model on entity '" + name + "' (id '" + id +
                            "') is missing its modelUrl.");
                    }
                    const std::string cacheKey(modelUrl->String());
                    part.modelUrl = cacheKey;
                    auto [cacheEntry, inserted] = modelGeometryCache.try_emplace(cacheKey);
                    if (inserted) {
                        try {
                            cacheEntry->second = std::make_shared<const GeometryData>(
                                ReadCustomModel(cacheKey));
                        } catch (const std::exception& error) {
                            const gbjson::Value* entityName = entity.Find("name");
                            const gbjson::Value* entityId = entity.Find("id");
                            const std::string name = entityName && !entityName->String().empty()
                                ? std::string(entityName->String())
                                : std::string("(unnamed)");
                            const std::string id = entityId && !entityId->String().empty()
                                ? std::string(entityId->String())
                                : std::string("(no id)");
                            throw std::runtime_error(
                                "Failed to import model '" + cacheKey + "' for entity '" +
                                name + "' (id '" + id + "'): " + error.what());
                        }
                    }
                    part.customGeometry = cacheEntry->second;
                    for (const EmbeddedTextureData& embedded :
                         part.customGeometry->embeddedBaseColorTextures) {
                        if (!embeddedTextureImages_.contains(embedded.key)) {
                            embeddedTextureImages_.emplace(embedded.key, embedded.bytes);
                        }
                    }
                    if (!part.customGeometry->embeddedBaseColorImage.empty()) {
                        const std::string& embeddedKey =
                            part.customGeometry->embeddedBaseColorTextureKey;
                        if (!embeddedTextureImages_.contains(embeddedKey)) {
                            embeddedTextureImages_.emplace(
                                embeddedKey, part.customGeometry->embeddedBaseColorImage);
                        }
                        part.textureUrl = embeddedKey;
                    }
                    ++customModelCount;
                }
                if (const gbjson::Value* textureUrl = mesh->Find("textureUrl");
                    textureUrl && !textureUrl->String().empty()) {
                    part.textureUrl = textureUrl->String();
                }
                if (const gbjson::Value* normalMapUrl = mesh->Find("normalMapUrl");
                    normalMapUrl && !normalMapUrl->String().empty()) {
                    part.normalMapUrl = normalMapUrl->String();
                }
                if (const gbjson::Value* roughnessMapUrl = mesh->Find("roughnessMapUrl");
                    roughnessMapUrl && !roughnessMapUrl->String().empty()) {
                    part.roughnessMapUrl = roughnessMapUrl->String();
                }
                if (const gbjson::Value* metalnessMapUrl = mesh->Find("metalnessMapUrl");
                    metalnessMapUrl && !metalnessMapUrl->String().empty()) {
                    part.metalnessMapUrl = metalnessMapUrl->String();
                }
                if (const gbjson::Value* emissiveMapUrl = mesh->Find("emissiveMapUrl");
                    emissiveMapUrl && !emissiveMapUrl->String().empty()) {
                    part.emissiveMapUrl = emissiveMapUrl->String();
                }
                const auto readTexturePair = [&](const char* property, XMFLOAT2 fallback, bool tiling) {
                    XMFLOAT2 value = fallback;
                    const gbjson::Value* pair = mesh->Find(property);
                    if (!pair) return value;
                    if (!std::get_if<gbjson::Value::Object>(&pair->data)) {
                        throw std::runtime_error(std::string("Mesh.") + property +
                            " must be an object with u and v values.");
                    }
                    const gbjson::Value* u = pair->Find("u");
                    const gbjson::Value* v = pair->Find("v");
                    const double* numberU = u ? std::get_if<double>(&u->data) : nullptr;
                    const double* numberV = v ? std::get_if<double>(&v->data) : nullptr;
                    if ((u && !numberU) || (v && !numberV)) {
                        throw std::runtime_error(std::string("Mesh.") + property +
                            " u and v values must be numbers.");
                    }
                    const double parsedU = numberU ? *numberU : fallback.x;
                    const double parsedV = numberV ? *numberV : fallback.y;
                    const double maxFloat = std::numeric_limits<float>::max();
                    if (!std::isfinite(parsedU) || !std::isfinite(parsedV) ||
                        std::abs(parsedU) > maxFloat || std::abs(parsedV) > maxFloat) {
                        throw std::runtime_error(std::string("Mesh.") + property +
                            " must contain finite values.");
                    }
                    value.x = static_cast<float>(tiling
                        ? std::clamp(parsedU, 0.01, 64.0)
                        : parsedU);
                    value.y = static_cast<float>(tiling
                        ? std::clamp(parsedV, 0.01, 64.0)
                        : parsedV);
                    return value;
                };
                part.textureTiling = readTexturePair("textureTiling", { 1.0f, 1.0f }, true);
                part.textureOffset = readTexturePair("textureOffset", { 0.0f, 0.0f }, false);
                if (const gbjson::Value* textureTint = mesh->Find("textureTint")) {
                    const std::string* tintText = std::get_if<std::string>(&textureTint->data);
                    if (!tintText) {
                        throw std::runtime_error("Mesh.textureTint must be a color string.");
                    }
                    if (!tintText->empty()) {
                        part.textureTint = ParseColor(*tintText, {});
                        part.hasTextureTint = true;
                    }
                }
                XMFLOAT3 localPosition{};
                ReadVector(transform->Find("position"), localPosition, { 0.0f, 0.0f, 0.0f });
                ReadVector(transform->Find("scale"), part.size, { 2.0f, 2.0f, 2.0f });
                ReadVector(transform->Find("rotation"), part.rotation, { 0.0f, 0.0f, 0.0f });
                part.size.x = std::max(0.05f, std::abs(part.size.x));
                part.size.y = std::max(0.05f, std::abs(part.size.y));
                part.size.z = std::max(0.05f, std::abs(part.size.z));
                const gbjson::Value* parent = transform->Find("parentEntityId");
                XMMATRIX parentWorld = XMMatrixIdentity();
                if (parent && !parent->String().empty()) {
                    parentWorld = XMLoadFloat4x4(
                        &worldTransforms[entityIndices.at(std::string(parent->String()))]);
                }
                const XMMATRIX renderWorld =
                    XMMatrixScaling(part.size.x, part.size.y, part.size.z) *
                    XMMatrixRotationRollPitchYaw(part.rotation.x, part.rotation.y, part.rotation.z) *
                    XMMatrixTranslation(localPosition.x, localPosition.y, localPosition.z) *
                    parentWorld;
                XMStoreFloat4x4(&part.worldTransform, renderWorld);
                part.hasWorldTransform = true;
                XMStoreFloat3(&part.position, XMVector3TransformCoord(XMVectorZero(), entityWorld));
                if (const gbjson::Value* color = mesh->Find("color")) {
                    part.color = ParseColor(color->String(), part.color);
                }
                ApplyMaterial(mesh, part);
                if (part.water) part.collidable = false;
                if (part.seat && (!part.collidable || part.dynamicBody ||
                    part.shape != Shape::Block || part.customGeometry)) {
                    throw std::runtime_error(
                        "Mesh.seat requires a collidable, anchored cube part.");
                }
                if (const gbjson::Value* emissive = mesh->Find("emissive")) {
                    const XMFLOAT4 color = ParseColor(emissive->String(), {});
                    const gbjson::Value* intensity = mesh->Find("emissiveIntensity");
                    part.emissive = color;
                    part.emissive.w = static_cast<float>(std::clamp(
                        intensity ? intensity->Number(1.0) : 1.0, 0.0, 5.0));
                }
                if (part.shape == Shape::Terrain) {
                    part.roughness = 1.0f;
                    part.terrain = ReadTerrainData(mesh->Find("terrainData"));
                    const size_t vertices = static_cast<size_t>(part.terrain.resolution) *
                        part.terrain.resolution;
                    if (vertices > kMaximumTerrainVertices - terrainVertexCount) {
                        throw std::runtime_error("The project contains more than 2,000,000 terrain vertices.");
                    }
                    terrainVertexCount += vertices;
                    gbphysics::TerrainSurface surface;
                    surface.resolution = part.terrain.resolution;
                    surface.heights = part.terrain.heights;
                    surface.worldVertices.reserve(vertices);
                    const auto transformPoint = [&](float x, float y, float z) {
                        XMFLOAT3 point{};
                        XMStoreFloat3(&point, XMVector3TransformCoord(
                            XMVectorSet(x, y, z, 1.0f), XMLoadFloat4x4(&part.worldTransform)));
                        if (!std::isfinite(point.x) || !std::isfinite(point.y) || !std::isfinite(point.z)) {
                            throw std::runtime_error("Terrain transform produces non-finite world coordinates.");
                        }
                        return gbphysics::Vec3{ point.x, point.y, point.z };
                    };
                    const gbphysics::Vec3 origin = transformPoint(-0.5f, 0.0f, -0.5f);
                    const gbphysics::Vec3 uEnd = transformPoint(0.5f, 0.0f, -0.5f);
                    const gbphysics::Vec3 vEnd = transformPoint(-0.5f, 0.0f, 0.5f);
                    const gbphysics::Vec3 heightEnd = transformPoint(-0.5f, 1.0f, -0.5f);
                    surface.origin = origin;
                    surface.axisU = { uEnd.x - origin.x, uEnd.y - origin.y, uEnd.z - origin.z };
                    surface.axisV = { vEnd.x - origin.x, vEnd.y - origin.y, vEnd.z - origin.z };
                    surface.axisHeight = {
                        heightEnd.x - origin.x, heightEnd.y - origin.y, heightEnd.z - origin.z
                    };
                    const float step = 1.0f / static_cast<float>(surface.resolution - 1);
                    for (uint32_t z = 0; z < surface.resolution; ++z) {
                        for (uint32_t x = 0; x < surface.resolution; ++x) {
                            surface.worldVertices.push_back(transformPoint(
                                -0.5f + static_cast<float>(x) * step,
                                part.terrain.heights[static_cast<size_t>(z) * surface.resolution + x],
                                -0.5f + static_cast<float>(z) * step));
                        }
                    }
                    const float area = std::abs(
                        surface.axisU.x * surface.axisV.z - surface.axisU.z * surface.axisV.x);
                    if (area > terrainSpawnArea) {
                        terrainSpawnArea = area;
                        const auto centerPoint = gbphysics::TerrainCenter(surface);
                        if (!centerPoint) {
                            ShowFailure(L"The Studio world contains an invalid Terrain heightfield.", E_INVALIDARG);
                            return false;
                        }
                        gbphysics::Vec3 point = *centerPoint;
                        const auto stableSpawn = gbphysics::FindTerrainSpawn(
                            surface, gbphysics::PlayerController::HalfWidth());
                        if (stableSpawn) point = *stableSpawn;
                        terrainSpawn = gbphysics::Vec3{
                            point.x,
                            point.y + gbphysics::PlayerController::HalfHeight() + 0.05f,
                            point.z
                        };
                    }
                    terrainSurfaces.push_back(std::move(surface));
                }
                part.color.w = static_cast<float>(
                    (part.water ? 0.84 : 1.0) * (1.0 - transparency));
                if (part.dynamicBody) {
                    DynamicBodyState state;
                    state.partIndex = loaded.size();
                    state.networkId = part.entityId.empty()
                        ? "part:" + std::to_string(state.partIndex)
                        : "entity:" + part.entityId;
                    state.body.entityId = state.partIndex + 1;
                    state.body.position = { part.position.x, part.position.y, part.position.z };
                    state.body.rotation = { part.rotation.x, part.rotation.y, part.rotation.z };
                    state.body.halfExtents = {
                        part.size.x * 0.5f, part.size.y * 0.5f, part.size.z * 0.5f
                    };
                    state.body.wedge = part.shape == Shape::Wedge;
                    state.body.sphere = part.shape == Shape::Sphere;
                    state.body.velocity = {
                        initialBodyVelocity.x, initialBodyVelocity.y, initialBodyVelocity.z
                    };
                    state.body.angularVelocity = {
                        initialBodyAngularVelocity.x,
                        initialBodyAngularVelocity.y,
                        initialBodyAngularVelocity.z
                    };
                    state.body.mass = part.bodyMass;
                    state.body.restitution = part.bodyRestitution;
                    state.body.friction = part.bodyFriction;
                    state.body.useGravity = bodyUseGravity;
                    loadedDynamicBodies.push_back(state);
                }
                if (part.customGeometry && !part.customGeometry->indices.empty() &&
                    !part.textureUrl.empty()) {
                    texturedModelGroups.emplace(
                        part.roughness,
                        part.metalness,
                        part.emissive.x,
                        part.emissive.y,
                        part.emissive.z,
                        part.emissive.w,
                        MaterialTextureUrls{
                            part.textureUrl,
                            part.normalMapUrl,
                            part.roughnessMapUrl,
                            part.metalnessMapUrl,
                            part.emissiveMapUrl
                        });
                }
                if ((part.collidable || gameplayComponent || part.water) &&
                    part.shape != Shape::Terrain) {
                    const XMMATRIX collisionWorld = XMLoadFloat4x4(&part.worldTransform);
                    gbphysics::Aabb bounds{
                        { std::numeric_limits<float>::max(), std::numeric_limits<float>::max(),
                          std::numeric_limits<float>::max() },
                        { std::numeric_limits<float>::lowest(), std::numeric_limits<float>::lowest(),
                          std::numeric_limits<float>::lowest() }
                    };
                    bounds.cameraIgnore =
                        part.dynamicBody || static_cast<bool>(part.customGeometry);
                    for (float x : { -0.5f, 0.5f }) {
                        for (float y : { -0.5f, 0.5f }) {
                            for (float z : { -0.5f, 0.5f }) {
                                XMFLOAT3 corner{};
                                XMStoreFloat3(&corner, XMVector3TransformCoord(
                                    XMVectorSet(x, y, z, 1.0f), collisionWorld));
                                bounds.minimum.x = std::min(bounds.minimum.x, corner.x);
                                bounds.minimum.y = std::min(bounds.minimum.y, corner.y);
                                bounds.minimum.z = std::min(bounds.minimum.z, corner.z);
                                bounds.maximum.x = std::max(bounds.maximum.x, corner.x);
                                bounds.maximum.y = std::max(bounds.maximum.y, corner.y);
                                bounds.maximum.z = std::max(bounds.maximum.z, corner.z);
                            }
                        }
                    }
                    if (part.seat) {
                        XMFLOAT3 axisX{};
                        XMFLOAT3 axisY{};
                        XMFLOAT3 axisZ{};
                        XMStoreFloat3(&axisX, XMVector3TransformNormal(
                            XMVectorSet(1.0f, 0.0f, 0.0f, 0.0f), collisionWorld));
                        XMStoreFloat3(&axisY, XMVector3TransformNormal(
                            XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f), collisionWorld));
                        XMStoreFloat3(&axisZ, XMVector3TransformNormal(
                            XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f), collisionWorld));
                        const float verticalScale = std::sqrt(
                            axisY.x * axisY.x + axisY.y * axisY.y + axisY.z * axisY.z);
                        if (verticalScale <= 0.0f ||
                            std::abs(axisY.x) > verticalScale * 1e-3f ||
                            std::abs(axisY.z) > verticalScale * 1e-3f ||
                            axisY.y <= 0.0f) {
                            throw std::runtime_error(
                                "Mesh.seat must be upright and rotated only around the vertical axis.");
                        }
                        const float halfWidth = std::hypot(axisX.x, axisX.z) * 0.5f;
                        const float halfDepth = std::hypot(axisZ.x, axisZ.z) * 0.5f;
                        if (halfWidth <= gbphysics::PlayerController::HalfWidth() * 0.5f ||
                            halfDepth <= 0.1f) {
                            throw std::runtime_error(
                                "Mesh.seat is too small for the native player.");
                        }
                        loadedSeatSurfaces.push_back({
                            {
                                (bounds.minimum.x + bounds.maximum.x) * 0.5f,
                                bounds.maximum.y,
                                (bounds.minimum.z + bounds.maximum.z) * 0.5f
                            },
                            halfWidth,
                            halfDepth,
                            std::atan2(axisZ.x, axisZ.z)
                        });
                    }
                    if (part.collidable) {
                        const gbjson::Value* material = mesh->Find("material");
                        bounds.ice = material && material->String() == "ice";
                        bounds.wedge = part.shape == Shape::Wedge;
                        const bool dynamicMeshCollision =
                            !part.dynamicBody && part.customGeometry &&
                            !part.customGeometry->hasAuthoredCollision &&
                            !part.customGeometry->indices.empty();
                        if (part.customGeometry && !part.customGeometry->collisionBoxes.empty()) {
                            const XMMATRIX compoundWorld = collisionWorld;
                            for (const gbglb::CollisionBox& localBox :
                                part.customGeometry->collisionBoxes) {
                                gbphysics::Aabb compound{
                                    { std::numeric_limits<float>::max(),
                                      std::numeric_limits<float>::max(),
                                      std::numeric_limits<float>::max() },
                                    { std::numeric_limits<float>::lowest(),
                                      std::numeric_limits<float>::lowest(),
                                      std::numeric_limits<float>::lowest() }
                                };
                                compound.ice = bounds.ice;
                                compound.entityId = nextCompoundColliderId++;

                                XMFLOAT3 localCenter{};
                                std::array<float, 3> localMinimum{};
                                std::array<float, 3> localMaximum{};
                                std::array<float, 3> localHalfExtents{};
                                for (size_t axis = 0; axis < 3; ++axis) {
                                    const float center =
                                        (localBox.minimum[axis] + localBox.maximum[axis]) * 0.5f;
                                    if (axis == 0) localCenter.x = center;
                                    else if (axis == 1) localCenter.y = center;
                                    else localCenter.z = center;
                                    localHalfExtents[axis] = std::max(
                                        (localBox.maximum[axis] - localBox.minimum[axis]) * 0.5f,
                                        0.001f);
                                    localMinimum[axis] = center - localHalfExtents[axis];
                                    localMaximum[axis] = center + localHalfExtents[axis];
                                }
                                for (float x : { localMinimum[0], localMaximum[0] }) {
                                    for (float y : { localMinimum[1], localMaximum[1] }) {
                                        for (float z : { localMinimum[2], localMaximum[2] }) {
                                            XMFLOAT3 corner{};
                                            XMStoreFloat3(&corner, XMVector3TransformCoord(
                                                XMVectorSet(x, y, z, 1.0f), compoundWorld));
                                            compound.minimum.x = std::min(compound.minimum.x, corner.x);
                                            compound.minimum.y = std::min(compound.minimum.y, corner.y);
                                            compound.minimum.z = std::min(compound.minimum.z, corner.z);
                                            compound.maximum.x = std::max(compound.maximum.x, corner.x);
                                            compound.maximum.y = std::max(compound.maximum.y, corner.y);
                                            compound.maximum.z = std::max(compound.maximum.z, corner.z);
                                        }
                                    }
                                }

                                std::array<XMFLOAT3, 3> axes{};
                                std::array<float, 3> worldHalfExtents{};
                                bool orthogonal = true;
                                for (size_t axis = 0; axis < axes.size(); ++axis) {
                                    const XMVECTOR unitAxis = XMVectorSet(
                                        axis == 0 ? 1.0f : 0.0f,
                                        axis == 1 ? 1.0f : 0.0f,
                                        axis == 2 ? 1.0f : 0.0f,
                                        0.0f);
                                    const XMVECTOR transformed =
                                        XMVector3TransformNormal(unitAxis, compoundWorld);
                                    const float axisLength =
                                        XMVectorGetX(XMVector3Length(transformed));
                                    if (!std::isfinite(axisLength) || axisLength < 1e-6f) {
                                        orthogonal = false;
                                        break;
                                    }
                                    XMStoreFloat3(&axes[axis], XMVectorScale(
                                        transformed, 1.0f / axisLength));
                                    worldHalfExtents[axis] = localHalfExtents[axis] * axisLength;
                                }
                                for (size_t first = 0; orthogonal && first < axes.size(); ++first) {
                                    for (size_t second = first + 1; second < axes.size(); ++second) {
                                        if (std::abs(XMVectorGetX(XMVector3Dot(
                                            XMLoadFloat3(&axes[first]),
                                            XMLoadFloat3(&axes[second])))) > 1e-4f) {
                                            orthogonal = false;
                                            break;
                                        }
                                    }
                                }
                                const auto isAxisAligned = [](const XMFLOAT3& axis) {
                                    const float x = std::abs(axis.x);
                                    const float y = std::abs(axis.y);
                                    const float z = std::abs(axis.z);
                                    return (x > 1.0f - 1e-4f && y < 1e-4f && z < 1e-4f) ||
                                        (y > 1.0f - 1e-4f && x < 1e-4f && z < 1e-4f) ||
                                        (z > 1.0f - 1e-4f && x < 1e-4f && y < 1e-4f);
                                };
                                if (orthogonal && !std::all_of(
                                    axes.begin(), axes.end(), isAxisAligned)) {
                                    compound.shape = gbphysics::ColliderShape::OrientedBox;
                                    XMFLOAT3 center{};
                                    XMStoreFloat3(&center, XMVector3TransformCoord(
                                            XMVectorSet(localCenter.x, localCenter.y,
                                                localCenter.z, 1.0f),
                                            compoundWorld));
                                    compound.orientedCenter = { center.x, center.y, center.z };
                                    compound.orientedHalfExtents = {
                                        worldHalfExtents[0],
                                        worldHalfExtents[1],
                                        worldHalfExtents[2]
                                    };
                                    for (size_t axis = 0; axis < axes.size(); ++axis) {
                                        compound.orientedAxes[axis] = {
                                            axes[axis].x, axes[axis].y, axes[axis].z
                                        };
                                    }
                                }
                                compound.playerOnly = dynamicMeshCollision;
                                collisionBounds.push_back(compound);
                                collisionPartIndices.push_back(loaded.size());
                            }
                        } else if (part.shape == Shape::Sphere || part.shape == Shape::Capsule ||
                            part.shape == Shape::Cylinder || part.shape == Shape::Cone) {
                            bounds.entityId = loaded.size() + 1;
                            const XMVECTOR scaleX = XMVector3TransformNormal(
                                XMVectorSet(1.0f, 0.0f, 0.0f, 0.0f), collisionWorld);
                            const XMVECTOR scaleY = XMVector3TransformNormal(
                                XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f), collisionWorld);
                            const XMVECTOR scaleZ = XMVector3TransformNormal(
                                XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f), collisionWorld);
                            const float worldScaleX = XMVectorGetX(XMVector3Length(scaleX));
                            const float worldScaleY = XMVectorGetX(XMVector3Length(scaleY));
                            const float worldScaleZ = XMVectorGetX(XMVector3Length(scaleZ));
                            XMFLOAT3 center{};
                            XMStoreFloat3(&center, XMVector3TransformCoord(
                                XMVectorZero(), collisionWorld));
                            if (part.shape == Shape::Sphere) {
                                bounds.shape = gbphysics::ColliderShape::Sphere;
                                bounds.radius = 0.5f * std::max({
                                    worldScaleX, worldScaleY, worldScaleZ
                                });
                                bounds.segmentStart = { center.x, center.y, center.z };
                                bounds.segmentEnd = bounds.segmentStart;
                            } else if (part.shape == Shape::Capsule) {
                                bounds.shape = gbphysics::ColliderShape::Capsule;
                                bounds.radius = 0.5f * std::max(worldScaleX, worldScaleZ);
                                bounds.endRadius = bounds.radius;
                                XMStoreFloat3(&center, XMVector3TransformCoord(
                                    XMVectorSet(0.0f, -0.25f, 0.0f, 1.0f), collisionWorld));
                                bounds.segmentStart = { center.x, center.y, center.z };
                                XMStoreFloat3(&center, XMVector3TransformCoord(
                                    XMVectorSet(0.0f, 0.25f, 0.0f, 1.0f), collisionWorld));
                                bounds.segmentEnd = { center.x, center.y, center.z };
                            } else {
                                bounds.shape = part.shape == Shape::Cone
                                    ? gbphysics::ColliderShape::Cone
                                    : gbphysics::ColliderShape::Cylinder;
                                XMStoreFloat3(&center, XMVector3TransformCoord(
                                    XMVectorSet(0.0f, -0.5f, 0.0f, 1.0f), collisionWorld));
                                bounds.segmentStart = { center.x, center.y, center.z };
                                XMStoreFloat3(&center, XMVector3TransformCoord(
                                    XMVectorSet(0.0f, 0.5f, 0.0f, 1.0f), collisionWorld));
                                bounds.segmentEnd = { center.x, center.y, center.z };
                                bounds.radius = 0.5f * std::max(worldScaleX, worldScaleZ);
                                bounds.endRadius = part.shape == Shape::Cone ? 0.0f : bounds.radius;
                            }
                        } else if (part.shape == Shape::Block) {
                            bounds.entityId = loaded.size() + 1;
                            std::array<XMFLOAT3, 3> axes{};
                            std::array<float, 3> halfExtents{};
                            bool orthogonal = true;
                            for (size_t axis = 0; axis < axes.size(); ++axis) {
                                const XMVECTOR unitAxis = XMVectorSet(
                                    axis == 0 ? 1.0f : 0.0f,
                                    axis == 1 ? 1.0f : 0.0f,
                                    axis == 2 ? 1.0f : 0.0f,
                                    0.0f);
                                const XMVECTOR transformed =
                                    XMVector3TransformNormal(unitAxis, collisionWorld);
                                const float axisLength =
                                    XMVectorGetX(XMVector3Length(transformed));
                                if (!std::isfinite(axisLength) || axisLength < 1e-6f) {
                                    orthogonal = false;
                                    break;
                                }
                                XMStoreFloat3(&axes[axis], XMVectorScale(transformed, 1.0f / axisLength));
                                halfExtents[axis] = axisLength * 0.5f;
                            }
                            for (size_t first = 0; orthogonal && first < axes.size(); ++first) {
                                for (size_t second = first + 1; second < axes.size(); ++second) {
                                    const XMVECTOR firstAxis = XMLoadFloat3(&axes[first]);
                                    const XMVECTOR secondAxis = XMLoadFloat3(&axes[second]);
                                    if (std::abs(XMVectorGetX(XMVector3Dot(firstAxis, secondAxis))) > 1e-4f) {
                                        orthogonal = false;
                                        break;
                                    }
                                }
                            }
                            const auto isAxisAligned = [](const XMFLOAT3& axis) {
                                const float x = std::abs(axis.x);
                                const float y = std::abs(axis.y);
                                const float z = std::abs(axis.z);
                                return (x > 1.0f - 1e-4f && y < 1e-4f && z < 1e-4f) ||
                                    (y > 1.0f - 1e-4f && x < 1e-4f && z < 1e-4f) ||
                                    (z > 1.0f - 1e-4f && x < 1e-4f && y < 1e-4f);
                            };
                            const bool axisAligned = orthogonal &&
                                std::all_of(axes.begin(), axes.end(), isAxisAligned);
                            if (orthogonal && !axisAligned) {
                                XMFLOAT3 center{};
                                XMStoreFloat3(&center, XMVector3TransformCoord(
                                    XMVectorZero(), collisionWorld));
                                bounds.shape = gbphysics::ColliderShape::OrientedBox;
                                bounds.orientedCenter = { center.x, center.y, center.z };
                                bounds.orientedHalfExtents = {
                                    halfExtents[0], halfExtents[1], halfExtents[2]
                                };
                                for (size_t axis = 0; axis < axes.size(); ++axis) {
                                    bounds.orientedAxes[axis] = {
                                        axes[axis].x, axes[axis].y, axes[axis].z
                                    };
                                }
                            }
                        } else {
                            bounds.entityId = loaded.size() + 1;
                        }
                        if (!part.customGeometry || part.customGeometry->collisionBoxes.empty()) {
                            bounds.playerOnly = dynamicMeshCollision;
                            collisionBounds.push_back(bounds);
                            collisionPartIndices.push_back(loaded.size());
                        }
                        if (dynamicMeshCollision) {
                            auto triangleMesh =
                                std::make_shared<gbphysics::StaticTriangleMesh>();
                            triangleMesh->vertices.reserve(
                                part.customGeometry->vertices.size());
                            triangleMesh->indices = part.customGeometry->indices;
                            for (const Vertex& vertex : part.customGeometry->vertices) {
                                XMFLOAT3 worldPosition{};
                                XMStoreFloat3(&worldPosition, XMVector3TransformCoord(
                                    XMLoadFloat3(&vertex.position), collisionWorld));
                                triangleMesh->vertices.push_back({
                                    worldPosition.x, worldPosition.y, worldPosition.z
                                });
                            }
                            gbphysics::Aabb meshCollider = bounds;
                            meshCollider.shape = gbphysics::ColliderShape::TriangleMesh;
                            meshCollider.triangleMesh = std::move(triangleMesh);
                            meshCollider.dynamicBodiesOnly = true;
                            meshCollider.entityId = 0;
                            collisionBounds.push_back(std::move(meshCollider));
                            collisionPartIndices.push_back(loaded.size());
                        }
                    }
                    if (part.water) waterVolumes.push_back(bounds);
                    if (gameplayComponent) {
                        const gbjson::Value* kindValue = gameplayComponent->Find("kind");
                        const std::string_view kind = kindValue ? kindValue->String() : std::string_view{};
                        GameplayTrigger trigger;
                        if (kind == "coin") trigger.kind = GameplayTriggerKind::Coin;
                        else if (kind == "kill") trigger.kind = GameplayTriggerKind::Kill;
                        else if (kind == "checkpoint") trigger.kind = GameplayTriggerKind::Checkpoint;
                        else if (kind == "win") trigger.kind = GameplayTriggerKind::Win;
                        else throw std::runtime_error(
                            "GameplayTrigger.kind must be coin, kill, checkpoint, or win.");
                        if (const gbjson::Value* stage = gameplayComponent->Find("stage")) {
                            const auto* number = std::get_if<double>(&stage->data);
                            if (!number || !std::isfinite(*number) || *number < 0.0 ||
                                *number > 100000.0 || std::floor(*number) != *number) {
                                throw std::runtime_error("GameplayTrigger.stage must be a non-negative integer.");
                            }
                            trigger.stage = static_cast<uint32_t>(*number);
                        }
                        trigger.bounds = bounds;
                        trigger.respawn = {
                            (bounds.minimum.x + bounds.maximum.x) * 0.5f,
                            bounds.maximum.y + gbphysics::PlayerController::HalfHeight() + 0.05f,
                            (bounds.minimum.z + bounds.maximum.z) * 0.5f
                        };
                        trigger.partIndex = loaded.size();
                        part.coin = trigger.kind == GameplayTriggerKind::Coin;
                        gameplayTriggers.push_back(trigger);
                    }
                    if (part.collidable && part.spawnLocation) {
                        explicitSpawn = gbphysics::Vec3{
                            part.position.x,
                            bounds.maximum.y + gbphysics::PlayerController::HalfHeight() + 0.05f,
                            part.position.z
                        };
                    }
                }
                entityPartIndices[entityIndex] = loaded.size();
                loaded.push_back(part);
            }
            for (ParticleEmitterState& emitter : loadedParticleEmitters) {
                if (emitter.sourceEntityIndex < entityPartIndices.size()) {
                    emitter.sourcePartIndex = entityPartIndices[emitter.sourceEntityIndex];
                }
            }
            if (loaded.empty()) throw std::runtime_error("No visible Workspace parts were found in this project.");
            AppendEmissiveLights(loaded, worldLighting);

            SetNativeLoadingProgress(86, L"Starting scene scripts...");
            const gblua::Result scriptResult = studioEditorMode_
                ? gblua::Result{}
                : loadedLuaSession.Start(scripts, scriptEntities);
            luaScriptExecutedCount_ = scriptResult.executed;
            luaScriptFailedCount_ = scriptResult.failed;
            luaScriptSkippedCount_ = scriptResult.skipped;
            luaCreatedPartCount_ = scriptResult.createdParts.size();
            luaHeartbeatCallbacksRun_ = 0;
            luaHeartbeatFailedCount_ = 0;
            if (scriptResult.createdParts.size() != scriptResult.createdPartIds.size()) {
                throw std::runtime_error("The Luau runtime returned inconsistent created-Part identifiers.");
            }
            for (const std::string& message : scriptResult.messages) {
                const std::string line = "[GreenBlox Lua] " + message + "\n";
                OutputDebugStringA(line.c_str());
            }
            for (const std::string& error : scriptResult.errors) {
                const std::string line = "[GreenBlox Lua error] " + error + "\n";
                OutputDebugStringA(line.c_str());
            }
            for (size_t createdIndex = 0;
                 createdIndex < scriptResult.createdParts.size(); ++createdIndex) {
                const gblua::CreatedPart& created = scriptResult.createdParts[createdIndex];
                ScenePart part;
                part.position = { created.position[0], created.position[1], created.position[2] };
                part.size = { created.size[0], created.size[1], created.size[2] };
                part.color = {
                    std::clamp(created.color[0], 0.0f, 1.0f),
                    std::clamp(created.color[1], 0.0f, 1.0f),
                    std::clamp(created.color[2], 0.0f, 1.0f),
                    1.0f
                };
                part.scriptedPart = true;
                const size_t partIndex = loaded.size();
                loadedLuaPartIndices.emplace_back(
                    scriptResult.createdPartIds[createdIndex], partIndex);
                loaded.push_back(part);
                gbphysics::Aabb bounds{
                    { part.position.x - part.size.x * 0.5f,
                      part.position.y - part.size.y * 0.5f,
                      part.position.z - part.size.z * 0.5f },
                    { part.position.x + part.size.x * 0.5f,
                      part.position.y + part.size.y * 0.5f,
                      part.position.z + part.size.z * 0.5f }
                };
                bounds.entityId = partIndex + 1;
                collisionBounds.push_back(bounds);
                collisionPartIndices.push_back(partIndex);
            }

            std::vector<DrawBatch> newBatches;
            std::vector<TransparentPart> newTransparentParts;
            ComPtr<ID3D11Buffer> newTransparentInstanceBuffer;
            SetNativeLoadingProgress(94, L"Preparing graphics and physics...");
            if (!BuildBatches(
                    loaded, newBatches, newTransparentParts, newTransparentInstanceBuffer,
                    loadedWorldWater ? &*loadedWorldWater : nullptr)) {
                throw std::runtime_error("Could not allocate GPU buffers for the Studio world.");
            }
            parts_ = std::move(loaded);
            PruneGlbGpuCache();
            particleEmitters_ = std::move(loadedParticleEmitters);
            particleInstances_.clear();
            dynamicBodies_ = std::move(loadedDynamicBodies);
            dynamicPhysicsOwnerUserId_ = 0;
            localPhysicsUserId_ = 0;
            networkSessionConnected_ = false;
            remotePhysicsAuthority_ = false;
            physicsOwnershipClaimRequested_ = false;
            physicsOwnershipClaimSentDuringContact_ = false;
            lastRemotePhysicsUpdateSequence_ = 0;
            gameplayTriggers_ = std::move(gameplayTriggers);
            seatSurfaces_ = std::move(loadedSeatSurfaces);
            seatedSeatIndex_.reset();
            waterVolumes_ = std::move(waterVolumes);
            collisionBounds_ = std::move(collisionBounds);
            collisionPartIndices_ = std::move(collisionPartIndices);
            terrainSurfaces_ = std::move(terrainSurfaces);
            collisionWorld_.Rebuild(collisionBounds_, terrainSurfaces_);
            RebuildNameOcclusionWorld();
            modelColliderBoxCount_ = static_cast<size_t>(std::count_if(
                collisionBounds_.begin(), collisionBounds_.end(),
                [](const gbphysics::Aabb& collider) {
                    return (collider.entityId & kCompoundColliderMask) != 0;
                }));
            if (!RebuildDynamicBodyCollisionWorld()) return false;
            terrainColliderCount_ = collisionWorld_.TerrainCount();
            luaPartIndices_ = std::move(loadedLuaPartIndices);
            luaSession_ = std::move(loadedLuaSession);
            batches_ = std::move(newBatches);
            transparentParts_ = std::move(newTransparentParts);
            transparentInstanceBuffer_ = std::move(newTransparentInstanceBuffer);
            skyboxTexture_ = std::move(newSkyboxTexture);
            lighting_ = worldLighting;
            LoadAvatarEquipment();
            voidLevel_ = loadedVoidLevel;
            waterLevel_ = loadedWaterLevel;
            worldWater_ = std::move(loadedWorldWater);
            shadowDirty_ = true;
            shadowTarget_ = {
                std::numeric_limits<float>::quiet_NaN(),
                std::numeric_limits<float>::quiet_NaN(),
                std::numeric_limits<float>::quiet_NaN()
            };
            parentedEntityCount_ = parentedEntityCount;
            customModelCount_ = customModelCount;
            texturedModelGroupCount_ = texturedModelGroups.size();
            currentWorldTitle_ = ReadTitle(project.Find("title"), path);
            FrameWorld();
            if (preserveCamera) camera_ = previousCamera;
            worldLoaded_ = true;
            if (explicitSpawn) {
                playerSpawn_ = *explicitSpawn;
            } else if (!collisionWorld_.Colliders().empty()) {
                const gbphysics::Aabb* support = &collisionWorld_.Colliders().front();
                float supportArea = -1.0f;
                for (const gbphysics::Aabb& bounds : collisionWorld_.Colliders()) {
                    const float area = (bounds.maximum.x - bounds.minimum.x) *
                        (bounds.maximum.z - bounds.minimum.z);
                    if (area > supportArea) {
                        supportArea = area;
                        support = &bounds;
                    }
                }
                playerSpawn_ = {
                    (support->minimum.x + support->maximum.x) * 0.5f,
                    support->maximum.y + gbphysics::PlayerController::HalfHeight() + 0.05f,
                    (support->minimum.z + support->maximum.z) * 0.5f
                };
            } else {
                playerSpawn_ = terrainSpawn.value_or(gbphysics::Vec3{ 0.0f, 4.0f, 0.0f });
            }
            player_.Reset(playerSpawn_);
            seatedSeatIndex_.reset();
            checkpointSpawn_ = playerSpawn_;
            coins_ = 0;
            deaths_ = 0;
            stage_ = 0;
            won_ = false;
            UpdateWindowTitle(0);
            SetNativeLoadingProgress(100, L"World ready");
            return true;
        } catch (const std::exception& error) {
            const std::string message = error.what();
            lastLoadError_ = message;
            WriteNativeErrorLog(std::string("project_load_failure: ") + message);
            const int count = MultiByteToWideChar(CP_UTF8, 0, message.c_str(), -1, nullptr, 0);
            std::wstring details;
            if (count > 1) {
                details.resize(static_cast<size_t>(count));
                MultiByteToWideChar(CP_UTF8, 0, message.c_str(), -1, details.data(), count);
                details.pop_back();
            }
            if (showFailureDialog) {
                MessageBoxW(window_, details.c_str(), L"Could not load Studio project", MB_OK | MB_ICONERROR);
            }
            return false;
        }
    }

    void SetStudioEditorMode(bool enabled) {
        studioEditorMode_ = enabled;
        if (enabled) playerMode_ = false;
    }

    void SetStudioCameraPose(float x, float y, float z, float yaw, float pitch) {
        if (!studioEditorMode_ ||
            !std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z) ||
            !std::isfinite(yaw) || !std::isfinite(pitch) ||
            std::abs(x) > 100000.0f || std::abs(y) > 100000.0f ||
            std::abs(z) > 100000.0f) {
            return;
        }
        camera_.position = { x, y, z };
        camera_.yaw = yaw;
        camera_.pitch = std::clamp(pitch, -1.55f, 1.55f);
        camera_.yawTarget = yaw;
        camera_.pitchTarget = camera_.pitch;
    }

    const std::string& LastLoadError() const { return lastLoadError_; }

    void SetStudioSelection(std::string entityId) {
        selectedEntityId_ = std::move(entityId);
    }

    void SetStudioTool(std::string mode) {
        studioToolMode_ = std::move(mode);
    }

    void OpenWorldDialog() {
        wchar_t fileName[32768]{};
        OPENFILENAMEW dialog{};
        dialog.lStructSize = sizeof(dialog);
        dialog.hwndOwner = window_;
        dialog.lpstrFilter = L"Studio project JSON (*.json)\0*.json\0All files (*.*)\0*.*\0";
        dialog.lpstrFile = fileName;
        dialog.nMaxFile = static_cast<DWORD>(std::size(fileName));
        dialog.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
        dialog.lpstrTitle = L"Open a GreenBlox Studio project";
        if (GetOpenFileNameW(&dialog)) LoadWorld(std::filesystem::path(fileName));
    }

    void ToggleGameplay() {
        TogglePlayerMode();
    }

    void ToggleCollisionDebug() {
        collisionDebug_ = !collisionDebug_;
        UpdateWindowTitle(0);
    }

    void StartPlayerMode() {
        if (!playerMode_) TogglePlayerMode();
    }

    void StartNativeSession(
        std::string apiOrigin,
        std::string authToken,
        std::string placeId,
        std::string placeRevision,
        std::string joinCode) {
        if (authToken.empty()) {
            nativeSessionError_ = "Multiplayer requires a signed-in GreenBlox account.";
            return;
        }
        std::string title = WideToUtf8(currentWorldTitle_);
        nativeSessionError_.clear();
        nativeSession_.Start(
            std::move(apiOrigin),
            std::move(authToken),
            std::move(placeId),
            std::move(title),
            std::move(placeRevision),
            std::move(joinCode));
    }

    void WaitForNativeSessionReady(std::chrono::milliseconds timeout) const {
        const auto deadline = std::chrono::steady_clock::now() + timeout;
        while (std::chrono::steady_clock::now() < deadline) {
            const auto snapshot = nativeSession_.GetSnapshot();
            if (snapshot.connected || !snapshot.error.empty() || !snapshot.connecting) return;
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
    }

    void PublishHudState() {
        PublishHudBridgeState();
    }

    void StopNativeSession() {
        nativeSession_.Stop();
    }

    bool ChatInputActive() const {
        return chatInputActive_;
    }

    void BeginChatInput() {
        if (menuOpen_ || !nativeSession_.GetSnapshot().connected) return;
        chatDraft_.clear();
        chatOverlayOpen_ = true;
        chatInputActive_ = true;
        SynchronizeFirstPersonMouseLock();
        UpdateWindowTitle(0);
    }

    void CloseChatOverlay() {
        chatOverlayOpen_ = false;
        chatInputActive_ = false;
        SynchronizeFirstPersonMouseLock();
        UpdateWindowTitle(0);
    }

    bool CopySessionCodeToClipboard(std::string_view code) {
        if (code.empty() || !OpenClipboard(window_)) return false;
        bool copied = false;
        if (EmptyClipboard()) {
            const std::wstring wideCode = Utf8ToWideForTitle(code);
            const SIZE_T bytes = (wideCode.size() + 1) * sizeof(wchar_t);
            HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, bytes);
            if (memory) {
                void* destination = GlobalLock(memory);
                if (destination) {
                    std::memcpy(destination, wideCode.c_str(), bytes);
                    GlobalUnlock(memory);
                    if (SetClipboardData(CF_UNICODETEXT, memory)) {
                        copied = true;
                    } else {
                        GlobalFree(memory);
                    }
                } else {
                    GlobalFree(memory);
                }
            }
        }
        CloseClipboard();
        return copied;
    }

    void AppendChatCharacter(wchar_t character) {
        if (!chatInputActive_ || character < 0x20 || character == 0x7f ||
            (character >= 0xd800 && character <= 0xdfff)) {
            return;
        }
        chatDraft_.push_back(character);
        if (WideToUtf8(chatDraft_).size() > 500) chatDraft_.pop_back();
        UpdateWindowTitle(0);
    }

    void BackspaceChatCharacter() {
        if (chatInputActive_ && !chatDraft_.empty()) {
            chatDraft_.pop_back();
            UpdateWindowTitle(0);
        }
    }

    void SubmitChatInput() {
        if (!chatInputActive_) return;
        if (chatDraft_.find_first_not_of(L" \t\r\n") != std::wstring::npos) {
            std::string message = WideToUtf8(chatDraft_);
            if (!nativeSession_.SendChat(message)) {
                UpdateWindowTitle(0);
                return;
            }
            localChatBubbleText_ = std::move(message);
            localChatBubbleCreatedAt_ = std::chrono::duration_cast<
                std::chrono::milliseconds>(
                    std::chrono::system_clock::now().time_since_epoch()).count();
        }
        chatDraft_.clear();
        UpdateWindowTitle(0);
    }

    void CancelChatInput() {
        if (!chatInputActive_) return;
        chatDraft_.clear();
        chatOverlayOpen_ = false;
        chatInputActive_ = false;
        menuOpen_ = true;
        menuPage_ = 0;
        selectedMenuItem_ = 0;
        SynchronizeFirstPersonMouseLock();
        UpdateWindowTitle(0);
    }

    bool MenuOpen() const {
        return menuOpen_;
    }

    std::vector<int> VisibleMenuTabs() const {
        std::vector<int> tabs{ 0, 1, 2, 3 };
        if (nativeSession_.GetSnapshot().connected) {
            tabs.push_back(4);
            tabs.push_back(5);
        }
        tabs.push_back(6);
        tabs.push_back(7);
        return tabs;
    }

    void TogglePauseMenu() {
        if (!playerMode_) return;
        if (chatOverlayOpen_) {
            chatOverlayOpen_ = false;
            chatInputActive_ = false;
            menuOpen_ = true;
            menuPage_ = 0;
            selectedMenuItem_ = 0;
            SynchronizeFirstPersonMouseLock();
            UpdateWindowTitle(0);
            return;
        }
        menuOpen_ = !menuOpen_;
        menuPage_ = 0;
        selectedMenuItem_ = 0;
        SynchronizeFirstPersonMouseLock();
        UpdateWindowTitle(0);
    }

    bool HandleMenuKey(UINT key) {
        if (!playerMode_) return false;
        if (key == VK_ESCAPE) {
            TogglePauseMenu();
            return true;
        }
        if (key == 'L' && !chatOverlayOpen_) {
            PostMessageW(window_, WM_CLOSE, 0, 0);
            return true;
        }
        if (key == 'R' && menuOpen_) {
            RespawnPlayer();
            return true;
        }
        if (key == VK_TAB && menuOpen_) {
            const std::vector<int> tabs = VisibleMenuTabs();
            const auto current = std::find(tabs.begin(), tabs.end(), menuPage_);
            const size_t index = current == tabs.end()
                ? 0
                : static_cast<size_t>(std::distance(tabs.begin(), current));
            menuPage_ = tabs[(index + 1) % tabs.size()];
            selectedMenuItem_ = 0;
            UpdateWindowTitle(0);
            return true;
        }
        if (!menuOpen_) return false;
        if (menuPage_ == 6) {
            if (key == VK_UP || key == VK_DOWN) {
                selectedMenuItem_ = (selectedMenuItem_ + (key == VK_DOWN ? 1 : 10)) % 11;
            } else if (key == VK_LEFT || key == VK_RIGHT || key == VK_RETURN) {
                AdjustMenuSetting(
                    selectedMenuItem_, key == VK_LEFT ? -1 : 1);
            }
        }
        UpdateWindowTitle(0);
        return true;
    }

    void HandleGameMenuClick(float pointX, float pointY) {
        const gbnet::Snapshot network = nativeSession_.GetSnapshot();
        const std::vector<int> tabs = VisibleMenuTabs();
        const float windowWidth = static_cast<float>(width_);
        const float windowHeight = static_cast<float>(height_);
        const float panelWidth = std::min(780.0f, windowWidth - 32.0f);
        const float panelHeight = std::min(580.0f, windowHeight - 32.0f);
        const float left = (windowWidth - panelWidth) * 0.5f;
        const float top = (windowHeight - panelHeight) * 0.5f;
        const float tabHeight = 82.0f;
        const float footerTop = top + panelHeight - 68.0f;

        if (pointY >= top && pointY < top + tabHeight) {
            const float tabWidth = panelWidth / static_cast<float>(tabs.size());
            const int index = static_cast<int>((pointX - left) / tabWidth);
            if (index >= 0 && static_cast<size_t>(index) < tabs.size()) {
                menuPage_ = tabs[static_cast<size_t>(index)];
                selectedMenuItem_ = 0;
            }
            return;
        }

        if (pointX >= left && pointX <= left + panelWidth &&
            pointY >= footerTop && pointY <= top + panelHeight) {
            const int action = std::clamp(
                static_cast<int>((pointX - left) / (panelWidth / 4.0f)), 0, 3);
            switch (action) {
            case 0:
                PostMessageW(window_, WM_CLOSE, 0, 0);
                break;
            case 1:
                RespawnPlayer();
                break;
            case 2:
                ResetGameplayProgress();
                break;
            case 3:
                menuOpen_ = false;
                break;
            }
            return;
        }

        if (menuPage_ == 6) {
            const float bodyTop = top + 94.0f;
            const int row = static_cast<int>((pointY - bodyTop) / 32.0f);
            if (row < 0 || row >= 11) return;
            selectedMenuItem_ = row;
            if (row == 6 || row == 7) {
                AdjustMenuSetting(row, 1);
            } else if (row == 8) {
                const float sliderStart = left + panelWidth * 0.55f;
                const float sliderWidth = panelWidth * 0.35f;
                const float ratio = std::clamp(
                    (pointX - sliderStart) / sliderWidth, 0.0f, 1.0f);
                nativeSensitivity_ = 0.0006f + ratio * (0.0042f - 0.0006f);
                SaveNativeSettings();
            }
            return;
        }

        if (menuPage_ == 4 && network.connected &&
            pointY >= top + panelHeight - 122.0f && pointY < footerTop) {
            if (chatInputActive_) {
                SubmitChatInput();
            } else {
                chatInputActive_ = true;
                SynchronizeFirstPersonMouseLock();
            }
        }
    }

    bool HandleMenuClick(int x, int y) {
        const float pointX = static_cast<float>(x);
        const float pointY = static_cast<float>(y);
        if (!menuOpen_) {
            if (pointY >= 16.0f && pointY <= 60.0f) {
                if (pointX >= 16.0f && pointX <= 60.0f) {
                    menuOpen_ = true;
                    chatOverlayOpen_ = false;
                    menuPage_ = 0;
                } else if (pointX >= 62.0f && pointX <= 106.0f &&
                           nativeSession_.GetSnapshot().connected) {
                    BeginChatInput();
                } else if (pointX >= static_cast<float>(width_) - 60.0f &&
                           pointX <= static_cast<float>(width_) - 16.0f) {
                    menuOpen_ = true;
                    chatOverlayOpen_ = false;
                    menuPage_ = 6;
                }
            } else if (chatOverlayOpen_ && pointX >= 320.0f &&
                       pointX <= 370.0f && pointY >= 72.0f && pointY <= 108.0f) {
                CloseChatOverlay();
            } else if (nativeSession_.GetSnapshot().connected &&
                       !leaderboardCollapsed_ &&
                       pointX >= static_cast<float>(width_) - 252.0f &&
                       pointX <= static_cast<float>(width_) - 16.0f &&
                       pointY > 102.0f && pointY <= static_cast<float>(height_)) {
                const gbnet::Snapshot network = nativeSession_.GetSnapshot();
                const size_t visiblePlayers = std::min<size_t>(network.players.size(), 6);
                const auto localPlayer = std::find_if(
                    network.players.begin(), network.players.end(),
                    [&network](const gbnet::PlayerState& player) {
                        return player.userId == network.userId;
                    });
                const bool pinLocalPlayer = localPlayer != network.players.end() &&
                    static_cast<size_t>(std::distance(network.players.begin(), localPlayer)) >=
                        visiblePlayers;
                const float leaderboardHeight = 44.0f +
                    static_cast<float>(visiblePlayers) * 42.0f +
                    (pinLocalPlayer ? 42.0f : 0.0f) +
                    (network.code.empty() ? 0.0f : 28.0f);
                const float codeTop = 64.0f + leaderboardHeight - 28.0f;
                if (!network.code.empty() && pointY >= codeTop &&
                    pointY <= 64.0f + leaderboardHeight) {
                    if (CopySessionCodeToClipboard(network.code)) {
                        sessionCodeCopiedUntil_ = Clock::now() + std::chrono::milliseconds(1400);
                    } else {
                        MessageBoxW(window_, L"Не удалось скопировать код сессии.",
                                    L"GreenBlox", MB_OK | MB_ICONWARNING);
                    }
                } else {
                    return false;
                }
            } else if (nativeSession_.GetSnapshot().connected &&
                       pointX >= static_cast<float>(width_) - 252.0f &&
                       pointX <= static_cast<float>(width_) - 16.0f &&
                       pointY >= 64.0f && pointY <= 102.0f) {
                leaderboardCollapsed_ = !leaderboardCollapsed_;
            } else {
                return false;
            }
        } else {
            HandleGameMenuClick(pointX, pointY);
        }
        SynchronizeFirstPersonMouseLock();
        UpdateWindowTitle(0);
        return true;
    }

    void ApplyLaunchGraphicsSettings() {
        LoadNativeSettings();
        lighting_.bloomEnabled = ReadBooleanEnvironment(
            L"GREENBLOX_NATIVE_BLOOM", lighting_.bloomEnabled);
        if (lighting_.bloomEnabled) {
            if (lighting_.bloomIntensity <= 0.0f) lighting_.bloomIntensity = 0.75f;
        } else {
            lighting_.bloomIntensity = 0.0f;
        }
        lighting_.ssaoEnabled = ReadBooleanEnvironment(
            L"GREENBLOX_NATIVE_AMBIENT_OCCLUSION", lighting_.ssaoEnabled);
        const float brightness = static_cast<float>(ReadNumberEnvironment(
            L"GREENBLOX_NATIVE_BRIGHTNESS", 100.0, 60.0, 140.0));
        lighting_.exposure = std::clamp(
            lighting_.exposure * (brightness / 100.0f), 0.25f, 5.6f);
    }

    void ReportNativeSettingsError(std::string error) {
        nativeSettingsError_ = std::move(error);
        const std::string logMessage =
            "native_settings: " + nativeSettingsError_;
        WriteNativeErrorLog(logMessage);
        OutputDebugStringA((logMessage + "\n").c_str());
    }

    void LoadNativeSettings() {
        std::string error;
        const std::filesystem::path path = NativeSettingsPath(error);
        if (!error.empty()) {
            ReportNativeSettingsError(std::move(error));
            return;
        }

        gbsettings::NativeUserSettings settings;
        gbsettings::Load(path, settings, error);
        if (!error.empty()) {
            ReportNativeSettingsError(std::move(error));
            return;
        }

        gbsettings::NativeLaunchOverrides overrides;
        if (!ReadEnvironmentVariable(L"GREENBLOX_GRAPHICS_SHADOWS").empty()) {
            overrides.shadowsEnabled = ReadBooleanEnvironment(
                L"GREENBLOX_GRAPHICS_SHADOWS", settings.shadowsEnabled);
        }
        if (!ReadEnvironmentVariable(L"GREENBLOX_NATIVE_FPS_COUNTER").empty()) {
            overrides.showFps = ReadBooleanEnvironment(
                L"GREENBLOX_NATIVE_FPS_COUNTER", settings.showFps);
        }
        if (!ReadEnvironmentVariable(L"GREENBLOX_NATIVE_MOUSE_SENSITIVITY").empty()) {
            overrides.sensitivity = static_cast<float>(ReadNumberEnvironment(
                L"GREENBLOX_NATIVE_MOUSE_SENSITIVITY",
                settings.sensitivity, 0.0006, 0.0042));
        }
        if (!gbsettings::ApplyLaunchOverrides(settings, overrides, error)) {
            ReportNativeSettingsError(std::move(error));
            return;
        }
        shadowsPreferenceEnabled_ = settings.shadowsEnabled;
        lighting_.shadowsEnabled = shadowsPreferenceEnabled_ && graphicsQuality_ >= 3;
        shadowDirty_ = true;
        showFps_ = settings.showFps;
        nativeSensitivity_ = settings.sensitivity;
        nativeSettingsError_.clear();
    }

    void SaveNativeSettings() {
        std::string error;
        const std::filesystem::path path = NativeSettingsPath(error);
        if (!error.empty()) {
            ReportNativeSettingsError(std::move(error));
            return;
        }

        const gbsettings::NativeUserSettings settings{
            shadowsPreferenceEnabled_, showFps_, nativeSensitivity_
        };
        if (!gbsettings::Save(path, settings, error)) {
            ReportNativeSettingsError(std::move(error));
            return;
        }
        nativeSettingsError_.clear();
    }

    void RespawnPlayer() {
        RespawnAtCheckpoint(false);
    }

    void TeleportPlayer(float x, float y, float z) {
        player_.position = { x, y, z };
        player_.velocity = {};
        player_.grounded = false;
        mouseMoveTarget_.reset();
        cameraFollowInitialized_ = false;
        UpdateWindowTitle(0);
    }

    bool SetMouseMoveTarget(int x, int y) {
        if (controlScheme_ != "mouse" || menuOpen_ || !worldLoaded_ ||
            width_ == 0 || height_ == 0) return false;

        const XMVECTOR eye = XMLoadFloat3(&camera_.position);
        const XMVECTOR direction = XMVectorSet(
            std::sin(camera_.yaw) * std::cos(camera_.pitch),
            std::sin(camera_.pitch),
            std::cos(camera_.yaw) * std::cos(camera_.pitch),
            0.0f);
        const XMMATRIX view = XMMatrixLookToLH(
            eye, direction, XMVectorSet(0, 1, 0, 0));
        XMMATRIX projection = XMMatrixPerspectiveFovLH(
            XMConvertToRadians(fieldOfViewDegrees_),
            static_cast<float>(width_) / static_cast<float>(height_),
            0.1f,
            500.0f);
        projection.r[0].m128_f32[0] = -projection.r[0].m128_f32[0];
        const XMMATRIX world = XMMatrixIdentity();
        const XMVECTOR nearPoint = XMVector3Unproject(
            XMVectorSet(static_cast<float>(x), static_cast<float>(y), 0.0f, 1.0f),
            0.0f, 0.0f, static_cast<float>(width_), static_cast<float>(height_),
            0.0f, 1.0f, projection, view, world);
        const XMVECTOR farPoint = XMVector3Unproject(
            XMVectorSet(static_cast<float>(x), static_cast<float>(y), 1.0f, 1.0f),
            0.0f, 0.0f, static_cast<float>(width_), static_cast<float>(height_),
            0.0f, 1.0f, projection, view, world);
        const XMVECTOR ray = XMVector3Normalize(XMVectorSubtract(farPoint, nearPoint));
        const float rayY = XMVectorGetY(ray);
        if (!std::isfinite(rayY) || rayY >= -0.001f) return false;

        const float groundY = player_.position.y - gbphysics::PlayerController::HalfHeight();
        const float distance = (groundY - XMVectorGetY(nearPoint)) / rayY;
        if (!std::isfinite(distance) || distance <= 0.0f || distance > 400.0f) return false;
        const XMVECTOR target = XMVectorAdd(nearPoint, XMVectorScale(ray, distance));
        gbphysics::Vec3 destination{
            XMVectorGetX(target),
            groundY,
            XMVectorGetZ(target)
        };
        const float dx = destination.x - player_.position.x;
        const float dz = destination.z - player_.position.z;
        if (!std::isfinite(dx) || !std::isfinite(dz) ||
            std::hypot(dx, dz) > 400.0f) return false;
        mouseMoveTarget_ = destination;
        return true;
    }

    void SetExternalMenuOpen(bool open) {
        menuOpen_ = open;
        if (open) {
            chatOverlayOpen_ = false;
            chatInputActive_ = false;
        }
        SynchronizeFirstPersonMouseLock();
        UpdateWindowTitle(0);
    }

    void SetExternalMenuSettings(
        bool shadows,
        bool showFps,
        float sensitivity,
        std::string_view cameraMode,
        std::string_view controlScheme,
        bool fullscreen,
        int quality,
        bool clouds) {
        graphicsQuality_ = std::clamp(quality, 1, 10);
        shadowsPreferenceEnabled_ = shadows;
        lighting_.shadowsEnabled = shadowsPreferenceEnabled_ && graphicsQuality_ >= 3;
        shadowDirty_ = true;
        showFps_ = showFps;
        cloudsEnabled_ = clouds;
        particleEffectsEnabled_ = particleEffectsPreference_ && graphicsQuality_ > 2;
        nativeSensitivity_ = std::clamp(sensitivity, 0.0006f, 0.0042f);
        if (cameraMode != cameraMode_) {
            if (cameraMode == "first") {
                cameraDistanceBeforeFirstPerson_ = cameraFollowTargetDistance_;
                cameraFollowTargetDistance_ = 0.0f;
            } else if (cameraMode_ == "first") {
                cameraFollowTargetDistance_ = std::clamp(
                    cameraDistanceBeforeFirstPerson_, 3.0f, 22.0f);
            }
            cameraMode_ = cameraMode;
        }
        if (controlScheme == "keyboard" || controlScheme == "arrows" ||
            controlScheme == "mouse") {
            if (controlScheme_ != controlScheme) mouseMoveTarget_.reset();
            controlScheme_ = controlScheme;
        }
        if (!SetFullscreen(fullscreen)) {
            WriteNativeErrorLog("settings: could not change fullscreen mode");
        }
        SynchronizeFirstPersonMouseLock();
        SaveNativeSettings();
    }

    bool SetFullscreen(bool fullscreen) {
        if (!window_) return false;
        if (fullscreen == fullscreen_) return true;

        if (fullscreen) {
            RECT windowRect{};
            if (!GetWindowRect(window_, &windowRect)) return false;
            const HMONITOR monitor = MonitorFromWindow(window_, MONITOR_DEFAULTTONEAREST);
            MONITORINFO monitorInfo{};
            monitorInfo.cbSize = sizeof(monitorInfo);
            if (!monitor || !GetMonitorInfoW(monitor, &monitorInfo)) return false;

            windowedRect_ = windowRect;
            windowedStyle_ = static_cast<DWORD>(GetWindowLongPtrW(window_, GWL_STYLE));
            const LONG_PTR fullscreenStyle =
                (static_cast<LONG_PTR>(windowedStyle_) & ~static_cast<LONG_PTR>(WS_OVERLAPPEDWINDOW)) |
                WS_POPUP;
            SetWindowLongPtrW(window_, GWL_STYLE, fullscreenStyle);
            if (!SetWindowPos(
                    window_, HWND_TOP,
                    monitorInfo.rcMonitor.left, monitorInfo.rcMonitor.top,
                    monitorInfo.rcMonitor.right - monitorInfo.rcMonitor.left,
                    monitorInfo.rcMonitor.bottom - monitorInfo.rcMonitor.top,
                    SWP_FRAMECHANGED)) {
                SetWindowLongPtrW(window_, GWL_STYLE, windowedStyle_);
                return false;
            }
        } else {
            const LONG_PTR fullscreenStyle = GetWindowLongPtrW(window_, GWL_STYLE);
            SetWindowLongPtrW(window_, GWL_STYLE, static_cast<LONG_PTR>(windowedStyle_));
            if (!SetWindowPos(
                    window_, nullptr,
                    windowedRect_.left, windowedRect_.top,
                    windowedRect_.right - windowedRect_.left,
                    windowedRect_.bottom - windowedRect_.top,
                    SWP_FRAMECHANGED | SWP_NOZORDER | SWP_NOOWNERZORDER)) {
                SetWindowLongPtrW(window_, GWL_STYLE, fullscreenStyle);
                return false;
            }
        }
        fullscreen_ = fullscreen;
        return true;
    }

    void ResetGameplayProgress() {
        coins_ = 0;
        deaths_ = 0;
        stage_ = 0;
        won_ = false;
        gameplayElapsed_ = 0.0f;
        checkpointSpawn_ = playerSpawn_;
        player_.Reset(playerSpawn_);
        mouseMoveTarget_.reset();
        seatedSeatIndex_.reset();
        cameraFollowInitialized_ = false;

        bool rebuildBatches = false;
        for (GameplayTrigger& trigger : gameplayTriggers_) {
            if (trigger.kind == GameplayTriggerKind::Coin && trigger.consumed &&
                trigger.partIndex < parts_.size()) {
                parts_[trigger.partIndex].visible = true;
                rebuildBatches = true;
            }
            trigger.consumed = false;
        }
        if (rebuildBatches && !RebuildSceneBatches()) {
            PostQuitMessage(1);
            return;
        }
        UpdateWindowTitle(0);
    }

    void SetPlayerAvatarColors(const std::array<std::string, 7>& colors) {
        for (const std::string& color : colors) {
            if (color.size() != 7 || color.front() != '#' ||
                !std::all_of(color.begin() + 1, color.end(), [](unsigned char digit) {
                    return std::isxdigit(digit) != 0;
                })) {
                return;
            }
        }
        lighting_.playerColors = colors;
    }

    void SetApplicationActive(bool active) {
        applicationActive_ = active;
        SynchronizeFirstPersonMouseLock();
    }

    bool ShouldRender() const {
        return !IsIconic(window_);
    }

    void Render() {
        if (maximumFps_ > 0 && nextFrameDeadline_ != Clock::time_point{}) {
            std::this_thread::sleep_until(nextFrameDeadline_);
        }
        if (!PollGpuProfileQueries()) {
            PostQuitMessage(1);
            return;
        }
        const auto now = Clock::now();
        if (maximumFps_ > 0) {
            nextFrameDeadline_ = now + std::chrono::duration_cast<Clock::duration>(
                std::chrono::duration<double>(1.0 / maximumFps_));
        }
        const float delta = std::clamp(std::chrono::duration<float>(now - previousFrame_).count(), 0.0f, 0.05f);
        previousFrame_ = now;
        UpdateRemoteAvatarAnimations(delta);
        if (!menuOpen_ && !chatOverlayOpen_) {
            gameplayElapsed_ += delta;
            UpdateCameraRotation(delta);
            physicsAccumulator_.AddFrameTime(
                delta, kFixedPhysicsStep, kMaximumPhysicsStepsPerFrame);
            while (physicsAccumulator_.HasStep(kFixedPhysicsStep)) {
                collisionWorld_.ClearFrameDisplacements();
                dynamicBodyCollisionWorld_.ClearFrameDisplacements();
                auto stageStart = Clock::now();
                if (!UpdateLuaScripts(kFixedPhysicsStep)) {
                    PostQuitMessage(1);
                    return;
                }
                RecordProfileStage(ProfileStage::Luau, stageStart, Clock::now());

                stageStart = Clock::now();
                if (!UpdateDynamicBodies(kFixedPhysicsStep)) {
                    PostQuitMessage(1);
                    return;
                }
                if (particleEffectsEnabled_) UpdateParticleEmitters(kFixedPhysicsStep);
                RecordProfileStage(ProfileStage::Dynamic, stageStart, Clock::now());
                if (playerMode_ && !menuOpen_) {
                    stageStart = Clock::now();
                    if (!UpdatePlayerPhysics(kFixedPhysicsStep)) return;
                    RecordProfileStage(ProfileStage::Camera, stageStart, Clock::now());
                }
                if (playerMode_) {
                    const gbnet::Snapshot session = nativeSession_.GetSnapshot();
                    if (session.connecting || session.connected) {
                        gbnet::LocalState state;
                        state.x = player_.position.x;
                        state.y = player_.position.y;
                        state.z = player_.position.z;
                        state.face = player_.facing;
                        state.grounded = player_.grounded;
                        state.coins = coins_;
                        state.deaths = deaths_;
                        state.stage = stage_;
                        state.won = won_;
                        constexpr std::array<std::string_view, 7> colorKeys{
                            "head", "torso", "leftArm", "rightArm", "leftLeg", "rightLeg", "shirt"
                        };
                        bool validAvatarColors = true;
                        for (const std::string& color : lighting_.playerColors) {
                            validAvatarColors = validAvatarColors && color.size() == 7 &&
                                color.front() == '#' &&
                                std::all_of(color.begin() + 1, color.end(), [](unsigned char digit) {
                                    return std::isxdigit(digit) != 0;
                                });
                        }
                        if (validAvatarColors) {
                            state.avatarColorsJson = "{";
                            for (size_t colorIndex = 0; colorIndex < colorKeys.size(); ++colorIndex) {
                                if (colorIndex != 0) state.avatarColorsJson.push_back(',');
                                state.avatarColorsJson += "\"" + std::string(colorKeys[colorIndex]) +
                                    "\":\"" + lighting_.playerColors[colorIndex] + "\"";
                            }
                            state.avatarColorsJson.push_back('}');
                        }
                        state.dynamicBodies.reserve(dynamicBodies_.size());
                        for (const DynamicBodyState& bodyState : dynamicBodies_) {
                            gbnet::ReplicatedBodyState body;
                            body.id = bodyState.networkId;
                            body.position = {
                                bodyState.body.position.x,
                                bodyState.body.position.y,
                                bodyState.body.position.z
                            };
                            body.rotation = {
                                bodyState.body.rotation.x,
                                bodyState.body.rotation.y,
                                bodyState.body.rotation.z
                            };
                            body.velocity = {
                                bodyState.body.velocity.x,
                                bodyState.body.velocity.y,
                                bodyState.body.velocity.z
                            };
                            body.angularVelocity = {
                                bodyState.body.angularVelocity.x,
                                bodyState.body.angularVelocity.y,
                                bodyState.body.angularVelocity.z
                            };
                            body.grounded = bodyState.body.grounded;
                            body.claim = physicsOwnershipClaimRequested_;
                            state.dynamicBodies.push_back(std::move(body));
                        }
                        nativeSession_.SetLocalState(std::move(state));
                    }
                }
                physicsAccumulator_.CompleteStep(kFixedPhysicsStep);
            }
            auto stageStart = Clock::now();
            if (!UpdateDynamicBodyInstanceBuffers()) {
                PostQuitMessage(1);
                return;
            }
            RecordProfileStage(ProfileStage::Dynamic, stageStart, Clock::now());

            stageStart = Clock::now();
            if (!UpdateAnimatedCoins()) {
                PostQuitMessage(1);
                return;
            }
            RecordProfileStage(ProfileStage::Dynamic, stageStart, Clock::now());

            stageStart = Clock::now();
            UpdateCamera(delta);
            RecordProfileStage(ProfileStage::Camera, stageStart, Clock::now());
        }

        const XMVECTOR eye = XMLoadFloat3(&camera_.position);
        const XMVECTOR direction = XMVectorSet(
            std::sin(camera_.yaw) * std::cos(camera_.pitch),
            std::sin(camera_.pitch),
            std::cos(camera_.yaw) * std::cos(camera_.pitch),
            0.0f);
        const XMMATRIX view = XMMatrixLookToLH(eye, direction, XMVectorSet(0, 1, 0, 0));
        XMMATRIX projection = XMMatrixPerspectiveFovLH(
            XMConvertToRadians(studioEditorMode_ ? 58.0f : fieldOfViewDegrees_),
            static_cast<float>(width_) / static_cast<float>(height_),
            0.1f,
            500.0f);
        // Three.js and Direct3D assign opposite screen-right directions to +Z.
        projection.r[0].m128_f32[0] = -projection.r[0].m128_f32[0];
        const XMMATRIX viewProjection = view * projection;

        const auto renderSubmitStart = Clock::now();
        GpuProfileFrame* gpuProfileFrame = nullptr;
        GpuProfileFrame& candidate = gpuProfileFrames_[nextGpuProfileSlot_];
        nextGpuProfileSlot_ = (nextGpuProfileSlot_ + 1) % gpuProfileFrames_.size();
        if (!candidate.pending) {
            gpuProfileFrame = &candidate;
            gpuProfileFrame->width = width_;
            gpuProfileFrame->height = height_;
            context_->Begin(gpuProfileFrame->disjoint.Get());
            context_->End(gpuProfileFrame->start.Get());
        }
        DrawShadowMap();
        DrawLocalShadowMaps();
        if (gpuProfileFrame) {
            context_->End(gpuProfileFrame->stageEnds[
                static_cast<size_t>(GpuProfileStage::Shadow)].Get());
        }

        const float clearColor[] = {
            lighting_.skyColor.x, lighting_.skyColor.y,
            lighting_.skyColor.z, lighting_.skyColor.w
        };
        context_->ClearRenderTargetView(renderTarget_.Get(), clearColor);
        const float clearLinearDepth[] = { 500.0f, 0.0f, 0.0f, 0.0f };
        context_->ClearRenderTargetView(
            linearDepthRenderTarget_.Get(), clearLinearDepth);
        context_->ClearDepthStencilView(depthView_.Get(), D3D11_CLEAR_DEPTH, 1.0f, 0);
        D3D11_VIEWPORT viewport{};
        viewport.Width = static_cast<float>(width_);
        viewport.Height = static_cast<float>(height_);
        viewport.MinDepth = 0.0f;
        viewport.MaxDepth = 1.0f;
        context_->RSSetViewports(1, &viewport);
        context_->RSSetState(rasterizerState_.Get());
        ID3D11RenderTargetView* sceneTargets[] = {
            renderTarget_.Get(), linearDepthRenderTarget_.Get()
        };
        context_->OMSetRenderTargets(
            static_cast<UINT>(std::size(sceneTargets)), sceneTargets, depthView_.Get());
        context_->OMSetDepthStencilState(depthState_.Get(), 0);
        context_->VSSetShader(vertexShader_.Get(), nullptr, 0);
        context_->PSSetShader(pixelShader_.Get(), nullptr, 0);

        DrawSkybox(viewProjection);
        DrawBatches(viewProjection);
        DrawParticles(viewProjection, direction);
        if (!DrawCollisionDebug(viewProjection)) {
            PostQuitMessage(1);
            return;
        }
        if (!DrawStudioEditorOverlay(viewProjection)) {
            PostQuitMessage(1);
            return;
        }
        if (gpuProfileFrame) {
            context_->End(gpuProfileFrame->stageEnds[
                static_cast<size_t>(GpuProfileStage::Scene)].Get());
        }

        context_->OMSetRenderTargets(0, nullptr, nullptr);
        if (sampleCount_ > 1) {
            context_->ResolveSubresource(
                sceneTexture_.Get(), 0, renderTargetTexture_.Get(), 0,
                DXGI_FORMAT_R16G16B16A16_FLOAT);
            if (lighting_.ssaoEnabled) ResolveLinearDepth();
        }
        if (gpuProfileFrame) {
            context_->End(gpuProfileFrame->stageEnds[
                static_cast<size_t>(GpuProfileStage::Resolve)].Get());
        }
        DrawPostProcess(gpuProfileFrame);
        PublishHudBridgeState();
        const bool nativeHudFrame =
            hudRenderTarget_ && playerMode_ && !studioEditorMode_ && !g_externalHudEnabled;
        if (!DrawHud(viewProjection)) {
            PostQuitMessage(1);
            return;
        }
        if (gpuProfileFrame) {
            context_->End(gpuProfileFrame->disjoint.Get());
            gpuProfileFrame->pending = true;
        }
        RecordProfileStage(ProfileStage::RenderSubmit, renderSubmitStart, Clock::now());
        const auto presentStart = Clock::now();
        const HRESULT presentResult = swapChain_->Present(vsyncEnabled_ ? 1 : 0, 0);
        if (FAILED(presentResult)) {
            ShowFailure(L"Direct3D presentation failed.", presentResult);
            PostQuitMessage(1);
            return;
        }
        if (nativeHudFrame && !nativeHudDrawReported_) {
            WriteEmbeddedOutputLine("GBX_NATIVE_HUD_RENDERED\n");
            nativeHudDrawReported_ = true;
        }
        RecordProfileStage(ProfileStage::Present, presentStart, Clock::now());
        UpdateFps(now);
    }

private:
    using Clock = std::chrono::steady_clock;

    void PublishHudBridgeState() {
        if (!g_externalHudEnabled) return;
        const auto now = Clock::now();
        if (now - lastHudBridgeStateAt_ < std::chrono::milliseconds(250)) return;
        lastHudBridgeStateAt_ = now;

        const gbnet::Snapshot network = nativeSession_.GetSnapshot();
        std::ostringstream json;
        json << "{\"type\":\"state\",\"title\":\""
             << EscapeHudJsonString(WideToUtf8(currentWorldTitle_))
             << "\",\"connecting\":" << (network.connecting ? "true" : "false")
             << ",\"connected\":" << (network.connected ? "true" : "false")
             << ",\"userId\":" << network.userId
             << ",\"sessionId\":\"" << EscapeHudJsonString(network.sessionId)
             << "\",\"code\":\"" << EscapeHudJsonString(network.code)
             << "\",\"error\":\"" << EscapeHudJsonString(
                   !nativeSessionError_.empty() ? nativeSessionError_ :
                   !network.error.empty() ? network.error :
                   !network.chatError.empty() ? network.chatError : nativeSettingsError_)
             << "\",\"settings\":{\"quality\":" << graphicsQuality_
             << ",\"clouds\":" << (cloudsEnabled_ ? "true" : "false")
             << ",\"shadows\":" << (shadowsPreferenceEnabled_ ? "true" : "false")
             << ",\"showFps\":" << (showFps_ ? "true" : "false")
             << ",\"sensitivity\":" << std::setprecision(9) << nativeSensitivity_
             << ",\"cameraMode\":\"" << cameraMode_
             << "\",\"controlScheme\":\"" << controlScheme_
             << "\",\"fullscreen\":" << (fullscreen_ ? "true" : "false")
             << "},\"players\":[";
        json << std::fixed << std::setprecision(3);
        for (size_t index = 0; index < network.players.size(); ++index) {
            const gbnet::PlayerState& player = network.players[index];
            if (index != 0) json << ',';
            const auto finite = [](float value) {
                return std::isfinite(value) ? value : 0.0f;
            };
            json << "{\"userId\":" << player.userId
                 << ",\"name\":\"" << EscapeHudJsonString(player.name)
                 << "\",\"avatarColor\":\"" << EscapeHudJsonString(player.avatarColor)
                 << "\",\"x\":" << finite(player.x)
                 << ",\"y\":" << finite(player.y)
                 << ",\"z\":" << finite(player.z)
                 << ",\"coins\":" << player.coins
                 << ",\"deaths\":" << player.deaths
                 << ",\"stage\":" << player.stage
                 << ",\"won\":" << (player.won ? "true" : "false") << '}';
        }
        json << "],\"messages\":[";
        for (size_t index = 0; index < network.messages.size(); ++index) {
            const gbnet::ChatMessage& message = network.messages[index];
            if (index != 0) json << ',';
            json << "{\"id\":\"" << EscapeHudJsonString(message.id)
                 << "\",\"userId\":" << message.userId
                 << ",\"name\":\"" << EscapeHudJsonString(message.name)
                 << "\",\"avatarColor\":\"" << EscapeHudJsonString(message.avatarColor)
                 << "\",\"text\":\"" << EscapeHudJsonString(message.text)
                 << "\",\"createdAt\":" << message.createdAt << '}';
        }
        json << "]}";

        const std::string state = json.str();
        if (state == lastHudBridgeState_) return;
        lastHudBridgeState_ = state;
        WriteEmbeddedOutputLine("GBX_HUD_STATE " + state + "\n");
    }

    enum class ProfileStage : size_t {
        Camera,
        Luau,
        Dynamic,
        RenderSubmit,
        Present,
        Count
    };
    enum class GpuProfileStage : size_t {
        Shadow,
        Scene,
        Resolve,
        Bloom,
        Composite,
        Total,
        Count
    };

    struct GpuProfileFrame {
        ComPtr<ID3D11Query> disjoint;
        ComPtr<ID3D11Query> start;
        std::array<ComPtr<ID3D11Query>, static_cast<size_t>(GpuProfileStage::Total)> stageEnds;
        UINT width = 0;
        UINT height = 0;
        bool pending = false;
    };

    static SceneLighting ReadSceneLighting(const gbjson::Value* environment) {
        SceneLighting lighting;
        if (!environment) return lighting;

        if (const gbjson::Value* exposure = environment->Find("exposure")) {
            lighting.exposure = static_cast<float>(std::clamp(exposure->Number(1.02), 0.25, 4.0));
        }
        if (const gbjson::Value* enabled = environment->Find("enableHDR");
            enabled && std::get_if<bool>(&enabled->data)) {
            lighting.toneMapping = std::get<bool>(enabled->data);
        }
        if (const gbjson::Value* enabled = environment->Find("shadowsEnabled");
            enabled && std::get_if<bool>(&enabled->data)) {
            lighting.shadowsEnabled = std::get<bool>(enabled->data);
        }
        if (const gbjson::Value* enabled = environment->Find("enableBloom");
            enabled && std::get_if<bool>(&enabled->data)) {
            lighting.bloomEnabled = std::get<bool>(enabled->data);
        }
        if (const gbjson::Value* enabled = environment->Find("enableSSAO");
            enabled && std::get_if<bool>(&enabled->data)) {
            lighting.ssaoEnabled = std::get<bool>(enabled->data);
        }
        if (const gbjson::Value* intensity = environment->Find("bloomIntensity")) {
            lighting.bloomIntensity = static_cast<float>(
                std::clamp(intensity->Number(0.75), 0.0, 2.0));
        }
        if (const gbjson::Value* intensity = environment->Find("ssaoIntensity")) {
            lighting.ssaoIntensity = static_cast<float>(
                std::clamp(intensity->Number(0.55), 0.0, 1.0));
        }
        if (const gbjson::Value* threshold = environment->Find("bloomThreshold")) {
            lighting.bloomThreshold = static_cast<float>(
                std::clamp(threshold->Number(1.0), 0.25, 8.0));
        }
        if (const gbjson::Value* intensity = environment->Find("volumetricIntensity")) {
            lighting.volumetricIntensity = static_cast<float>(
                std::clamp(intensity->Number(0.65), 0.0, 2.0));
        }
        if (const gbjson::Value* anisotropy = environment->Find("volumetricAnisotropy")) {
            lighting.volumetricAnisotropy = static_cast<float>(
                std::clamp(anisotropy->Number(0.25), -0.8, 0.8));
        }
        if (!lighting.bloomEnabled) lighting.bloomIntensity = 0.0f;

        if (const gbjson::Value* sky = environment->Find("skyColor")) {
            lighting.skyColor = ParseColor(sky->String(), lighting.skyColor);
        }
        if (const gbjson::Value* skybox = environment->Find("skyboxUrl")) {
            lighting.skyboxUrl = std::string(skybox->String());
        }
        if (const gbjson::Value* colors = environment->Find("playerColors")) {
            constexpr std::array<std::string_view, 7> colorNames{
                "head", "torso", "leftArm", "rightArm", "leftLeg", "rightLeg", "shirt"
            };
            for (size_t index = 0; index < colorNames.size(); ++index) {
                if (const gbjson::Value* color = colors->Find(colorNames[index]);
                    color && !color->String().empty()) {
                    lighting.playerColors[index] = std::string(color->String());
                }
            }
        }
        lighting.avatarEquipment =
            gbavatar::ParseEquipment(environment->Find("playerEquipment"));
        lighting.fogColor = lighting.skyColor;
        if (const gbjson::Value* color = environment->Find("fogColor")) {
            lighting.fogColor = ParseColor(color->String(), lighting.fogColor);
        }
        const gbjson::Value* fogEnabled = environment->Find("fogEnabled");
        const gbjson::Value* fogDensity = environment->Find("fogDensity");
        const double density = fogDensity ? fogDensity->Number(0.0) : 0.0;
        const double atmosphereDensity = environment->Find("atmosphereDensity")
            ? environment->Find("atmosphereDensity")->Number(0.3)
            : 0.3;
        const double atmosphereHaze = environment->Find("atmosphereHaze")
            ? environment->Find("atmosphereHaze")->Number(0.0)
            : 0.0;
        const double atmosphereOffset = environment->Find("atmosphereOffset")
            ? environment->Find("atmosphereOffset")->Number(0.0)
            : 0.0;
        const double effectiveDensity = density *
            (1.0 + std::clamp(atmosphereDensity, 0.0, 1.0) * 0.35 +
                std::clamp(atmosphereHaze, 0.0, 10.0) * 0.06) *
            (1.0 - std::clamp(atmosphereOffset, -1.0, 1.0) * 0.4);
        const bool hasFogEnabled = fogEnabled && std::get_if<bool>(&fogEnabled->data);
        const bool isFogEnabled = hasFogEnabled
            ? std::get<bool>(fogEnabled->data)
            : density > 0.0;
        lighting.fogParameters = {
            static_cast<float>(std::clamp(effectiveDensity, 0.0, 0.2)),
            isFogEnabled ? 1.0f : 0.0f,
            0.0f,
            0.0f
        };
        if (const gbjson::Value* volumetric = environment->Find("volumetricLighting");
            volumetric && std::get_if<bool>(&volumetric->data)) {
            lighting.volumetricEnabled = std::get<bool>(volumetric->data);
        }

        XMFLOAT4 ambient = lighting.ambientColor;
        if (const gbjson::Value* color = environment->Find("ambientColor")) {
            const float intensity = ambient.w;
            ambient = ParseColor(color->String(), ambient);
            ambient.w = intensity;
        }
        if (const gbjson::Value* intensity = environment->Find("ambientIntensity")) {
            ambient.w = static_cast<float>(std::clamp(intensity->Number(ambient.w), 0.0, 2.0));
        }
        lighting.ambientColor = ambient;

        XMFLOAT4 sun = lighting.sunColor;
        if (const gbjson::Value* color = environment->Find("sunColor")) {
            const float intensity = sun.w;
            sun = ParseColor(color->String(), sun);
            sun.w = intensity;
        }
        if (const gbjson::Value* intensity = environment->Find("sunIntensity")) {
            sun.w = static_cast<float>(std::clamp(intensity->Number(sun.w), 0.0, 4.0));
        }
        lighting.sunColor = sun;

        XMFLOAT3 direction{ lighting.sunDirection.x, lighting.sunDirection.y, lighting.sunDirection.z };
        ReadVector(environment->Find("sunDirection"), direction, direction);
        const float lengthSquared = direction.x * direction.x +
            direction.y * direction.y + direction.z * direction.z;
        if (std::isfinite(lengthSquared) && lengthSquared > 0.000001f) {
            const float inverseLength = 1.0f / std::sqrt(lengthSquared);
            lighting.sunDirection = {
                direction.x * inverseLength,
                direction.y * inverseLength,
                direction.z * inverseLength,
                lighting.sunDirection.w
            };
        }
        if (const gbjson::Value* timeValue = environment->Find("timeOfDay");
            timeValue && std::get_if<double>(&timeValue->data)) {
            constexpr float radiansPerDegree = 0.017453292519943295f;
            constexpr float declination = 12.0f * radiansPerDegree;
            const gbjson::Value* latitudeValue = environment->Find("latitude");
            const float latitudeDegrees = static_cast<float>(std::clamp(
                latitudeValue ? latitudeValue->Number(35.0) : 35.0, -90.0, 90.0));
            const float hourAngle = static_cast<float>(
                (std::clamp(timeValue->Number(12.0), 0.0, 24.0) - 12.0) * 15.0) *
                radiansPerDegree;
            const float latitude = latitudeDegrees * radiansPerDegree;
            const float sunY = std::sin(latitude) * std::sin(declination) +
                std::cos(latitude) * std::cos(declination) * std::cos(hourAngle);
            XMFLOAT3 timeDirection{
                std::cos(declination) * std::sin(hourAngle),
                sunY,
                std::sin(latitude) * std::cos(declination) * std::cos(hourAngle) -
                    std::cos(latitude) * std::sin(declination)
            };
            const float directionLength = std::sqrt(
                timeDirection.x * timeDirection.x +
                timeDirection.y * timeDirection.y +
                timeDirection.z * timeDirection.z);
            if (std::isfinite(directionLength) && directionLength > 0.000001f) {
                lighting.sunDirection = {
                    timeDirection.x / directionLength,
                    timeDirection.y / directionLength,
                    timeDirection.z / directionLength,
                    lighting.sunDirection.w
                };
            }
            const float daylight = std::clamp(sunY, 0.0f, 1.0f);
            lighting.sunColor.w *= 0.025f + daylight * 0.975f;
            lighting.ambientColor.w *= 0.18f + daylight * 0.82f;
        }
        return lighting;
    }

    static void ReadLight(
        const gbjson::Value* light,
        FXMMATRIX worldTransform,
        SceneLighting& lighting) {
        const gbjson::Value* enabled = light->Find("enabled");
        if (enabled && std::get_if<bool>(&enabled->data) && !std::get<bool>(enabled->data)) return;
        const gbjson::Value* typeValue = light->Find("lightType");
        const std::string_view type = typeValue ? typeValue->String() : std::string_view("point");
        if (type != "point" && type != "spot" && type != "directional") return;
        if (lighting.workspaceLightCount >= 8) {
            throw std::runtime_error("The project contains more than eight enabled Workspace lights.");
        }

        XMFLOAT3 position{};
        XMStoreFloat3(&position, XMVector3TransformCoord(XMVectorZero(), worldTransform));
        if (!std::isfinite(position.x) || !std::isfinite(position.y) || !std::isfinite(position.z)) return;
        const gbjson::Value* intensityValue = light->Find("intensity");
        const gbjson::Value* rangeValue = light->Find("range");
        const float intensity = static_cast<float>(std::clamp(
            intensityValue ? intensityValue->Number(1.0) : 1.0, 0.0, 20.0));
        const float range = static_cast<float>(std::clamp(
            rangeValue ? rangeValue->Number(16.0) : 16.0, 0.1, 200.0));
        const float cosine = std::cos(0.6283185307f);
        const float innerCosine = std::cos(0.408407045f);
        const gbjson::Value* colorValue = light->Find("color");
        const XMFLOAT4 color = ParseColor(
            colorValue ? colorValue->String() : std::string_view{},
            { 1.0f, 1.0f, 1.0f, 1.0f });
        XMFLOAT3 direction{};
        XMStoreFloat3(&direction, XMVector3Normalize(
            XMVector3TransformNormal(XMVectorSet(0.0f, 0.0f, -1.0f, 0.0f), worldTransform)));
        const UINT lightIndex = lighting.lightCount++;
        SceneLighting::Light& sceneLight = lighting.lights[lightIndex];
        sceneLight.positionRange = { position.x, position.y, position.z, range };
        sceneLight.colorIntensity = { color.x, color.y, color.z, intensity };
        sceneLight.directionType = {
            direction.x,
            direction.y,
            direction.z,
            type == "directional" ? 2.0f : (type == "spot" ? 1.0f : 0.0f)
        };
        sceneLight.parameters = {
            type == "spot" ? cosine : 0.0f,
            type == "spot" ? innerCosine : 0.0f,
            0.0f,
            0.0f
        };
        if (type != "directional" &&
            lighting.localShadowLightCount < kMaximumLocalShadowLights) {
            lighting.localShadowLightIndices[lighting.localShadowLightCount++] = lightIndex;
        }
        ++lighting.workspaceLightCount;
    }

    static void AppendEmissiveLights(
        const std::vector<ScenePart>& parts,
        SceneLighting& lighting) {
        const UINT maximumNeonLights = 8;
        UINT appended = 0;
        for (const ScenePart& part : parts) {
            if (appended >= maximumNeonLights ||
                lighting.lightCount >= lighting.lights.size()) break;
            const float maximumEmission = std::max(
                part.emissive.x, std::max(part.emissive.y, part.emissive.z));
            if (part.emissive.w <= 0.01f || maximumEmission <= 0.01f) continue;
            SceneLighting::Light& light = lighting.lights[lighting.lightCount++];
            const float range = std::clamp(
                std::max(part.size.x, std::max(part.size.y, part.size.z)) * 4.0f,
                4.0f, 48.0f);
            light.positionRange = {
                part.position.x, part.position.y, part.position.z, range
            };
            light.colorIntensity = {
                part.emissive.x, part.emissive.y, part.emissive.z,
                std::clamp(part.emissive.w * 2.0f, 0.0f, 20.0f)
            };
            light.directionType = { 0.0f, 0.0f, 0.0f, 0.0f };
            light.parameters = {};
            ++appended;
        }
    }

    static std::string DownloadStudioAsset(
        std::string_view assetUrl,
        std::string_view endpoint,
        std::string_view suffix,
        size_t maximumBytes) {
        if (!assetUrl.starts_with(endpoint) ||
            (!suffix.empty() && !assetUrl.ends_with(suffix))) {
            throw std::runtime_error("The native engine only downloads assets from the local Studio API.");
        }
        const std::string_view assetId = assetUrl.substr(
            endpoint.size(),
            assetUrl.size() - endpoint.size() - suffix.size());
        if (assetId.empty() || !std::all_of(assetId.begin(), assetId.end(), [](unsigned char character) {
                return character >= '0' && character <= '9';
            })) {
            throw std::runtime_error("The Studio asset URL has an invalid numeric ID.");
        }

        struct InternetHandle {
            HINTERNET value = nullptr;
            ~InternetHandle() { if (value) WinHttpCloseHandle(value); }
        };
        wchar_t host[256] = L"127.0.0.1";
        INTERNET_PORT port = 3001;
        DWORD requestFlags = 0;
        wchar_t apiUrl[2048]{};
        const DWORD apiUrlLength = GetEnvironmentVariableW(
            L"GREENBLOX_STUDIO_URL", apiUrl, static_cast<DWORD>(std::size(apiUrl)));
        if (apiUrlLength >= std::size(apiUrl)) {
            throw std::runtime_error("GREENBLOX_STUDIO_URL is too long.");
        }
        if (apiUrlLength > 0) {
            URL_COMPONENTS components{};
            components.dwStructSize = sizeof(components);
            components.dwSchemeLength = static_cast<DWORD>(-1);
            components.dwHostNameLength = static_cast<DWORD>(-1);
            components.dwUrlPathLength = static_cast<DWORD>(-1);
            if (!WinHttpCrackUrl(apiUrl, 0, 0, &components) ||
                (components.nScheme != INTERNET_SCHEME_HTTP &&
                 components.nScheme != INTERNET_SCHEME_HTTPS) ||
                components.dwHostNameLength == 0 ||
                components.dwHostNameLength >= std::size(host)) {
                throw std::runtime_error("GREENBLOX_STUDIO_URL must be an HTTP(S) origin.");
            }
            std::copy_n(components.lpszHostName, components.dwHostNameLength, host);
            host[components.dwHostNameLength] = L'\0';
            port = components.nPort;
            if (components.nScheme == INTERNET_SCHEME_HTTPS) requestFlags |= WINHTTP_FLAG_SECURE;
        } else {
            wchar_t portText[16]{};
            const DWORD portLength = GetEnvironmentVariableW(
                L"GREENBLOX_STUDIO_PORT", portText, static_cast<DWORD>(std::size(portText)));
            if (portLength > 0) {
                wchar_t* end = nullptr;
                const unsigned long configuredPort = std::wcstoul(portText, &end, 10);
                if (!end || *end != L'\0' || configuredPort == 0 || configuredPort > 65535) {
                    throw std::runtime_error("GREENBLOX_STUDIO_PORT must be a valid TCP port.");
                }
                port = static_cast<INTERNET_PORT>(configuredPort);
            }
        }
        InternetHandle session{ WinHttpOpen(
            L"GreenBloxNativeEngine/1.0",
            WINHTTP_ACCESS_TYPE_NO_PROXY,
            WINHTTP_NO_PROXY_NAME,
            WINHTTP_NO_PROXY_BYPASS,
            0) };
        if (!session.value) throw std::runtime_error("Could not initialize the Windows HTTP client.");
        WinHttpSetTimeouts(session.value, 3000, 3000, 5000, 5000);
        InternetHandle connection{ WinHttpConnect(
            session.value, host, port, 0) };
        if (!connection.value) {
            throw std::runtime_error("Could not connect to the GreenBlox Studio model API.");
        }
        std::wstring requestPath = L"/api/models/";
        if (endpoint == "/api/textures/") requestPath = L"/api/textures/";
        for (char character : assetId) requestPath.push_back(static_cast<wchar_t>(character));
        for (char character : suffix) requestPath.push_back(static_cast<wchar_t>(character));
        InternetHandle request{ WinHttpOpenRequest(
            connection.value,
            L"GET",
            requestPath.c_str(),
            nullptr,
            WINHTTP_NO_REFERER,
            WINHTTP_DEFAULT_ACCEPT_TYPES,
            requestFlags) };
        if (!request.value || !WinHttpSendRequest(
                request.value, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
                WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
            !WinHttpReceiveResponse(request.value, nullptr)) {
            throw std::runtime_error(
                "Could not download Studio asset '" + std::string(assetUrl) +
                "' (WinHTTP error " + std::to_string(GetLastError()) + ").");
        }
        DWORD status = 0;
        DWORD statusSize = sizeof(status);
        if (!WinHttpQueryHeaders(
                request.value,
                WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                WINHTTP_HEADER_NAME_BY_INDEX,
                &status,
                &statusSize,
                WINHTTP_NO_HEADER_INDEX)) {
            throw std::runtime_error(
                "Could not read the HTTP response status for Studio asset '" +
                std::string(assetUrl) + "'.");
        }
        if (status != HTTP_STATUS_OK) {
            throw std::runtime_error(
                "GreenBlox Studio returned HTTP " + std::to_string(status) +
                " for asset '" + std::string(assetUrl) + "'.");
        }

        std::string source;
        for (;;) {
            DWORD available = 0;
            if (!WinHttpQueryDataAvailable(request.value, &available)) {
                throw std::runtime_error("Could not read the downloaded model asset.");
            }
            if (available == 0) break;
            if (source.size() > maximumBytes || available > maximumBytes - source.size()) {
                throw std::runtime_error("The Studio asset exceeds its native import size limit.");
            }
            const size_t previousSize = source.size();
            source.resize(previousSize + available);
            DWORD bytesRead = 0;
            if (!WinHttpReadData(
                    request.value, source.data() + previousSize, available, &bytesRead)) {
                throw std::runtime_error("Could not read the downloaded model asset.");
            }
            source.resize(previousSize + bytesRead);
            if (bytesRead == 0) break;
        }
        if (source.empty()) throw std::runtime_error("The downloaded Studio asset is empty.");
        return source;
    }

    static GeometryData ReadObjModel(std::string_view modelUrl) {
        const std::string source = DownloadStudioAsset(
            modelUrl, "/api/models/", ".obj", kMaximumModelBytes);
        std::vector<XMFLOAT3> positions;
        std::vector<XMFLOAT2> textureCoordinates;
        GeometryData geometry;
        std::istringstream input(source);
        std::string line;
        size_t lineNumber = 0;
        while (std::getline(input, line)) {
            ++lineNumber;
            std::istringstream fields(line);
            std::string kind;
            fields >> kind;
            if (kind.empty() || kind[0] == '#') continue;
            if (kind == "v") {
                XMFLOAT3 position{};
                if (!(fields >> position.x >> position.y >> position.z) ||
                    !std::isfinite(position.x) || !std::isfinite(position.y) ||
                    !std::isfinite(position.z)) {
                    throw std::runtime_error("The OBJ model has an invalid vertex at line " +
                        std::to_string(lineNumber) + ".");
                }
                if (positions.size() >= kMaximumModelVertices) {
                    throw std::runtime_error("The OBJ model exceeds the 500,000 vertex import limit.");
                }
                positions.push_back(position);
            } else if (kind == "vt") {
                XMFLOAT2 uv{};
                if (!(fields >> uv.x >> uv.y) || !std::isfinite(uv.x) || !std::isfinite(uv.y)) {
                    throw std::runtime_error("The OBJ model has an invalid UV coordinate at line " +
                        std::to_string(lineNumber) + ".");
                }
                textureCoordinates.push_back(uv);
            } else if (kind == "f") {
                struct FaceVertex {
                    uint32_t position = 0;
                    uint32_t uv = 0;
                    bool hasUv = false;
                };
                std::vector<FaceVertex> face;
                std::string token;
                while (fields >> token) {
                    const size_t slash = token.find('/');
                    const size_t indexLength = slash == std::string::npos ? token.size() : slash;
                    const std::string_view indexText(token.data(), indexLength);
                    const auto parseIndex = [&](std::string_view text, size_t count) -> uint32_t {
                        long long index = 0;
                        try {
                            size_t parsed = 0;
                            index = std::stoll(std::string(text), &parsed);
                            if (parsed != text.size() || index == 0) throw std::invalid_argument("index");
                        } catch (const std::exception&) {
                            throw std::runtime_error("The OBJ model has an invalid face index at line " +
                                std::to_string(lineNumber) + ".");
                        }
                        const long long resolved = index > 0
                            ? index - 1
                            : static_cast<long long>(count) + index;
                        if (resolved < 0 || static_cast<size_t>(resolved) >= count) {
                            throw std::runtime_error("The OBJ model references a missing face attribute at line " +
                                std::to_string(lineNumber) + ".");
                        }
                        return static_cast<uint32_t>(resolved);
                    };
                    FaceVertex vertex;
                    vertex.position = parseIndex(indexText, positions.size());
                    if (slash != std::string::npos) {
                        const size_t uvBegin = slash + 1;
                        const size_t uvEnd = token.find('/', uvBegin);
                        if (uvEnd != uvBegin) {
                            const std::string_view uvText(
                                token.data() + uvBegin,
                                (uvEnd == std::string::npos ? token.size() : uvEnd) - uvBegin);
                            vertex.uv = parseIndex(uvText, textureCoordinates.size());
                            vertex.hasUv = true;
                        }
                    }
                    face.push_back(vertex);
                }
                if (face.size() < 3) {
                    throw std::runtime_error("The OBJ model has a face with fewer than three vertices.");
                }
                if (geometry.vertices.size() + (face.size() - 2) * 3 > kMaximumModelVertices) {
                    throw std::runtime_error("The OBJ model exceeds the 500,000 generated vertex import limit.");
                }
                for (size_t corner = 1; corner + 1 < face.size(); ++corner) {
                    AddTriangle(
                        geometry,
                        positions[face[0].position],
                        positions[face[corner].position],
                        positions[face[corner + 1].position]);
                    if (face[0].hasUv && face[corner].hasUv && face[corner + 1].hasUv) {
                        const size_t firstVertex = geometry.vertices.size() - 3;
                        geometry.vertices[firstVertex].uv = textureCoordinates[face[0].uv];
                        geometry.vertices[firstVertex + 1].uv = textureCoordinates[face[corner].uv];
                        geometry.vertices[firstVertex + 2].uv = textureCoordinates[face[corner + 1].uv];
                    }
                }
            }
        }
        if (positions.empty() || geometry.indices.empty()) {
            throw std::runtime_error("The OBJ model contains no supported triangle geometry.");
        }

        XMFLOAT3 minimum = positions.front();
        XMFLOAT3 maximum = positions.front();
        for (const XMFLOAT3& position : positions) {
            minimum.x = std::min(minimum.x, position.x);
            minimum.y = std::min(minimum.y, position.y);
            minimum.z = std::min(minimum.z, position.z);
            maximum.x = std::max(maximum.x, position.x);
            maximum.y = std::max(maximum.y, position.y);
            maximum.z = std::max(maximum.z, position.z);
        }
        const XMFLOAT3 center{
            (minimum.x + maximum.x) * 0.5f,
            (minimum.y + maximum.y) * 0.5f,
            (minimum.z + maximum.z) * 0.5f
        };
        const XMFLOAT3 size{
            std::max(maximum.x - minimum.x, 0.0001f),
            std::max(maximum.y - minimum.y, 0.0001f),
            std::max(maximum.z - minimum.z, 0.0001f)
        };
        for (Vertex& vertex : geometry.vertices) {
            vertex.position.x = (vertex.position.x - center.x) / size.x;
            vertex.position.y = (vertex.position.y - center.y) / size.y;
            vertex.position.z = (vertex.position.z - center.z) / size.z;
        }
        for (size_t index = 0; index < geometry.vertices.size(); index += 3) {
            const XMVECTOR a = XMLoadFloat3(&geometry.vertices[index].position);
            const XMVECTOR b = XMLoadFloat3(&geometry.vertices[index + 1].position);
            const XMVECTOR c = XMLoadFloat3(&geometry.vertices[index + 2].position);
            const XMVECTOR normal = XMVector3Normalize(XMVector3Cross(b - a, c - a));
            for (size_t corner = 0; corner < 3; ++corner) {
                XMStoreFloat3(&geometry.vertices[index + corner].normal, normal);
            }
        }
        for (Vertex& vertex : geometry.vertices) vertex.uv.y = 1.0f - vertex.uv.y;
        return geometry;
    }

    static GeometryData ReadStlModel(std::string_view modelUrl) {
        const std::string source = DownloadStudioAsset(
            modelUrl, "/api/models/", ".stl", gbglb::kMaxFileBytes);
        const gbglb::Mesh parsed = gbstl::ParseStl(source);
        GeometryData geometry;
        geometry.vertices.reserve(parsed.vertices.size());
        for (const gbglb::Vertex& sourceVertex : parsed.vertices) {
            Vertex vertex{};
            vertex.position = {
                sourceVertex.position[0], sourceVertex.position[1], sourceVertex.position[2]
            };
            vertex.normal = {
                sourceVertex.normal[0], sourceVertex.normal[1], sourceVertex.normal[2]
            };
            geometry.vertices.push_back(vertex);
        }
        geometry.indices = parsed.indices;

        XMFLOAT3 minimum = geometry.vertices.front().position;
        XMFLOAT3 maximum = minimum;
        for (const Vertex& vertex : geometry.vertices) {
            minimum.x = std::min(minimum.x, vertex.position.x);
            minimum.y = std::min(minimum.y, vertex.position.y);
            minimum.z = std::min(minimum.z, vertex.position.z);
            maximum.x = std::max(maximum.x, vertex.position.x);
            maximum.y = std::max(maximum.y, vertex.position.y);
            maximum.z = std::max(maximum.z, vertex.position.z);
        }
        const double center[3] = {
            (static_cast<double>(minimum.x) + maximum.x) * 0.5,
            (static_cast<double>(minimum.y) + maximum.y) * 0.5,
            (static_cast<double>(minimum.z) + maximum.z) * 0.5
        };
        const double size[3] = {
            std::max(static_cast<double>(maximum.x) - minimum.x, 0.0001),
            std::max(static_cast<double>(maximum.y) - minimum.y, 0.0001),
            std::max(static_cast<double>(maximum.z) - minimum.z, 0.0001)
        };
        for (Vertex& vertex : geometry.vertices) {
            vertex.position.x = static_cast<float>((vertex.position.x - center[0]) / size[0]);
            vertex.position.y = static_cast<float>((vertex.position.y - center[1]) / size[1]);
            vertex.position.z = static_cast<float>((vertex.position.z - center[2]) / size[2]);
            double normal[3] = {
                static_cast<double>(vertex.normal.x) * size[0],
                static_cast<double>(vertex.normal.y) * size[1],
                static_cast<double>(vertex.normal.z) * size[2]
            };
            const double length = std::sqrt(
                normal[0] * normal[0] + normal[1] * normal[1] + normal[2] * normal[2]);
            if (std::isfinite(length) && length > 1e-12) {
                vertex.normal = {
                    static_cast<float>(normal[0] / length),
                    static_cast<float>(normal[1] / length),
                    static_cast<float>(normal[2] / length)
                };
            }
        }
        return geometry;
    }

    static GeometryData ReadPlyModel(std::string_view modelUrl) {
        const std::string source = DownloadStudioAsset(
            modelUrl, "/api/models/", ".ply", gbglb::kMaxFileBytes);
        const gbglb::Mesh parsed = gbply::ParsePly(source);
        GeometryData geometry;
        geometry.vertices.reserve(parsed.vertices.size());
        for (const gbglb::Vertex& sourceVertex : parsed.vertices) {
            Vertex vertex{};
            vertex.position = {
                sourceVertex.position[0], sourceVertex.position[1], sourceVertex.position[2]
            };
            vertex.normal = {
                sourceVertex.normal[0], sourceVertex.normal[1], sourceVertex.normal[2]
            };
            vertex.color = {
                sourceVertex.color[0], sourceVertex.color[1],
                sourceVertex.color[2], sourceVertex.color[3]
            };
            vertex.uv = { sourceVertex.texCoord[0], sourceVertex.texCoord[1] };
            geometry.vertices.push_back(vertex);
        }
        geometry.indices = parsed.indices;

        XMFLOAT3 minimum = geometry.vertices.front().position;
        XMFLOAT3 maximum = minimum;
        for (const Vertex& vertex : geometry.vertices) {
            minimum.x = std::min(minimum.x, vertex.position.x);
            minimum.y = std::min(minimum.y, vertex.position.y);
            minimum.z = std::min(minimum.z, vertex.position.z);
            maximum.x = std::max(maximum.x, vertex.position.x);
            maximum.y = std::max(maximum.y, vertex.position.y);
            maximum.z = std::max(maximum.z, vertex.position.z);
        }
        const double center[3] = {
            (static_cast<double>(minimum.x) + maximum.x) * 0.5,
            (static_cast<double>(minimum.y) + maximum.y) * 0.5,
            (static_cast<double>(minimum.z) + maximum.z) * 0.5
        };
        const double size[3] = {
            std::max(static_cast<double>(maximum.x) - minimum.x, 0.0001),
            std::max(static_cast<double>(maximum.y) - minimum.y, 0.0001),
            std::max(static_cast<double>(maximum.z) - minimum.z, 0.0001)
        };
        for (Vertex& vertex : geometry.vertices) {
            vertex.position.x = static_cast<float>((vertex.position.x - center[0]) / size[0]);
            vertex.position.y = static_cast<float>((vertex.position.y - center[1]) / size[1]);
            vertex.position.z = static_cast<float>((vertex.position.z - center[2]) / size[2]);
            double normal[3] = {
                static_cast<double>(vertex.normal.x) * size[0],
                static_cast<double>(vertex.normal.y) * size[1],
                static_cast<double>(vertex.normal.z) * size[2]
            };
            const double length = std::sqrt(
                normal[0] * normal[0] + normal[1] * normal[1] + normal[2] * normal[2]);
            if (std::isfinite(length) && length > 1e-12) {
                vertex.normal = {
                    static_cast<float>(normal[0] / length),
                    static_cast<float>(normal[1] / length),
                    static_cast<float>(normal[2] / length)
                };
            } else {
                vertex.normal = { 0.0f, 1.0f, 0.0f };
            }
        }
        return geometry;
    }

    static GeometryData ReadGlbModel(
        std::string_view modelUrl, bool standaloneGltf = false) {
        const std::string source = DownloadStudioAsset(
            modelUrl, "/api/models/", standaloneGltf ? ".gltf" : ".glb",
            gbglb::kMaxFileBytes);
        gbglb::Mesh parsed;
        if (standaloneGltf) {
            parsed = gbglb::ParseGltf(source);
        } else {
            const std::vector<uint8_t> bytes(source.begin(), source.end());
            parsed = gbglb::ParseGlb(bytes);
        }
        for (const std::string& warning : parsed.warnings) {
            WriteNativeErrorLog(
                std::string("glTF import warning for '") + std::string(modelUrl) +
                "': " + warning);
        }
        GeometryData geometry;
        geometry.hasAuthoredCollision = !parsed.collisionBoxes.empty();
        geometry.vertices.reserve(parsed.vertices.size());
        for (const gbglb::Vertex& sourceVertex : parsed.vertices) {
            Vertex vertex{};
            vertex.position = {
                sourceVertex.position[0], sourceVertex.position[1], sourceVertex.position[2]
            };
            vertex.normal = {
                sourceVertex.normal[0], sourceVertex.normal[1], sourceVertex.normal[2]
            };
            vertex.color = {
                sourceVertex.color[0], sourceVertex.color[1],
                sourceVertex.color[2], sourceVertex.color[3]
            };
            vertex.uv = { sourceVertex.texCoord[0], sourceVertex.texCoord[1] };
            geometry.vertices.push_back(vertex);
        }
        geometry.indices = parsed.indices;
        geometry.collisionBoxes = parsed.collisionBoxes;
        std::unordered_set<size_t> materialImageBindings;
        for (const gbglb::MaterialSection& section : parsed.materialSections) {
            materialImageBindings.insert(section.baseColorImageIndex);
        }
        const bool hasMultipleMaterialBindings = materialImageBindings.size() > 1;
        if (!hasMultipleMaterialBindings && !parsed.baseColorImage.empty()) {
            geometry.embeddedBaseColorImage = parsed.baseColorImage;
            geometry.embeddedBaseColorTextureKey =
                std::string(standaloneGltf ? "embedded-gltf://" : "embedded-glb://") +
                std::string(modelUrl);
        }

        XMFLOAT3 minimum{};
        XMFLOAT3 maximum{};
        bool hasBounds = false;
        if (!geometry.vertices.empty()) {
            minimum = geometry.vertices.front().position;
            maximum = minimum;
            hasBounds = true;
            for (const Vertex& vertex : geometry.vertices) {
                minimum.x = std::min(minimum.x, vertex.position.x);
                minimum.y = std::min(minimum.y, vertex.position.y);
                minimum.z = std::min(minimum.z, vertex.position.z);
                maximum.x = std::max(maximum.x, vertex.position.x);
                maximum.y = std::max(maximum.y, vertex.position.y);
                maximum.z = std::max(maximum.z, vertex.position.z);
            }
        } else if (!geometry.collisionBoxes.empty()) {
            const gbglb::CollisionBox& firstBox = geometry.collisionBoxes.front();
            minimum = { firstBox.minimum[0], firstBox.minimum[1], firstBox.minimum[2] };
            maximum = { firstBox.maximum[0], firstBox.maximum[1], firstBox.maximum[2] };
            hasBounds = true;
            for (const gbglb::CollisionBox& box : geometry.collisionBoxes) {
                minimum.x = std::min(minimum.x, box.minimum[0]);
                minimum.y = std::min(minimum.y, box.minimum[1]);
                minimum.z = std::min(minimum.z, box.minimum[2]);
                maximum.x = std::max(maximum.x, box.maximum[0]);
                maximum.y = std::max(maximum.y, box.maximum[1]);
                maximum.z = std::max(maximum.z, box.maximum[2]);
            }
        }
        if (!hasBounds) return geometry;
        const double center[3] = {
            (static_cast<double>(minimum.x) + maximum.x) * 0.5,
            (static_cast<double>(minimum.y) + maximum.y) * 0.5,
            (static_cast<double>(minimum.z) + maximum.z) * 0.5
        };
        const double size[3] = {
            std::max(static_cast<double>(maximum.x) - minimum.x, 0.0001),
            std::max(static_cast<double>(maximum.y) - minimum.y, 0.0001),
            std::max(static_cast<double>(maximum.z) - minimum.z, 0.0001)
        };
        for (Vertex& vertex : geometry.vertices) {
            vertex.position.x = static_cast<float>((vertex.position.x - center[0]) / size[0]);
            vertex.position.y = static_cast<float>((vertex.position.y - center[1]) / size[1]);
            vertex.position.z = static_cast<float>((vertex.position.z - center[2]) / size[2]);
            double normal[3] = {
                static_cast<double>(vertex.normal.x) * size[0],
                static_cast<double>(vertex.normal.y) * size[1],
                static_cast<double>(vertex.normal.z) * size[2]
            };
            const double length = std::sqrt(
                normal[0] * normal[0] + normal[1] * normal[1] + normal[2] * normal[2]);
            if (std::isfinite(length) && length > 1e-12) {
                vertex.normal = {
                    static_cast<float>(normal[0] / length),
                    static_cast<float>(normal[1] / length),
                    static_cast<float>(normal[2] / length)
                };
            } else {
                vertex.normal = { 0.0f, 1.0f, 0.0f };
            }
        }
        for (gbglb::CollisionBox& box : geometry.collisionBoxes) {
            for (size_t axis = 0; axis < 3; ++axis) {
                const double normalizedMinimum =
                    (box.minimum[axis] - center[axis]) / size[axis];
                const double normalizedMaximum =
                    (box.maximum[axis] - center[axis]) / size[axis];
                if (!std::isfinite(normalizedMinimum) || !std::isfinite(normalizedMaximum) ||
                    std::abs(normalizedMinimum) > std::numeric_limits<float>::max() ||
                    std::abs(normalizedMaximum) > std::numeric_limits<float>::max()) {
                    throw std::runtime_error(
                        "A GLB compound collision node exceeds the normalized model bounds.");
                }
                box.minimum[axis] = static_cast<float>(normalizedMinimum);
                box.maximum[axis] = static_cast<float>(normalizedMaximum);
            }
        }
        if (hasMultipleMaterialBindings) {
            const std::string embeddedPrefix =
                std::string(standaloneGltf ? "embedded-gltf://" : "embedded-glb://") +
                std::string(modelUrl) + "#image-";
            std::unordered_map<size_t, std::string> textureKeys;
            for (const gbglb::MaterialSection& sourceSection : parsed.materialSections) {
                GeometryMaterialSection section;
                const size_t imageIndex = sourceSection.baseColorImageIndex;
                if (imageIndex != std::numeric_limits<size_t>::max()) {
                    if (imageIndex >= parsed.materialImages.size()) {
                        throw std::runtime_error(
                            "A GLB material section references an invalid embedded image.");
                    }
                    auto [key, inserted] = textureKeys.try_emplace(
                        imageIndex, embeddedPrefix + std::to_string(imageIndex));
                    section.baseColorTextureKey = key->second;
                    if (inserted) {
                        geometry.embeddedBaseColorTextures.push_back({
                            key->second, parsed.materialImages[imageIndex].bytes
                        });
                    }
                }
                if (sourceSection.firstVertex > geometry.vertices.size() ||
                    sourceSection.vertexCount >
                        geometry.vertices.size() - sourceSection.firstVertex ||
                    sourceSection.firstIndex > geometry.indices.size() ||
                    sourceSection.indexCount >
                        geometry.indices.size() - sourceSection.firstIndex) {
                    throw std::runtime_error(
                        "A GLB material section exceeds its imported geometry bounds.");
                }
                section.vertices.assign(
                    geometry.vertices.begin() + sourceSection.firstVertex,
                    geometry.vertices.begin() + sourceSection.firstVertex +
                        sourceSection.vertexCount);
                section.indices.reserve(sourceSection.indexCount);
                for (size_t index = sourceSection.firstIndex;
                     index < sourceSection.firstIndex + sourceSection.indexCount; ++index) {
                    const uint32_t vertexIndex = geometry.indices[index];
                    if (vertexIndex < sourceSection.firstVertex ||
                        vertexIndex >= sourceSection.firstVertex + sourceSection.vertexCount) {
                        throw std::runtime_error(
                            "A GLB material section references a vertex outside its primitive.");
                    }
                    section.indices.push_back(static_cast<uint32_t>(
                        vertexIndex - sourceSection.firstVertex));
                }
                geometry.materialSections.push_back(std::move(section));
            }
        }
        return geometry;
    }

    static GeometryData ReadAvatarEquipmentModel(
        const gbavatar::EquipmentItem& item) {
        if (!item.modelBytes || item.modelBytes->empty()) {
            throw std::runtime_error("the catalog item has no model data");
        }
        gbglb::Mesh parsed;
        if (item.modelFormat == "glb") {
            parsed = gbglb::ParseGlb(*item.modelBytes);
        } else if (item.modelFormat == "gltf") {
            const std::string source(
                reinterpret_cast<const char*>(item.modelBytes->data()),
                item.modelBytes->size());
            parsed = gbglb::ParseGltf(source);
        } else {
            throw std::runtime_error("the catalog model format is unsupported");
        }
        if (parsed.vertices.empty() || parsed.indices.empty()) {
            throw std::runtime_error("the catalog model contains no renderable geometry");
        }

        std::unordered_set<size_t> materialImages;
        for (const gbglb::MaterialSection& section : parsed.materialSections) {
            materialImages.insert(section.baseColorImageIndex);
        }
        const bool hasMultipleMaterialBindings = materialImages.size() > 1;

        GeometryData geometry;
        geometry.vertices.reserve(parsed.vertices.size());
        XMFLOAT3 minimum{
            parsed.vertices.front().position[0],
            parsed.vertices.front().position[1],
            parsed.vertices.front().position[2]
        };
        XMFLOAT3 maximum = minimum;
        for (const gbglb::Vertex& source : parsed.vertices) {
            Vertex vertex{};
            vertex.position = { source.position[0], source.position[1], source.position[2] };
            vertex.normal = { source.normal[0], source.normal[1], source.normal[2] };
            vertex.color = { source.color[0], source.color[1], source.color[2], source.color[3] };
            vertex.uv = { source.texCoord[0], source.texCoord[1] };
            minimum.x = std::min(minimum.x, vertex.position.x);
            minimum.y = std::min(minimum.y, vertex.position.y);
            minimum.z = std::min(minimum.z, vertex.position.z);
            maximum.x = std::max(maximum.x, vertex.position.x);
            maximum.y = std::max(maximum.y, vertex.position.y);
            maximum.z = std::max(maximum.z, vertex.position.z);
            geometry.vertices.push_back(vertex);
        }
        const XMFLOAT3 center{
            (minimum.x + maximum.x) * 0.5f,
            (minimum.y + maximum.y) * 0.5f,
            (minimum.z + maximum.z) * 0.5f
        };
        const float maxDimension = std::max({
            maximum.x - minimum.x,
            maximum.y - minimum.y,
            maximum.z - minimum.z
        });
        if (!std::isfinite(maxDimension) || maxDimension <= 0.000001f) {
            throw std::runtime_error("the catalog model has invalid or zero-sized bounds");
        }
        const float normalizationScale = 0.306f / maxDimension;
        for (Vertex& vertex : geometry.vertices) {
            vertex.position = {
                (vertex.position.x - center.x) * normalizationScale,
                (vertex.position.y - center.y) * normalizationScale,
                (vertex.position.z - center.z) * normalizationScale
            };
            const float normalLengthSquared =
                vertex.normal.x * vertex.normal.x +
                vertex.normal.y * vertex.normal.y +
                vertex.normal.z * vertex.normal.z;
            if (!std::isfinite(normalLengthSquared) || normalLengthSquared <= 1e-12f) {
                vertex.normal = { 0.0f, 1.0f, 0.0f };
            } else {
                const float inverseLength = 1.0f / std::sqrt(normalLengthSquared);
                vertex.normal = {
                    vertex.normal.x * inverseLength,
                    vertex.normal.y * inverseLength,
                    vertex.normal.z * inverseLength
                };
            }
        }
        geometry.indices = parsed.indices;
        if (!hasMultipleMaterialBindings && !materialImages.empty() &&
            *materialImages.begin() != std::numeric_limits<size_t>::max()) {
            const size_t imageIndex = *materialImages.begin();
            if (imageIndex >= parsed.materialImages.size()) {
                throw std::runtime_error(
                    "the catalog model references a missing embedded material texture");
            }
            geometry.embeddedBaseColorImage =
                std::move(parsed.materialImages[imageIndex].bytes);
            geometry.embeddedBaseColorTextureKey =
                "embedded-glb://avatar-item-" + std::to_string(item.id);
        }
        if (hasMultipleMaterialBindings) {
            const std::string embeddedPrefix =
                "embedded-glb://avatar-item-" + std::to_string(item.id) + "#image-";
            std::unordered_map<size_t, std::string> textureKeys;
            for (const gbglb::MaterialSection& sourceSection : parsed.materialSections) {
                GeometryMaterialSection section;
                const size_t imageIndex = sourceSection.baseColorImageIndex;
                if (imageIndex != std::numeric_limits<size_t>::max()) {
                    if (imageIndex >= parsed.materialImages.size()) {
                        throw std::runtime_error(
                            "the catalog model references a missing embedded material texture");
                    }
                    auto [key, inserted] = textureKeys.try_emplace(
                        imageIndex, embeddedPrefix + std::to_string(imageIndex));
                    section.baseColorTextureKey = key->second;
                    if (inserted) {
                        geometry.embeddedBaseColorTextures.push_back({
                            key->second, parsed.materialImages[imageIndex].bytes
                        });
                    }
                }
                if (sourceSection.firstVertex > geometry.vertices.size() ||
                    sourceSection.vertexCount >
                        geometry.vertices.size() - sourceSection.firstVertex ||
                    sourceSection.firstIndex > geometry.indices.size() ||
                    sourceSection.indexCount >
                        geometry.indices.size() - sourceSection.firstIndex) {
                    throw std::runtime_error(
                        "the catalog material section exceeds its model geometry bounds");
                }
                section.vertices.assign(
                    geometry.vertices.begin() + sourceSection.firstVertex,
                    geometry.vertices.begin() + sourceSection.firstVertex +
                        sourceSection.vertexCount);
                section.indices.reserve(sourceSection.indexCount);
                for (size_t index = sourceSection.firstIndex;
                     index < sourceSection.firstIndex + sourceSection.indexCount; ++index) {
                    const uint32_t vertexIndex = geometry.indices[index];
                    if (vertexIndex < sourceSection.firstVertex ||
                        vertexIndex >= sourceSection.firstVertex + sourceSection.vertexCount) {
                        throw std::runtime_error(
                            "the catalog material section references a vertex outside its primitive");
                    }
                    section.indices.push_back(static_cast<uint32_t>(
                        vertexIndex - sourceSection.firstVertex));
                }
                geometry.materialSections.push_back(std::move(section));
            }
        }
        return geometry;
    }

    static GeometryData ReadCustomModel(std::string_view modelUrl) {
        GeometryData geometry;
        if (modelUrl.ends_with(".obj")) geometry = ReadObjModel(modelUrl);
        else if (modelUrl.ends_with(".glb")) geometry = ReadGlbModel(modelUrl);
        else if (modelUrl.ends_with(".gltf")) geometry = ReadGlbModel(modelUrl, true);
        else if (modelUrl.ends_with(".stl")) geometry = ReadStlModel(modelUrl);
        else if (modelUrl.ends_with(".ply")) geometry = ReadPlyModel(modelUrl);
        else {
            throw std::runtime_error(
                "The native engine supports imported OBJ, glTF, GLB, STL, and PLY model assets only.");
        }
        if (geometry.collisionBoxes.empty()) {
            std::vector<gbcollision::Vec3> positions;
            positions.reserve(geometry.vertices.size());
            for (const Vertex& vertex : geometry.vertices) {
                positions.push_back({
                    vertex.position.x, vertex.position.y, vertex.position.z
                });
            }
            geometry.collisionBoxes = gbcollision::BuildModelCollisionBoxes(
                positions, geometry.indices);
        }
        return geometry;
    }

    bool CreateTextureFromStudioUrl(
        std::string_view textureUrl,
        ComPtr<ID3D11ShaderResourceView>& textureView,
        bool srgb = true) {
        const std::string cacheKey = std::string(textureUrl) + (srgb ? "\ncolor" : "\nlinear");
        if (const auto cached = textureCache_.find(cacheKey); cached != textureCache_.end()) {
            textureView = cached->second;
            return true;
        }
        if (failedTextureCache_.contains(cacheKey)) return true;

        const auto skipTexture = [&](
            const char* stage,
            HRESULT error,
            UINT width = 0,
            UINT height = 0,
            std::string_view detail = {}) {
            failedTextureCache_.insert(cacheKey);
            ++textureWarningCount_;
            std::ostringstream message;
            message << "[GreenBlox texture] Skipped " << textureUrl << " at " << stage
                    << " (HRESULT 0x" << std::hex << std::uppercase
                    << static_cast<unsigned long>(error) << std::dec << ")";
            if (width || height) message << " (" << width << "x" << height << ")";
            if (!detail.empty()) message << ": " << detail;
            message << '\n';
            const std::string line = message.str();
            OutputDebugStringA(line.c_str());
            WriteNativeErrorLog(line);
            textureView.Reset();
            return true;
        };

        std::string bytes;
        const char* imageDataStage = "image data";
        try {
            if (textureUrl.starts_with("embedded-glb://") ||
                textureUrl.starts_with("embedded-gltf://")) {
                const auto embedded = embeddedTextureImages_.find(std::string(textureUrl));
                if (embedded == embeddedTextureImages_.end()) {
                    throw std::runtime_error("Embedded GLB image data is unavailable");
                }
                if (embedded->second.empty() || embedded->second.size() > kMaximumTextureBytes) {
                    throw std::runtime_error("Embedded GLB image is empty or exceeds the size limit");
                }
                bytes.assign(
                    reinterpret_cast<const char*>(embedded->second.data()),
                    embedded->second.size());
            } else {
                bytes = DownloadStudioAsset(
                    textureUrl, "/api/textures/", "", kMaximumTextureBytes);
            }
        } catch (const std::exception& error) {
            return skipTexture(imageDataStage, E_FAIL, 0, 0, error.what());
        }
        ComPtr<IWICImagingFactory> factory;
        HRESULT result = CoCreateInstance(
            CLSID_WICImagingFactory,
            nullptr,
            CLSCTX_INPROC_SERVER,
            IID_PPV_ARGS(factory.GetAddressOf()));
        if (FAILED(result)) {
            return skipTexture("WIC factory", result);
        }
        ComPtr<IWICStream> stream;
        result = factory->CreateStream(stream.GetAddressOf());
        if (FAILED(result)) {
            return skipTexture("stream creation", result);
        }
        result = stream->InitializeFromMemory(
            reinterpret_cast<BYTE*>(bytes.data()), static_cast<DWORD>(bytes.size()));
        if (FAILED(result)) {
            return skipTexture("stream initialization", result);
        }
        ComPtr<IWICBitmapDecoder> decoder;
        result = factory->CreateDecoderFromStream(
            stream.Get(), nullptr, WICDecodeMetadataCacheOnLoad, decoder.GetAddressOf());
        if (FAILED(result)) {
            return skipTexture("image format detection", result);
        }
        ComPtr<IWICBitmapFrameDecode> frame;
        result = decoder->GetFrame(0, frame.GetAddressOf());
        if (FAILED(result)) {
            return skipTexture("frame decoding", result);
        }
        UINT width = 0;
        UINT height = 0;
        result = frame->GetSize(&width, &height);
        if (FAILED(result) || width == 0 || height == 0) {
            return skipTexture("dimension read", FAILED(result) ? result : E_INVALIDARG, width, height);
        }
        const double scale = std::min({
            1.0,
            static_cast<double>(kMaximumTextureDimension) / width,
            static_cast<double>(kMaximumTextureDimension) / height,
            std::sqrt(static_cast<double>(kMaximumTexturePixels) /
                (static_cast<double>(width) * height))
        });
        const UINT decodedWidth = std::max(1U, static_cast<UINT>(std::floor(width * scale)));
        const UINT decodedHeight = std::max(1U, static_cast<UINT>(std::floor(height * scale)));
        IWICBitmapSource* bitmapSource = frame.Get();
        ComPtr<IWICBitmapScaler> scaler;
        if (decodedWidth != width || decodedHeight != height) {
            result = factory->CreateBitmapScaler(scaler.GetAddressOf());
            if (FAILED(result)) return skipTexture("scaler creation", result, width, height);
            result = scaler->Initialize(
                frame.Get(), decodedWidth, decodedHeight, WICBitmapInterpolationModeFant);
            if (FAILED(result)) return skipTexture("image downscaling", result, width, height);
            bitmapSource = scaler.Get();
        }
        ComPtr<IWICFormatConverter> converter;
        result = factory->CreateFormatConverter(converter.GetAddressOf());
        if (FAILED(result)) {
            return skipTexture("pixel converter creation", result, width, height);
        }
        result = converter->Initialize(
            bitmapSource,
            GUID_WICPixelFormat32bppRGBA,
            WICBitmapDitherTypeNone,
            nullptr,
            0.0,
            WICBitmapPaletteTypeCustom);
        if (FAILED(result)) {
            return skipTexture("RGBA conversion", result, width, height);
        }
        const UINT stride = decodedWidth * 4;
        std::vector<BYTE> pixels(static_cast<size_t>(stride) * decodedHeight);
        result = converter->CopyPixels(
            nullptr, stride, static_cast<UINT>(pixels.size()), pixels.data());
        if (FAILED(result)) {
            return skipTexture("pixel decoding", result, width, height);
        }

        D3D11_TEXTURE2D_DESC description{};
        description.Width = decodedWidth;
        description.Height = decodedHeight;
        description.MipLevels = 1;
        description.ArraySize = 1;
        description.Format = srgb
            ? DXGI_FORMAT_R8G8B8A8_UNORM_SRGB
            : DXGI_FORMAT_R8G8B8A8_UNORM;
        description.SampleDesc.Count = 1;
        description.Usage = D3D11_USAGE_IMMUTABLE;
        description.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        D3D11_SUBRESOURCE_DATA data{};
        data.pSysMem = pixels.data();
        data.SysMemPitch = stride;

        UINT formatSupport = 0;
        const bool canGenerateMipmaps =
            SUCCEEDED(device_->CheckFormatSupport(description.Format, &formatSupport)) &&
            (formatSupport & D3D11_FORMAT_SUPPORT_MIP_AUTOGEN) != 0 &&
            (formatSupport & D3D11_FORMAT_SUPPORT_RENDER_TARGET) != 0 &&
            (formatSupport & D3D11_FORMAT_SUPPORT_SHADER_SAMPLE) != 0;
        bool generateMipmaps = canGenerateMipmaps;
        if (generateMipmaps) {
            description.MipLevels = 0;
            description.Usage = D3D11_USAGE_DEFAULT;
            description.BindFlags |= D3D11_BIND_RENDER_TARGET;
            description.MiscFlags = D3D11_RESOURCE_MISC_GENERATE_MIPS;
        }
        ComPtr<ID3D11Texture2D> texture;
        result = device_->CreateTexture2D(
            &description, generateMipmaps ? nullptr : &data, texture.GetAddressOf());
        if (FAILED(result) && generateMipmaps) {
            texture.Reset();
            description.MipLevels = 1;
            description.Usage = D3D11_USAGE_IMMUTABLE;
            description.BindFlags = D3D11_BIND_SHADER_RESOURCE;
            description.MiscFlags = 0;
            generateMipmaps = false;
            result = device_->CreateTexture2D(&description, &data, texture.GetAddressOf());
        }
        if (FAILED(result)) {
            return skipTexture("Direct3D upload", result, decodedWidth, decodedHeight);
        }
        if (generateMipmaps) {
            context_->UpdateSubresource(
                texture.Get(), 0, nullptr, pixels.data(), stride, 0);
        }
        result = device_->CreateShaderResourceView(
            texture.Get(), nullptr, textureView.GetAddressOf());
        if (FAILED(result)) {
            return skipTexture("shader resource view creation", result, decodedWidth, decodedHeight);
        }
        if (generateMipmaps) context_->GenerateMips(textureView.Get());
        textureCache_.emplace(cacheKey, textureView);
        return true;
    }

    static void ReadVector(const gbjson::Value* value, XMFLOAT3& result, const XMFLOAT3& fallback) {
        result = fallback;
        if (!value) return;
        if (const gbjson::Value* x = value->Find("x")) result.x = static_cast<float>(x->Number(result.x));
        if (const gbjson::Value* y = value->Find("y")) result.y = static_cast<float>(y->Number(result.y));
        if (const gbjson::Value* z = value->Find("z")) result.z = static_cast<float>(z->Number(result.z));
    }

    static TerrainData ReadTerrainData(const gbjson::Value* value) {
        const gbjson::Value* resolutionValue = value ? value->Find("resolution") : nullptr;
        const double resolutionNumber = resolutionValue ? resolutionValue->Number(-1.0) : -1.0;
        if (resolutionNumber < 2.0 || resolutionNumber > static_cast<double>(kMaximumTerrainResolution) ||
            std::floor(resolutionNumber) != resolutionNumber) {
            throw std::runtime_error("Terrain is missing a valid resolution (2-257).");
        }

        const uint32_t resolution = static_cast<uint32_t>(resolutionNumber);
        const size_t sampleCount = static_cast<size_t>(resolution) * resolution;
        const gbjson::Value* heightsValue = value->Find("heights");
        const gbjson::Value* colorsValue = value->Find("colors");
        const auto* heights = heightsValue ? std::get_if<gbjson::Value::Array>(&heightsValue->data) : nullptr;
        const auto* colors = colorsValue ? std::get_if<gbjson::Value::Array>(&colorsValue->data) : nullptr;
        if (!heights || heights->size() != sampleCount ||
            !colors || colors->size() != sampleCount * 3) {
            throw std::runtime_error("Terrain height or color sample counts do not match its resolution.");
        }

        TerrainData terrain;
        terrain.resolution = resolution;
        terrain.heights.reserve(sampleCount);
        terrain.colors.reserve(sampleCount);
        for (const gbjson::Value& height : *heights) {
            const auto* number = std::get_if<double>(&height.data);
            if (!number || !std::isfinite(*number) ||
                std::abs(*number) > static_cast<double>(std::numeric_limits<float>::max())) {
                throw std::runtime_error("Terrain contains a non-numeric height sample.");
            }
            terrain.heights.push_back(static_cast<float>(*number));
        }
        for (size_t sample = 0; sample < sampleCount; ++sample) {
            XMFLOAT3 color{};
            float* channels[] = { &color.x, &color.y, &color.z };
            for (size_t channel = 0; channel < 3; ++channel) {
                const auto* number = std::get_if<double>(&(*colors)[sample * 3 + channel].data);
                if (!number || !std::isfinite(*number)) {
                    throw std::runtime_error("Terrain contains a non-numeric color sample.");
                }
                *channels[channel] = std::clamp(static_cast<float>(*number), 0.0f, 1.0f);
            }
            terrain.colors.push_back(color);
        }
        return terrain;
    }

    static XMFLOAT4 ParseColor(std::string_view text, const XMFLOAT4& fallback) {
        if (text.size() != 7 || text.front() != '#') return fallback;
        unsigned int rgb = 0;
        for (size_t index = 1; index < text.size(); ++index) {
            const char ch = text[index];
            rgb <<= 4;
            if (ch >= '0' && ch <= '9') rgb |= static_cast<unsigned int>(ch - '0');
            else if (ch >= 'a' && ch <= 'f') rgb |= static_cast<unsigned int>(ch - 'a' + 10);
            else if (ch >= 'A' && ch <= 'F') rgb |= static_cast<unsigned int>(ch - 'A' + 10);
            else return fallback;
        }
        const auto channelToLinear = [](unsigned int value) {
            const float channel = static_cast<float>(value) / 255.0f;
            return channel <= 0.04045f
                ? channel / 12.92f
                : std::pow((channel + 0.055f) / 1.055f, 2.4f);
        };
        return {
            channelToLinear((rgb >> 16) & 0xFF),
            channelToLinear((rgb >> 8) & 0xFF),
            channelToLinear(rgb & 0xFF),
            1.0f
        };
    }

    float OutputColorChannel(float channel) const {
        float mapped = std::max(0.0f, channel * lighting_.exposure);
        if (lighting_.toneMapping) {
            mapped = std::clamp(
                mapped * (2.51f * mapped + 0.03f) /
                    (mapped * (2.43f * mapped + 0.59f) + 0.14f),
                0.0f,
                1.0f);
        } else {
            mapped = std::clamp(mapped, 0.0f, 1.0f);
        }
        return mapped <= 0.0031308f
            ? mapped * 12.92f
            : 1.055f * std::pow(mapped, 1.0f / 2.4f) - 0.055f;
    }

    static void ApplyMaterial(const gbjson::Value* mesh, ScenePart& part) {
        std::string name;
        if (const gbjson::Value* material = mesh->Find("material")) {
            name = material->String();
            std::transform(name.begin(), name.end(), name.begin(), [](unsigned char character) {
                return static_cast<char>(std::tolower(character));
            });
        }

        if (name == "neon") {
            part.roughness = 0.3f;
            part.emissive = { part.color.x, part.color.y, part.color.z, 3.0f };
        } else if (name == "metal") {
            part.roughness = 0.25f;
            part.metalness = 0.85f;
        } else if (name == "grass") {
            part.roughness = 0.95f;
        } else if (name == "wood") {
            part.roughness = 0.8f;
        } else if (name == "brick") {
            part.roughness = 0.9f;
        } else if (name == "ice") {
            part.roughness = 0.1f;
            part.metalness = 0.1f;
        } else if (name == "lava") {
            part.roughness = 0.5f;
            part.emissive = { part.color.x, part.color.y, part.color.z, 0.6f };
        } else if (name == "water") {
            part.roughness = 0.38f;
            part.metalness = 0.0f;
            part.water = true;
        } else {
            part.roughness = 0.6f;
        }

        if (const gbjson::Value* roughness = mesh->Find("roughness")) {
            part.roughness = static_cast<float>(
                std::clamp(roughness->Number(part.roughness), 0.0, 1.0));
        }
        if (const gbjson::Value* metalness = mesh->Find("metalness")) {
            part.metalness = static_cast<float>(
                std::clamp(metalness->Number(part.metalness), 0.0, 1.0));
        }
        if (const gbjson::Value* intensity = mesh->Find("emissiveIntensity")) {
            part.emissive.w = static_cast<float>(
                std::clamp(intensity->Number(part.emissive.w), 0.0, 5.0));
        }
    }

    static Shape ParseShape(std::string_view geometry) {
        const auto trim = [](std::string_view value) {
            while (!value.empty() && std::isspace(static_cast<unsigned char>(value.front()))) {
                value.remove_prefix(1);
            }
            while (!value.empty() && std::isspace(static_cast<unsigned char>(value.back()))) {
                value.remove_suffix(1);
            }
            return value;
        };
        geometry = trim(geometry);
        const size_t separator = geometry.find_last_of('.');
        if (separator != std::string_view::npos) {
            geometry.remove_prefix(separator + 1);
        }
        geometry = trim(geometry);
        std::string normalized;
        normalized.reserve(geometry.size());
        for (const unsigned char character : geometry) {
            normalized.push_back(static_cast<char>(std::tolower(character)));
        }
        if (normalized == "sphere" || normalized == "ball") return Shape::Sphere;
        if (normalized == "capsule") return Shape::Capsule;
        if (normalized == "cylinder") return Shape::Cylinder;
        if (normalized == "cone") return Shape::Cone;
        if (normalized == "wedge") return Shape::Wedge;
        if (normalized == "plane") return Shape::Plane;
        if (normalized == "terrain") return Shape::Terrain;
        return Shape::Block;
    }

    static size_t ShapeIndex(Shape shape) {
        return static_cast<size_t>(shape);
    }

    static void AddTriangle(
        GeometryData& geometry,
        const XMFLOAT3& a,
        const XMFLOAT3& b,
        const XMFLOAT3& c,
        const XMFLOAT3* normalA = nullptr,
        const XMFLOAT3* normalB = nullptr,
        const XMFLOAT3* normalC = nullptr) {
        const auto subtract = [](const XMFLOAT3& left, const XMFLOAT3& right) {
            return XMFLOAT3{ left.x - right.x, left.y - right.y, left.z - right.z };
        };
        const XMFLOAT3 ab = subtract(b, a);
        const XMFLOAT3 ac = subtract(c, a);
        XMFLOAT3 faceNormal{
            ab.y * ac.z - ab.z * ac.y,
            ab.z * ac.x - ab.x * ac.z,
            ab.x * ac.y - ab.y * ac.x
        };
        const float length = std::sqrt(faceNormal.x * faceNormal.x +
            faceNormal.y * faceNormal.y + faceNormal.z * faceNormal.z);
        if (length > 0.00001f) {
            faceNormal.x /= length;
            faceNormal.y /= length;
            faceNormal.z /= length;
        }
        const uint32_t first = static_cast<uint32_t>(geometry.vertices.size());
        geometry.vertices.push_back({ a, normalA ? *normalA : faceNormal });
        geometry.vertices.push_back({ b, normalB ? *normalB : faceNormal });
        geometry.vertices.push_back({ c, normalC ? *normalC : faceNormal });
        geometry.indices.insert(geometry.indices.end(), { first, first + 1, first + 2 });
    }

    static void AddQuad(
        GeometryData& geometry,
        const XMFLOAT3& a,
        const XMFLOAT3& b,
        const XMFLOAT3& c,
        const XMFLOAT3& d,
        const XMFLOAT3& normal) {
        AddTriangle(geometry, a, b, c, &normal, &normal, &normal);
        AddTriangle(geometry, a, c, d, &normal, &normal, &normal);
    }

    static GeometryData MakeGeometry(Shape shape) {
        GeometryData geometry;
        if (shape == Shape::Block) {
            AddQuad(geometry, { -1,-1,-1 }, { -1,1,-1 }, { 1,1,-1 }, { 1,-1,-1 }, { 0,0,-1 });
            AddQuad(geometry, { 1,-1,1 }, { 1,1,1 }, { -1,1,1 }, { -1,-1,1 }, { 0,0,1 });
            AddQuad(geometry, { -1,-1,1 }, { -1,1,1 }, { -1,1,-1 }, { -1,-1,-1 }, { -1,0,0 });
            AddQuad(geometry, { 1,-1,-1 }, { 1,1,-1 }, { 1,1,1 }, { 1,-1,1 }, { 1,0,0 });
            AddQuad(geometry, { -1,1,-1 }, { -1,1,1 }, { 1,1,1 }, { 1,1,-1 }, { 0,1,0 });
            AddQuad(geometry, { -1,-1,1 }, { -1,-1,-1 }, { 1,-1,-1 }, { 1,-1,1 }, { 0,-1,0 });
        } else if (shape == Shape::Sphere) {
            constexpr uint32_t stacks = 12;
            constexpr uint32_t segments = 20;
            for (uint32_t stack = 0; stack <= stacks; ++stack) {
                const float v = static_cast<float>(stack) / static_cast<float>(stacks);
                const float latitude = v * 3.14159265358979323846f;
                const float y = std::cos(latitude);
                const float radius = std::sin(latitude);
                for (uint32_t segment = 0; segment <= segments; ++segment) {
                    const float u = static_cast<float>(segment) / static_cast<float>(segments);
                    const float longitude = u * 6.28318530717958647692f;
                    const XMFLOAT3 normal{ radius * std::cos(longitude), y, radius * std::sin(longitude) };
                    geometry.vertices.push_back({ normal, normal });
                }
            }
            for (uint32_t stack = 0; stack < stacks; ++stack) {
                for (uint32_t segment = 0; segment < segments; ++segment) {
                    const uint32_t a = stack * (segments + 1) + segment;
                    const uint32_t b = a + segments + 1;
                    geometry.indices.insert(geometry.indices.end(), { a, b, a + 1, a + 1, b, b + 1 });
                }
            }
        } else if (shape == Shape::Capsule) {
            constexpr uint32_t hemisphereStacks = 6;
            constexpr uint32_t segments = 20;
            const auto appendRing = [&](float latitude, float centerY) {
                const float cosine = std::cos(latitude);
                const float radius = 0.5f * std::sin(latitude);
                const float y = centerY + 0.25f * cosine;
                for (uint32_t segment = 0; segment <= segments; ++segment) {
                    const float u = static_cast<float>(segment) / static_cast<float>(segments);
                    const float longitude = u * 6.28318530717958647692f;
                    XMFLOAT3 normal{
                        std::sin(latitude) * std::cos(longitude),
                        2.0f * cosine,
                        std::sin(latitude) * std::sin(longitude)
                    };
                    XMStoreFloat3(&normal, XMVector3Normalize(XMLoadFloat3(&normal)));
                    geometry.vertices.push_back({
                        { radius * std::cos(longitude), y, radius * std::sin(longitude) },
                        normal
                    });
                }
            };
            for (uint32_t stack = 0; stack <= hemisphereStacks; ++stack) {
                const float latitude = static_cast<float>(stack) * 1.57079632679489661923f /
                    static_cast<float>(hemisphereStacks);
                appendRing(latitude, 0.25f);
            }
            for (uint32_t stack = 0; stack <= hemisphereStacks; ++stack) {
                const float latitude = 1.57079632679489661923f +
                    static_cast<float>(stack) * 1.57079632679489661923f /
                    static_cast<float>(hemisphereStacks);
                appendRing(latitude, -0.25f);
            }
            constexpr uint32_t rings = hemisphereStacks * 2 + 2;
            for (uint32_t stack = 0; stack + 1 < rings; ++stack) {
                for (uint32_t segment = 0; segment < segments; ++segment) {
                    const uint32_t a = stack * (segments + 1) + segment;
                    const uint32_t b = a + segments + 1;
                    geometry.indices.insert(geometry.indices.end(), { a, b, a + 1, a + 1, b, b + 1 });
                }
            }
        } else if (shape == Shape::Cylinder || shape == Shape::Cone) {
            constexpr uint32_t segments = 24;
            for (uint32_t segment = 0; segment < segments; ++segment) {
                const float firstAngle = static_cast<float>(segment) * 6.28318530717958647692f / segments;
                const float secondAngle = static_cast<float>(segment + 1) * 6.28318530717958647692f / segments;
                const XMFLOAT3 firstNormal{ std::cos(firstAngle), 0.0f, std::sin(firstAngle) };
                const XMFLOAT3 secondNormal{ std::cos(secondAngle), 0.0f, std::sin(secondAngle) };
                const XMFLOAT3 firstBottom{ firstNormal.x, -1.0f, firstNormal.z };
                const XMFLOAT3 secondBottom{ secondNormal.x, -1.0f, secondNormal.z };

                if (shape == Shape::Cylinder) {
                    const XMFLOAT3 firstTop{ firstNormal.x, 1.0f, firstNormal.z };
                    const XMFLOAT3 secondTop{ secondNormal.x, 1.0f, secondNormal.z };
                    AddTriangle(geometry, firstBottom, firstTop, secondTop, &firstNormal, &firstNormal, &secondNormal);
                    AddTriangle(geometry, firstBottom, secondTop, secondBottom, &firstNormal, &secondNormal, &secondNormal);
                } else {
                    const XMFLOAT3 tip{ 0.0f, 1.0f, 0.0f };
                    XMFLOAT3 firstSlope{ firstNormal.x, 0.5f, firstNormal.z };
                    XMFLOAT3 secondSlope{ secondNormal.x, 0.5f, secondNormal.z };
                    const float firstLength = std::sqrt(firstSlope.x * firstSlope.x + firstSlope.y * firstSlope.y + firstSlope.z * firstSlope.z);
                    const float secondLength = std::sqrt(secondSlope.x * secondSlope.x + secondSlope.y * secondSlope.y + secondSlope.z * secondSlope.z);
                    firstSlope = { firstSlope.x / firstLength, firstSlope.y / firstLength, firstSlope.z / firstLength };
                    secondSlope = { secondSlope.x / secondLength, secondSlope.y / secondLength, secondSlope.z / secondLength };
                    AddTriangle(geometry, firstBottom, tip, secondBottom, &firstSlope, &firstSlope, &secondSlope);
                }
                AddTriangle(geometry, { 0,-1,0 }, firstBottom, secondBottom);
            }
        } else if (shape == Shape::Wedge) {
            AddQuad(geometry, { -1,-1,-1 }, { -1,-1,1 }, { 1,-1,1 }, { 1,-1,-1 }, { 0,-1,0 });
            AddQuad(geometry, { 1,-1,-1 }, { 1,-1,1 }, { 1,1,1 }, { 1,1,-1 }, { 1,0,0 });
            AddTriangle(geometry, { -1,-1,-1 }, { 1,1,-1 }, { 1,-1,-1 });
            AddTriangle(geometry, { -1,-1,1 }, { 1,-1,1 }, { 1,1,1 });
            AddQuad(geometry, { -1,-1,1 }, { -1,-1,-1 }, { 1,1,-1 }, { 1,1,1 }, { 0,0.70710678f,0.70710678f });
        } else if (shape == Shape::Plane) {
            AddQuad(geometry, { -1,0,-1 }, { -1,0,1 }, { 1,0,1 }, { 1,0,-1 }, { 0,1,0 });
        }
        constexpr float inverseTwoPi = 0.15915494309189535f;
        for (Vertex& vertex : geometry.vertices) {
            const XMFLOAT3& position = vertex.position;
            const XMFLOAT3& normal = vertex.normal;
            if (shape == Shape::Sphere) {
                vertex.uv = {
                    std::atan2(position.z, position.x) * inverseTwoPi + 0.5f,
                    1.0f - std::acos(std::clamp(position.y, -1.0f, 1.0f)) / 3.14159265358979323846f
                };
            } else if (shape == Shape::Cylinder || shape == Shape::Cone) {
                if (std::abs(normal.y) > 0.5f) {
                    vertex.uv = { position.x * 0.5f + 0.5f, 0.5f - position.z * 0.5f };
                } else {
                    vertex.uv = {
                        std::atan2(position.z, position.x) * inverseTwoPi + 0.5f,
                        0.5f - position.y * 0.5f
                    };
                }
            } else if (shape == Shape::Capsule) {
                vertex.uv = {
                    std::atan2(position.z, position.x) * inverseTwoPi + 0.5f,
                    1.0f - (position.y + 0.5f)
                };
            } else if (std::abs(normal.y) >= std::abs(normal.x) &&
                       std::abs(normal.y) >= std::abs(normal.z)) {
                vertex.uv = { position.x * 0.5f + 0.5f, 0.5f - position.z * 0.5f };
            } else if (std::abs(normal.x) >= std::abs(normal.z)) {
                vertex.uv = { position.z * 0.5f + 0.5f, 0.5f - position.y * 0.5f };
            } else {
                vertex.uv = { position.x * 0.5f + 0.5f, 0.5f - position.y * 0.5f };
            }
        }
        return geometry;
    }

    static GeometryData MakeSkyboxGeometry() {
        GeometryData geometry;
        constexpr uint32_t stacks = 32;
        constexpr uint32_t segments = 64;
        for (uint32_t stack = 0; stack <= stacks; ++stack) {
            const float v = static_cast<float>(stack) / static_cast<float>(stacks);
            const float latitude = v * 3.14159265358979323846f;
            const float y = std::cos(latitude);
            const float radius = std::sin(latitude);
            for (uint32_t segment = 0; segment <= segments; ++segment) {
                const float u = static_cast<float>(segment) / static_cast<float>(segments);
                const float longitude = (u - 0.5f) * 6.28318530717958647692f;
                const XMFLOAT3 direction{
                    radius * std::cos(longitude),
                    y,
                    radius * std::sin(longitude)
                };
                Vertex vertex{ direction, direction };
                vertex.uv = { u, v };
                geometry.vertices.push_back(vertex);
            }
        }
        for (uint32_t stack = 0; stack < stacks; ++stack) {
            for (uint32_t segment = 0; segment < segments; ++segment) {
                const uint32_t topLeft = stack * (segments + 1) + segment;
                const uint32_t topRight = topLeft + 1;
                const uint32_t bottomLeft = topLeft + segments + 1;
                const uint32_t bottomRight = bottomLeft + 1;
                geometry.indices.insert(geometry.indices.end(),
                    { topLeft, bottomLeft, topRight, topRight, bottomLeft, bottomRight });
            }
        }
        return geometry;
    }

    static GeometryData MakeTerrainGeometry(const TerrainData& terrain) {
        GeometryData geometry;
        const uint32_t resolution = terrain.resolution;
        const float step = 1.0f / static_cast<float>(resolution - 1);
        geometry.vertices.reserve(static_cast<size_t>(resolution) * resolution);
        geometry.indices.reserve(static_cast<size_t>(resolution - 1) * (resolution - 1) * 6);

        for (uint32_t z = 0; z < resolution; ++z) {
            for (uint32_t x = 0; x < resolution; ++x) {
                const size_t index = static_cast<size_t>(z) * resolution + x;
                geometry.vertices.push_back({
                    { static_cast<float>(x) * step - 0.5f, terrain.heights[index],
                      static_cast<float>(z) * step - 0.5f },
                    { 0.0f, 0.0f, 0.0f },
                    { terrain.colors[index].x, terrain.colors[index].y, terrain.colors[index].z, 1.0f },
                    { static_cast<float>(x) * step * 8.0f, static_cast<float>(z) * step * 8.0f }
                });
            }
        }

        for (uint32_t z = 0; z + 1 < resolution; ++z) {
            for (uint32_t x = 0; x + 1 < resolution; ++x) {
                const uint32_t topLeft = z * resolution + x;
                const uint32_t topRight = topLeft + 1;
                const uint32_t bottomLeft = topLeft + resolution;
                const uint32_t bottomRight = bottomLeft + 1;
                geometry.indices.insert(geometry.indices.end(),
                    { topLeft, bottomLeft, topRight, topRight, bottomLeft, bottomRight });
            }
        }

        for (size_t triangle = 0; triangle < geometry.indices.size(); triangle += 3) {
            const uint32_t first = geometry.indices[triangle];
            const uint32_t second = geometry.indices[triangle + 1];
            const uint32_t third = geometry.indices[triangle + 2];
            const XMVECTOR a = XMLoadFloat3(&geometry.vertices[first].position);
            const XMVECTOR b = XMLoadFloat3(&geometry.vertices[second].position);
            const XMVECTOR c = XMLoadFloat3(&geometry.vertices[third].position);
            const XMVECTOR faceNormal = XMVector3Cross(b - a, c - a);
            for (const uint32_t index : { first, second, third }) {
                XMFLOAT3& normal = geometry.vertices[index].normal;
                XMStoreFloat3(&normal, XMLoadFloat3(&normal) + faceNormal);
            }
        }
        for (Vertex& vertex : geometry.vertices) {
            const XMVECTOR normal = XMLoadFloat3(&vertex.normal);
            const float lengthSquared = XMVectorGetX(XMVector3LengthSq(normal));
            if (lengthSquared > 1e-12f) {
                XMStoreFloat3(&vertex.normal, XMVector3Normalize(normal));
            } else {
                vertex.normal = { 0.0f, 1.0f, 0.0f };
            }
        }
        return geometry;
    }

    static std::wstring ReadTitle(const gbjson::Value* title, const std::filesystem::path& path) {
        const std::string_view text = title ? title->String() : std::string_view{};
        if (text.empty()) return path.stem().wstring();
        const int count = MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
        if (count <= 0) return path.stem().wstring();
        std::wstring result(static_cast<size_t>(count), L'\0');
        MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), result.data(), count);
        return result;
    }

    void CreateDemoScene() {
        dynamicBodies_.clear();
        dynamicBodyIndicesById_.clear();
        dynamicBodyIndicesByNetworkId_.clear();
        dynamicPhysicsOwnerUserId_ = 0;
        localPhysicsUserId_ = 0;
        networkSessionConnected_ = false;
        remotePhysicsAuthority_ = false;
        physicsOwnershipClaimRequested_ = false;
        physicsOwnershipClaimSentDuringContact_ = false;
        lastRemotePhysicsUpdateSequence_ = 0;
        dynamicBodyCollisionWorld_.Rebuild({});
        parts_ = {
            { { 0.0f, -1.3f, 0.0f }, { 24.0f, 0.5f, 24.0f }, {}, { 0.25f, 0.48f, 0.25f, 1.0f } },
            { { 0.0f, 0.0f, 0.0f }, { 2.0f, 2.0f, 2.0f }, {}, { 0.08f, 0.72f, 0.88f, 1.0f }, Shape::Block },
            { { -2.2f, -0.65f, 0.0f }, { 1.0f, 1.0f, 1.0f }, {}, { 0.95f, 0.52f, 0.12f, 1.0f }, Shape::Sphere },
            { { 2.0f, -0.55f, 1.0f }, { 1.4f, 1.4f, 1.4f }, {}, { 0.78f, 0.22f, 0.34f, 1.0f }, Shape::Cylinder }
        };
        const ScenePart& floor = parts_.front();
        const gbphysics::Aabb floorBounds{
            { floor.position.x - floor.size.x * 0.5f,
              floor.position.y - floor.size.y * 0.5f,
              floor.position.z - floor.size.z * 0.5f },
            { floor.position.x + floor.size.x * 0.5f,
              floor.position.y + floor.size.y * 0.5f,
              floor.position.z + floor.size.z * 0.5f }
        };
        collisionWorld_.Rebuild({ floorBounds });
        playerSpawn_ = {
            floor.position.x,
            floorBounds.maximum.y + gbphysics::PlayerController::HalfHeight() + 0.05f,
            floor.position.z - 4.0f
        };
        checkpointSpawn_ = playerSpawn_;
        currentWorldTitle_ = L"Native renderer test scene";
    }

    bool BuildBatches(
        const std::vector<ScenePart>& sceneParts,
        std::vector<DrawBatch>& output,
        std::vector<TransparentPart>& transparentOutput,
        ComPtr<ID3D11Buffer>& transparentBufferOutput,
        const ScenePart* worldWater = nullptr) {
        PruneGlbGpuCache();
        using SpatialChunkKey = std::array<int32_t, 3>;
        constexpr double kSpatialChunkSize = 256.0;
        const auto spatialChunkFor = [kSpatialChunkSize](const XMFLOAT3& center) {
            const auto coordinate = [kSpatialChunkSize](float value) {
                if (!std::isfinite(value)) return int32_t{ 0 };
                const double chunk = std::floor(
                    static_cast<double>(value) / kSpatialChunkSize);
                return static_cast<int32_t>(std::clamp(chunk, -1000000.0, 1000000.0));
            };
            return SpatialChunkKey{
                coordinate(center.x), coordinate(center.y), coordinate(center.z)
            };
        };
        const auto geometryBoundsFor = [](const GeometryData& geometry) {
            if (geometry.vertices.empty()) return gbrender::Sphere{};
            XMFLOAT3 minimum = geometry.vertices.front().position;
            XMFLOAT3 maximum = minimum;
            for (const Vertex& vertex : geometry.vertices) {
                minimum.x = std::min(minimum.x, vertex.position.x);
                minimum.y = std::min(minimum.y, vertex.position.y);
                minimum.z = std::min(minimum.z, vertex.position.z);
                maximum.x = std::max(maximum.x, vertex.position.x);
                maximum.y = std::max(maximum.y, vertex.position.y);
                maximum.z = std::max(maximum.z, vertex.position.z);
            }
            return gbrender::FromBounds(minimum, maximum);
        };
        const auto materialSectionBoundsFor = [](const GeometryMaterialSection& section) {
            if (section.vertices.empty()) return gbrender::Sphere{};
            XMFLOAT3 minimum = section.vertices.front().position;
            XMFLOAT3 maximum = minimum;
            for (const Vertex& vertex : section.vertices) {
                minimum.x = std::min(minimum.x, vertex.position.x);
                minimum.y = std::min(minimum.y, vertex.position.y);
                minimum.z = std::min(minimum.z, vertex.position.z);
                maximum.x = std::max(maximum.x, vertex.position.x);
                maximum.y = std::max(maximum.y, vertex.position.y);
                maximum.z = std::max(maximum.z, vertex.position.z);
            }
            return gbrender::FromBounds(minimum, maximum);
        };
        std::array<std::vector<InstanceData>, kShapeCount> instancesByShape;
        std::array<std::vector<std::pair<size_t, InstanceData>>, kShapeCount>
            dynamicInstancesByShape;
        std::map<std::pair<size_t, MaterialTextureUrls>, std::vector<InstanceData>> texturedInstances;
        std::map<std::pair<size_t, MaterialTextureUrls>,
            std::vector<std::pair<size_t, InstanceData>>> dynamicTexturedInstances;
        using CoinBatchKey = std::pair<size_t, MaterialTextureUrls>;
        std::map<CoinBatchKey, std::vector<std::pair<size_t, InstanceData>>> animatedCoinInstances;
        using TerrainBatchKey =
            std::tuple<MaterialTextureUrls, uint32_t, SpatialChunkKey>;
        std::map<TerrainBatchKey, GeometryData> terrainGeometryByTexture;
        gbterrain::SeamNormals terrainSeamNormals;
        const auto smoothTerrainEdges = [&](GeometryData& geometry, uint32_t resolution) {
            const size_t tileVertexCount = static_cast<size_t>(resolution) * resolution;
            for (size_t base = 0; base + tileVertexCount <= geometry.vertices.size();
                 base += tileVertexCount) {
                for (uint32_t z = 0; z < resolution; ++z) {
                    for (uint32_t x = 0; x < resolution; ++x) {
                        if (x != 0 && z != 0 && x + 1 != resolution && z + 1 != resolution) continue;
                        Vertex& vertex = geometry.vertices[
                            base + static_cast<size_t>(z) * resolution + x];
                        const auto average = terrainSeamNormals.FindNormalized({
                            vertex.position.x, vertex.position.y, vertex.position.z
                        });
                        if (!average) continue;
                        vertex.normal = { average->x, average->y, average->z };
                    }
                }
            }
        };
        std::vector<std::tuple<MaterialTextureUrls, GeometryData, XMFLOAT3, uint32_t>>
            transparentTerrain;
        using CustomMaterialKey =
            std::tuple<std::array<float, 6>, MaterialTextureUrls, SpatialChunkKey>;
        std::map<CustomMaterialKey, GeometryData> customGeometryGroups;
        struct GlbInstanceGroup {
            std::shared_ptr<const GeometryData> geometry;
            std::vector<InstanceData> instances;
        };
        using GlbInstanceKey = std::pair<std::string, MaterialTextureUrls>;
        std::map<GlbInstanceKey, GlbInstanceGroup> glbInstanceGroups;
        std::vector<TransparentPart> transparentParts;
        std::unordered_map<const GeometryData*, GeometryBuffer> transparentGeometryCache;
        std::unordered_map<const GeometryMaterialSection*, GeometryBuffer>
            transparentMaterialGeometryCache;
        size_t transparentPbrPartCount = 0;
        std::vector<DrawBatch> newBatches;
        newBatches.reserve(kBatchShapeCount + sceneParts.size() + (worldWater ? 1 : 0));
        std::vector<const ScenePart*> partsToBuild;
        partsToBuild.reserve(sceneParts.size() + (worldWater ? 1 : 0));
        for (const ScenePart& part : sceneParts) partsToBuild.push_back(&part);
        if (worldWater) partsToBuild.push_back(worldWater);
        const auto loadTransparentTextures = [this](
            TransparentPart& transparentPart,
            const MaterialTextureUrls& textureUrls) {
            return (textureUrls[0].empty() ||
                    CreateTextureFromStudioUrl(textureUrls[0], transparentPart.texture)) &&
                (textureUrls[1].empty() ||
                    CreateTextureFromStudioUrl(
                        textureUrls[1], transparentPart.normalMapTexture, false)) &&
                (textureUrls[2].empty() ||
                    CreateTextureFromStudioUrl(
                        textureUrls[2], transparentPart.roughnessMapTexture, false)) &&
                (textureUrls[3].empty() ||
                    CreateTextureFromStudioUrl(
                        textureUrls[3], transparentPart.metalnessMapTexture, false)) &&
                (textureUrls[4].empty() ||
                    CreateTextureFromStudioUrl(
                        textureUrls[4], transparentPart.emissiveMapTexture));
        };
        const auto applyImportedTint = [](Vertex& vertex,
                                          const ScenePart& part,
                                          bool hasBaseColorTexture) {
            const XMFLOAT3 tint = part.hasTextureTint && hasBaseColorTexture
                ? XMFLOAT3{ part.textureTint.x, part.textureTint.y, part.textureTint.z }
                : XMFLOAT3{ part.color.x, part.color.y, part.color.z };
            vertex.color.x *= tint.x;
            vertex.color.y *= tint.y;
            vertex.color.z *= tint.z;
            vertex.color.w *= part.color.w;
        };
        std::unordered_map<std::string, size_t> glbInstanceCounts;
        for (const ScenePart* part : partsToBuild) {
            if (part->visible && part->customGeometry && !part->customGeometry->indices.empty() &&
                part->modelUrl.ends_with(".glb")) {
                ++glbInstanceCounts[part->modelUrl];
            }
        }
        for (const ScenePart* partPointer : partsToBuild) {
            const ScenePart& part = *partPointer;
            if (!part.visible) continue;
            if (!std::isfinite(part.position.x) || !std::isfinite(part.position.y) ||
                !std::isfinite(part.position.z) || !std::isfinite(part.size.x) ||
                !std::isfinite(part.size.y) || !std::isfinite(part.size.z) ||
                !std::isfinite(part.rotation.x) || !std::isfinite(part.rotation.y) ||
                !std::isfinite(part.rotation.z)) {
                ShowFailure(L"The Studio world contains non-finite transforms.", E_INVALIDARG);
                return false;
            }
            const bool verticesAlreadyHalfSized =
                part.shape == Shape::Terrain ||
                (part.customGeometry && !part.customGeometry->indices.empty());
            const XMMATRIX world = part.hasWorldTransform
                ? gbrender::InstanceWorldMatrix(
                    XMLoadFloat4x4(&part.worldTransform), verticesAlreadyHalfSized)
                : XMMatrixScaling(part.size.x * 0.5f, part.size.y * 0.5f, part.size.z * 0.5f) *
                    XMMatrixRotationRollPitchYaw(part.rotation.x, part.rotation.y, part.rotation.z) *
                    XMMatrixTranslation(part.position.x, part.position.y, part.position.z);
            XMVECTOR determinant{};
            const XMMATRIX normal = XMMatrixTranspose(XMMatrixInverse(&determinant, world));
            const float determinantValue = XMVectorGetX(determinant);
            if (!std::isfinite(determinantValue) || std::abs(determinantValue) < 1e-12f) {
                ShowFailure(L"The Studio world contains a singular or unstable part transform.", E_INVALIDARG);
                return false;
            }
            InstanceData instance{};
            XMStoreFloat4x4(&instance.world, world);
            XMStoreFloat4x4(&instance.normal, normal);
            instance.tint = part.color;
            if (part.hasTextureTint && !part.textureUrl.empty()) {
                instance.tint.x = part.textureTint.x;
                instance.tint.y = part.textureTint.y;
                instance.tint.z = part.textureTint.z;
            }
            instance.surface = {
                part.roughness, part.metalness, part.water ? 1.0f : 0.0f, 0.0f
            };
            instance.emissive = part.emissive;
            instance.textureTransform = {
                part.textureTiling.x, part.textureTiling.y,
                part.textureOffset.x, part.textureOffset.y
            };
            const MaterialTextureUrls textureUrls{
                part.textureUrl,
                part.normalMapUrl,
                part.roughnessMapUrl,
                part.metalnessMapUrl,
                part.emissiveMapUrl
            };
            if (part.customGeometry && !part.customGeometry->indices.empty()) {
                if (!part.customGeometry->materialSections.empty()) {
                    for (const GeometryMaterialSection& section :
                         part.customGeometry->materialSections) {
                        if (section.vertices.empty() || section.indices.empty()) continue;
                        MaterialTextureUrls sectionTextureUrls = textureUrls;
                        if (sectionTextureUrls[0].empty()) {
                            sectionTextureUrls[0] = section.baseColorTextureKey;
                        }
                        if (part.color.w < 1.0f) {
                            if (transparentParts.size() >= kMaximumTransparentParts) {
                                ShowFailure(
                                    L"The Studio world contains more than 10,000 transparent parts.",
                                    E_OUTOFMEMORY);
                                return false;
                            }
                            auto cachedGeometry =
                                transparentMaterialGeometryCache.find(&section);
                            if (cachedGeometry ==
                                transparentMaterialGeometryCache.end()) {
                                GeometryData sectionGeometry;
                                sectionGeometry.vertices = section.vertices;
                                sectionGeometry.indices = section.indices;
                                GeometryBuffer geometry;
                                if (!CreateGeometryBuffer(sectionGeometry, geometry)) return false;
                                cachedGeometry =
                                    transparentMaterialGeometryCache.emplace(
                                        &section, std::move(geometry)).first;
                            }
                            TransparentPart transparentPart;
                            transparentPart.hasCustomGeometry = true;
                            transparentPart.customGeometry = cachedGeometry->second;
                            transparentPart.instance = instance;
                            const gbrender::Sphere localBounds =
                                materialSectionBoundsFor(section);
                            XMStoreFloat3(&transparentPart.center, XMVector3TransformCoord(
                                XMLoadFloat3(&localBounds.center), world));
                            if (!loadTransparentTextures(
                                    transparentPart, sectionTextureUrls)) return false;
                            if (transparentPart.normalMapTexture ||
                                transparentPart.roughnessMapTexture ||
                                transparentPart.metalnessMapTexture) {
                                ++transparentPbrPartCount;
                            }
                            transparentParts.push_back(std::move(transparentPart));
                            continue;
                        }

                        const std::array<float, 6> surfaceKey{
                            part.roughness,
                            part.metalness,
                            part.emissive.x,
                            part.emissive.y,
                            part.emissive.z,
                            part.emissive.w
                        };
                        const gbrender::Sphere localBounds =
                            materialSectionBoundsFor(section);
                        XMFLOAT3 worldCenter{};
                        XMStoreFloat3(&worldCenter, XMVector3TransformCoord(
                            XMLoadFloat3(&localBounds.center), world));
                        const CustomMaterialKey materialKey{
                            surfaceKey, sectionTextureUrls, spatialChunkFor(worldCenter)
                        };
                        GeometryData& combined = customGeometryGroups[materialKey];
                        if (combined.vertices.size() + section.vertices.size() >
                                std::numeric_limits<uint32_t>::max() ||
                            combined.indices.size() + section.indices.size() >
                                std::numeric_limits<UINT>::max()) {
                            ShowFailure(
                                L"Combined imported model geometry exceeds Direct3D limits.",
                                E_OUTOFMEMORY);
                            return false;
                        }
                        const uint32_t firstVertex =
                            static_cast<uint32_t>(combined.vertices.size());
                        for (Vertex vertex : section.vertices) {
                            XMStoreFloat3(&vertex.position,
                                XMVector3TransformCoord(
                                    XMLoadFloat3(&vertex.position), world));
                            XMStoreFloat3(&vertex.normal,
                                XMVector3Normalize(XMVector3TransformNormal(
                                    XMLoadFloat3(&vertex.normal), normal)));
                            vertex.uv = {
                                vertex.uv.x * part.textureTiling.x + part.textureOffset.x,
                                vertex.uv.y * part.textureTiling.y + part.textureOffset.y
                            };
                            applyImportedTint(
                                vertex, part, !sectionTextureUrls[0].empty());
                            combined.vertices.push_back(vertex);
                        }
                        combined.indices.reserve(
                            combined.indices.size() + section.indices.size());
                        for (uint32_t index : section.indices) {
                            combined.indices.push_back(firstVertex + index);
                        }
                    }
                    continue;
                }
                if (part.color.w < 1.0f) {
                    if (transparentParts.size() >= kMaximumTransparentParts) {
                        ShowFailure(
                            L"The Studio world contains more than 10,000 transparent parts.",
                            E_OUTOFMEMORY);
                        return false;
                    }
                    auto cachedGeometry = transparentGeometryCache.find(
                        part.customGeometry.get());
                    if (cachedGeometry == transparentGeometryCache.end()) {
                        GeometryBuffer geometry;
                        if (!CreateGeometryBuffer(*part.customGeometry, geometry)) return false;
                        cachedGeometry = transparentGeometryCache.emplace(
                            part.customGeometry.get(), std::move(geometry)).first;
                    }
                    TransparentPart transparentPart;
                    transparentPart.hasCustomGeometry = true;
                    transparentPart.customGeometry = cachedGeometry->second;
                    transparentPart.instance = instance;
                    const gbrender::Sphere localBounds =
                        geometryBoundsFor(*part.customGeometry);
                    XMStoreFloat3(&transparentPart.center, XMVector3TransformCoord(
                        XMLoadFloat3(&localBounds.center), world));
                    if (!loadTransparentTextures(transparentPart, textureUrls)) return false;
                    if (transparentPart.normalMapTexture ||
                        transparentPart.roughnessMapTexture ||
                        transparentPart.metalnessMapTexture) {
                        ++transparentPbrPartCount;
                    }
                    transparentParts.push_back(std::move(transparentPart));
                    continue;
                }
                const auto glbCount = glbInstanceCounts.find(part.modelUrl);
                if (part.modelUrl.ends_with(".glb") && glbCount != glbInstanceCounts.end() &&
                    glbCount->second >= kGlbInstancingThreshold) {
                    GlbInstanceGroup& group = glbInstanceGroups[{ part.modelUrl, textureUrls }];
                    if (group.geometry && group.geometry != part.customGeometry) {
                        ShowFailure(L"A GLB asset URL resolved to inconsistent geometry.", E_UNEXPECTED);
                        return false;
                    }
                    group.geometry = part.customGeometry;
                    group.instances.push_back(instance);
                    continue;
                }
                const std::array<float, 6> surfaceKey{
                    part.roughness,
                    part.metalness,
                    part.emissive.x,
                    part.emissive.y,
                    part.emissive.z,
                    part.emissive.w
                };
                const gbrender::Sphere localBounds =
                    geometryBoundsFor(*part.customGeometry);
                XMFLOAT3 worldCenter{};
                XMStoreFloat3(&worldCenter, XMVector3TransformCoord(
                    XMLoadFloat3(&localBounds.center), world));
                const CustomMaterialKey materialKey{
                    surfaceKey, textureUrls, spatialChunkFor(worldCenter)
                };
                GeometryData& combined = customGeometryGroups[materialKey];
                if (combined.vertices.size() + part.customGeometry->vertices.size() >
                        std::numeric_limits<uint32_t>::max() ||
                    combined.indices.size() + part.customGeometry->indices.size() >
                        std::numeric_limits<UINT>::max()) {
                    ShowFailure(L"Combined imported model geometry exceeds Direct3D limits.", E_OUTOFMEMORY);
                    return false;
                }
                const uint32_t firstVertex = static_cast<uint32_t>(combined.vertices.size());
                for (Vertex vertex : part.customGeometry->vertices) {
                    XMStoreFloat3(&vertex.position,
                        XMVector3TransformCoord(XMLoadFloat3(&vertex.position), world));
                    XMStoreFloat3(&vertex.normal,
                        XMVector3Normalize(XMVector3TransformNormal(
                            XMLoadFloat3(&vertex.normal), normal)));
                    vertex.uv = {
                        vertex.uv.x * part.textureTiling.x + part.textureOffset.x,
                        vertex.uv.y * part.textureTiling.y + part.textureOffset.y
                    };
                    applyImportedTint(vertex, part, !textureUrls[0].empty());
                    combined.vertices.push_back(vertex);
                }
                combined.indices.reserve(
                    combined.indices.size() + part.customGeometry->indices.size());
                for (uint32_t index : part.customGeometry->indices) {
                    combined.indices.push_back(firstVertex + index);
                }
                continue;
            }
            if (part.shape == Shape::Terrain) {
                GeometryData partGeometry = MakeTerrainGeometry(part.terrain);
                for (size_t vertexIndex = 0; vertexIndex < partGeometry.vertices.size(); ++vertexIndex) {
                    Vertex& vertex = partGeometry.vertices[vertexIndex];
                    XMVECTOR position = XMVector3TransformCoord(XMLoadFloat3(&vertex.position), world);
                    XMVECTOR transformedNormal = XMVector3Normalize(
                        XMVector3TransformNormal(XMLoadFloat3(&vertex.normal), normal));
                    XMStoreFloat3(&vertex.position, position);
                    XMStoreFloat3(&vertex.normal, transformedNormal);
                    const uint32_t x = static_cast<uint32_t>(vertexIndex % part.terrain.resolution);
                    const uint32_t z = static_cast<uint32_t>(vertexIndex / part.terrain.resolution);
                    if (x == 0 || z == 0 || x + 1 == part.terrain.resolution ||
                        z + 1 == part.terrain.resolution) {
                        terrainSeamNormals.Add(
                            { vertex.position.x, vertex.position.y, vertex.position.z },
                            { vertex.normal.x, vertex.normal.y, vertex.normal.z });
                    }
                    vertex.uv = {
                        vertex.uv.x * part.textureTiling.x + part.textureOffset.x,
                        vertex.uv.y * part.textureTiling.y + part.textureOffset.y
                    };
                    if (part.hasTextureTint && !part.textureUrl.empty()) {
                        vertex.color.x *= part.textureTint.x;
                        vertex.color.y *= part.textureTint.y;
                        vertex.color.z *= part.textureTint.z;
                    }
                    vertex.color.w *= part.color.w;
                }
                if (part.color.w < 1.0f) {
                    if (transparentTerrain.size() >= kMaximumTransparentParts) {
                        ShowFailure(L"The Studio world contains more than 10,000 transparent terrain parts.", E_OUTOFMEMORY);
                        return false;
                    }
                    transparentTerrain.emplace_back(
                        textureUrls, std::move(partGeometry), part.position, part.terrain.resolution);
                    continue;
                }
                const gbrender::Sphere partBounds = geometryBoundsFor(partGeometry);
                GeometryData& terrainGeometry = terrainGeometryByTexture[{
                    textureUrls, part.terrain.resolution,
                    spatialChunkFor(partBounds.center)
                }];
                const uint32_t firstVertex = static_cast<uint32_t>(terrainGeometry.vertices.size());
                terrainGeometry.vertices.insert(
                    terrainGeometry.vertices.end(),
                    partGeometry.vertices.begin(),
                    partGeometry.vertices.end());
                terrainGeometry.indices.reserve(terrainGeometry.indices.size() + partGeometry.indices.size());
                for (uint32_t index : partGeometry.indices) {
                    terrainGeometry.indices.push_back(firstVertex + index);
                }
                continue;
            }
            if (part.color.w < 1.0f) {
                if (transparentParts.size() >= kMaximumTransparentParts) {
                    ShowFailure(L"The Studio world contains more than 10,000 transparent parts.", E_OUTOFMEMORY);
                    return false;
                }
                TransparentPart transparentPart;
                transparentPart.shape = part.shape;
                transparentPart.instance = instance;
                transparentPart.center = part.position;
                if (!loadTransparentTextures(transparentPart, textureUrls)) return false;
                if (transparentPart.normalMapTexture ||
                    transparentPart.roughnessMapTexture ||
                    transparentPart.metalnessMapTexture) {
                    ++transparentPbrPartCount;
                }
                transparentParts.push_back(std::move(transparentPart));
                continue;
            }
            if (part.dynamicBody) {
                const size_t partIndex = static_cast<size_t>(&part - sceneParts.data());
                if (std::all_of(textureUrls.begin(), textureUrls.end(), [](const std::string& url) {
                        return url.empty();
                    })) {
                    dynamicInstancesByShape[ShapeIndex(part.shape)].emplace_back(partIndex, instance);
                } else {
                    dynamicTexturedInstances[{ ShapeIndex(part.shape), textureUrls }].emplace_back(
                        partIndex, instance);
                }
            } else if (part.coin) {
                animatedCoinInstances[{ ShapeIndex(part.shape), textureUrls }].emplace_back(
                    static_cast<size_t>(&part - sceneParts.data()), instance);
            } else if (std::all_of(textureUrls.begin(), textureUrls.end(), [](const std::string& url) {
                    return url.empty();
                })) {
                instancesByShape[ShapeIndex(part.shape)].push_back(instance);
            } else {
                texturedInstances[{ ShapeIndex(part.shape), textureUrls }].push_back(instance);
            }
        }

        const auto appendInstanceBatch = [&](Shape shape,
                                             const std::vector<InstanceData>& instances,
                                             const MaterialTextureUrls* textureUrls,
                                             const std::vector<size_t>* coinPartIndices,
                                             const std::vector<size_t>* dynamicPartIndices) {
            if (instances.empty()) return true;
            if (instances.size() > std::numeric_limits<UINT>::max() / sizeof(InstanceData)) {
                ShowFailure(L"The Studio world requires too much instance-buffer memory.", E_OUTOFMEMORY);
                return false;
            }
            DrawBatch batch;
            batch.shape = shape;
            batch.instanceCount = static_cast<UINT>(instances.size());
            batch.animatedCoins = coinPartIndices != nullptr;
            batch.dynamicInstances = dynamicPartIndices != nullptr;
            if (textureUrls) {
                if (!(*textureUrls)[0].empty() &&
                    !CreateTextureFromStudioUrl((*textureUrls)[0], batch.texture)) return false;
                if (!(*textureUrls)[1].empty() &&
                    !CreateTextureFromStudioUrl((*textureUrls)[1], batch.normalMapTexture, false)) return false;
                if (!(*textureUrls)[2].empty() &&
                    !CreateTextureFromStudioUrl((*textureUrls)[2], batch.roughnessMapTexture, false)) return false;
                if (!(*textureUrls)[3].empty() &&
                    !CreateTextureFromStudioUrl((*textureUrls)[3], batch.metalnessMapTexture, false)) return false;
                if (!(*textureUrls)[4].empty() &&
                    !CreateTextureFromStudioUrl((*textureUrls)[4], batch.emissiveMapTexture)) return false;
            }
            std::vector<InstanceData> resolvedInstances = instances;
            if (coinPartIndices) {
                batch.baseCoinInstances = resolvedInstances;
                batch.coinPartIndices = *coinPartIndices;
            }
            if (dynamicPartIndices) {
                batch.baseDynamicInstances = resolvedInstances;
                batch.dynamicPartIndices = *dynamicPartIndices;
            }
            D3D11_BUFFER_DESC description{};
            description.ByteWidth = static_cast<UINT>(resolvedInstances.size() * sizeof(InstanceData));
            description.Usage = batch.animatedCoins || batch.dynamicInstances
                ? D3D11_USAGE_DYNAMIC
                : D3D11_USAGE_IMMUTABLE;
            description.BindFlags = D3D11_BIND_VERTEX_BUFFER;
            if (batch.animatedCoins || batch.dynamicInstances) {
                description.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
            }
            D3D11_SUBRESOURCE_DATA data{};
            data.pSysMem = resolvedInstances.data();
            const HRESULT result = device_->CreateBuffer(
                &description, &data, batch.instances.GetAddressOf());
            if (FAILED(result)) {
                ShowFailure(L"Could not allocate a Studio world instance buffer.", result);
                return false;
            }
            if (!batch.animatedCoins && !batch.dynamicInstances) {
                batch.cullingInstances = std::move(resolvedInstances);
                batch.visibleInstanceCount = batch.instanceCount;
            }
            newBatches.push_back(std::move(batch));
            return true;
        };
        for (size_t shape = 0; shape < kShapeCount; ++shape) {
            if (!appendInstanceBatch(
                    static_cast<Shape>(shape), instancesByShape[shape], nullptr, nullptr, nullptr)) {
                return false;
            }
            const auto& dynamicInstances = dynamicInstancesByShape[shape];
            if (!dynamicInstances.empty()) {
                std::vector<InstanceData> instances;
                std::vector<size_t> partIndices;
                instances.reserve(dynamicInstances.size());
                partIndices.reserve(dynamicInstances.size());
                for (const auto& [partIndex, instance] : dynamicInstances) {
                    partIndices.push_back(partIndex);
                    instances.push_back(instance);
                }
                if (!appendInstanceBatch(static_cast<Shape>(shape), instances, nullptr, nullptr, &partIndices)) {
                    return false;
                }
            }
        }
        for (const auto& [key, instances] : texturedInstances) {
            if (!appendInstanceBatch(
                    static_cast<Shape>(key.first), instances, &key.second, nullptr, nullptr)) {
                return false;
            }
        }
        for (const auto& [key, dynamicInstances] : dynamicTexturedInstances) {
            std::vector<InstanceData> instances;
            std::vector<size_t> partIndices;
            instances.reserve(dynamicInstances.size());
            partIndices.reserve(dynamicInstances.size());
            for (const auto& [partIndex, instance] : dynamicInstances) {
                partIndices.push_back(partIndex);
                instances.push_back(instance);
            }
            if (!appendInstanceBatch(
                    static_cast<Shape>(key.first), instances, &key.second, nullptr, &partIndices)) {
                return false;
            }
        }
        for (const auto& [key, coins] : animatedCoinInstances) {
            std::vector<InstanceData> instances;
            std::vector<size_t> partIndices;
            instances.reserve(coins.size());
            partIndices.reserve(coins.size());
            for (const auto& [partIndex, instance] : coins) {
                partIndices.push_back(partIndex);
                instances.push_back(instance);
            }
            if (!appendInstanceBatch(
                    static_cast<Shape>(key.first), instances, &key.second, &partIndices, nullptr)) {
                return false;
            }
        }
        for (auto& [key, group] : glbInstanceGroups) {
            if (!group.geometry || group.instances.empty()) continue;
            if (group.instances.size() >
                std::numeric_limits<UINT>::max() / sizeof(InstanceData)) {
                ShowFailure(L"The Studio world requires too much GLB instance-buffer memory.", E_OUTOFMEMORY);
                return false;
            }

            auto cached = glbGpuCache_.find(group.geometry.get());
            if (cached != glbGpuCache_.end() && cached->second.source.lock() != group.geometry) {
                glbGpuCache_.erase(cached);
                cached = glbGpuCache_.end();
            }
            if (cached == glbGpuCache_.end()) {
                CachedGlbGpuAsset asset;
                asset.source = group.geometry;
                if (!CreateGeometryBuffer(*group.geometry, asset.geometry)) return false;
                cached = glbGpuCache_.emplace(group.geometry.get(), std::move(asset)).first;
            }

            DrawBatch batch;
            batch.shape = Shape::Block;
            batch.instanceCount = static_cast<UINT>(group.instances.size());
            batch.visibleInstanceCount = batch.instanceCount;
            batch.cullingInstances = group.instances;
            batch.hasCustomGeometry = true;
            batch.customGeometry = cached->second.geometry;
            const MaterialTextureUrls& textureUrls = key.second;
            if (!textureUrls[0].empty() &&
                !CreateTextureFromStudioUrl(textureUrls[0], batch.texture)) return false;
            if (!textureUrls[1].empty() &&
                !CreateTextureFromStudioUrl(textureUrls[1], batch.normalMapTexture, false)) return false;
            if (!textureUrls[2].empty() &&
                !CreateTextureFromStudioUrl(textureUrls[2], batch.roughnessMapTexture, false)) return false;
            if (!textureUrls[3].empty() &&
                !CreateTextureFromStudioUrl(textureUrls[3], batch.metalnessMapTexture, false)) return false;
            if (!textureUrls[4].empty() &&
                !CreateTextureFromStudioUrl(textureUrls[4], batch.emissiveMapTexture)) return false;

            D3D11_BUFFER_DESC description{};
            description.ByteWidth = static_cast<UINT>(
                group.instances.size() * sizeof(InstanceData));
            description.Usage = D3D11_USAGE_IMMUTABLE;
            description.BindFlags = D3D11_BIND_VERTEX_BUFFER;
            D3D11_SUBRESOURCE_DATA data{};
            data.pSysMem = group.instances.data();
            const HRESULT result = device_->CreateBuffer(
                &description, &data, batch.instances.GetAddressOf());
            if (FAILED(result)) {
                ShowFailure(L"Could not allocate a GLB instance buffer.", result);
                return false;
            }
            newBatches.push_back(std::move(batch));
        }
        for (auto& [materialKey, geometry] : customGeometryGroups) {
            DrawBatch batch;
            batch.shape = Shape::Block;
            batch.instanceCount = 1;
            batch.hasCustomGeometry = true;
            batch.geometryBounds = geometryBoundsFor(geometry);
            batch.hasGeometryBounds = !geometry.vertices.empty();
            if (!CreateGeometryBuffer(geometry, batch.customGeometry)) return false;

            InstanceData identity{};
            XMStoreFloat4x4(&identity.world, XMMatrixIdentity());
            XMStoreFloat4x4(&identity.normal, XMMatrixIdentity());
            identity.tint = { 1.0f, 1.0f, 1.0f, 1.0f };
            const auto& surfaceKey = std::get<0>(materialKey);
            identity.surface = { surfaceKey[0], surfaceKey[1], 0.0f, 0.0f };
            identity.emissive = {
                surfaceKey[2], surfaceKey[3], surfaceKey[4], surfaceKey[5]
            };
            const MaterialTextureUrls& textureUrls = std::get<1>(materialKey);
            if (!textureUrls[0].empty() &&
                !CreateTextureFromStudioUrl(textureUrls[0], batch.texture)) return false;
            if (!textureUrls[1].empty() &&
                !CreateTextureFromStudioUrl(textureUrls[1], batch.normalMapTexture, false)) return false;
            if (!textureUrls[2].empty() &&
                !CreateTextureFromStudioUrl(textureUrls[2], batch.roughnessMapTexture, false)) return false;
            if (!textureUrls[3].empty() &&
                !CreateTextureFromStudioUrl(textureUrls[3], batch.metalnessMapTexture, false)) return false;
            if (!textureUrls[4].empty() &&
                !CreateTextureFromStudioUrl(textureUrls[4], batch.emissiveMapTexture)) return false;
            D3D11_BUFFER_DESC description{};
            description.ByteWidth = sizeof(InstanceData);
            description.Usage = D3D11_USAGE_IMMUTABLE;
            description.BindFlags = D3D11_BIND_VERTEX_BUFFER;
            D3D11_SUBRESOURCE_DATA data{};
            data.pSysMem = &identity;
            const HRESULT result = device_->CreateBuffer(
                &description, &data, batch.instances.GetAddressOf());
            if (FAILED(result)) {
                ShowFailure(L"Could not allocate a combined imported model instance buffer.", result);
                return false;
            }
            newBatches.push_back(std::move(batch));
        }
        const auto appendTerrainBatch = [&](const MaterialTextureUrls& textureUrls,
                                            GeometryData& terrainGeometry,
                                            bool transparent,
                                            const XMFLOAT3& center) {
            if (terrainGeometry.vertices.empty()) return true;
            DrawBatch batch;
            batch.shape = Shape::Terrain;
            batch.instanceCount = 1;
            batch.hasCustomGeometry = true;
            batch.transparent = transparent;
            batch.center = center;
            batch.geometryBounds = geometryBoundsFor(terrainGeometry);
            batch.hasGeometryBounds = !terrainGeometry.vertices.empty();
            batch.proceduralTerrain = textureUrls[0].empty();
            if (!CreateGeometryBuffer(terrainGeometry, batch.customGeometry)) return false;
            if (!textureUrls[0].empty() &&
                !CreateTextureFromStudioUrl(textureUrls[0], batch.texture)) return false;
            if (!textureUrls[1].empty() &&
                !CreateTextureFromStudioUrl(textureUrls[1], batch.normalMapTexture, false)) return false;
            if (!textureUrls[2].empty() &&
                !CreateTextureFromStudioUrl(textureUrls[2], batch.roughnessMapTexture, false)) return false;
            if (!textureUrls[3].empty() &&
                !CreateTextureFromStudioUrl(textureUrls[3], batch.metalnessMapTexture, false)) return false;
            if (!textureUrls[4].empty() &&
                !CreateTextureFromStudioUrl(textureUrls[4], batch.emissiveMapTexture)) return false;
            if (transparent && (batch.normalMapTexture ||
                batch.roughnessMapTexture || batch.metalnessMapTexture)) {
                ++transparentPbrPartCount;
            }

            InstanceData identity{};
            XMStoreFloat4x4(&identity.world, XMMatrixIdentity());
            XMStoreFloat4x4(&identity.normal, XMMatrixIdentity());
            identity.tint = { 1.0f, 1.0f, 1.0f, 1.0f };
            identity.surface = { 1.0f, 0.0f, 0.0f, 0.0f };
            identity.emissive = {};
            D3D11_BUFFER_DESC description{};
            description.ByteWidth = sizeof(InstanceData);
            description.Usage = D3D11_USAGE_IMMUTABLE;
            description.BindFlags = D3D11_BIND_VERTEX_BUFFER;
            D3D11_SUBRESOURCE_DATA data{};
            data.pSysMem = &identity;
            const HRESULT result = device_->CreateBuffer(
                &description, &data, batch.instances.GetAddressOf());
            if (FAILED(result)) {
                ShowFailure(L"Could not allocate a terrain instance buffer.", result);
                return false;
            }
            newBatches.push_back(std::move(batch));
            return true;
        };
        for (auto& [terrainKey, terrainGeometry] : terrainGeometryByTexture) {
            smoothTerrainEdges(terrainGeometry, std::get<1>(terrainKey));
            if (!appendTerrainBatch(
                    std::get<0>(terrainKey), terrainGeometry, false, {})) return false;
        }
        for (auto& [textureUrls, terrainGeometry, center, resolution] : transparentTerrain) {
            smoothTerrainEdges(terrainGeometry, resolution);
            if (!appendTerrainBatch(textureUrls, terrainGeometry, true, center)) return false;
        }
        ComPtr<ID3D11Buffer> transparentBuffer;
        if (!transparentParts.empty()) {
            const size_t byteCount = transparentParts.size() * sizeof(InstanceData);
            if (byteCount > std::numeric_limits<UINT>::max()) {
                ShowFailure(L"The transparent instance buffer exceeds the Direct3D size limit.", E_OUTOFMEMORY);
                return false;
            }
            D3D11_BUFFER_DESC description{};
            description.ByteWidth = static_cast<UINT>(byteCount);
            description.Usage = D3D11_USAGE_DYNAMIC;
            description.BindFlags = D3D11_BIND_VERTEX_BUFFER;
            description.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
            const HRESULT result = device_->CreateBuffer(
                &description, nullptr, transparentBuffer.GetAddressOf());
            if (FAILED(result)) {
                ShowFailure(L"Could not allocate the transparent instance buffer.", result);
                return false;
            }
        }
        output = std::move(newBatches);
        transparentOutput = std::move(transparentParts);
        transparentBufferOutput = std::move(transparentBuffer);
        transparentPbrPartCount_ = transparentPbrPartCount;
        return true;
    }

    void FrameWorld() {
        XMFLOAT3 minimum{
            std::numeric_limits<float>::max(),
            std::numeric_limits<float>::max(),
            std::numeric_limits<float>::max()
        };
        XMFLOAT3 maximum{
            std::numeric_limits<float>::lowest(),
            std::numeric_limits<float>::lowest(),
            std::numeric_limits<float>::lowest()
        };
        for (const ScenePart& part : parts_) {
            float minimumHeight = -0.5f;
            float maximumHeight = 0.5f;
            if (part.shape == Shape::Terrain && !part.terrain.heights.empty()) {
                const auto bounds = std::minmax_element(part.terrain.heights.begin(), part.terrain.heights.end());
                minimumHeight = *bounds.first;
                maximumHeight = *bounds.second;
            }
            const XMMATRIX world = part.hasWorldTransform
                ? XMLoadFloat4x4(&part.worldTransform)
                : XMMatrixScaling(part.size.x, part.size.y, part.size.z) *
                    XMMatrixRotationRollPitchYaw(part.rotation.x, part.rotation.y, part.rotation.z) *
                    XMMatrixTranslation(part.position.x, part.position.y, part.position.z);
            for (float x : { -0.5f, 0.5f }) {
                for (float y : { minimumHeight, maximumHeight }) {
                    for (float z : { -0.5f, 0.5f }) {
                        XMFLOAT3 corner{};
                        XMStoreFloat3(&corner, XMVector3TransformCoord(
                            XMVectorSet(x, y, z, 1.0f), world));
                        minimum.x = std::min(minimum.x, corner.x);
                        minimum.y = std::min(minimum.y, corner.y);
                        minimum.z = std::min(minimum.z, corner.z);
                        maximum.x = std::max(maximum.x, corner.x);
                        maximum.y = std::max(maximum.y, corner.y);
                        maximum.z = std::max(maximum.z, corner.z);
                    }
                }
            }
        }

        const XMFLOAT3 center{
            (minimum.x + maximum.x) * 0.5f,
            (minimum.y + maximum.y) * 0.5f,
            (minimum.z + maximum.z) * 0.5f
        };
        constexpr float pitch = -0.24f;
        const auto fittedDistance = gbcamera::FitDistanceToBounds(
            { { minimum.x, minimum.y, minimum.z }, { maximum.x, maximum.y, maximum.z } },
            static_cast<float>(width_) / static_cast<float>(height_),
            XMConvertToRadians(65.0f),
            pitch);
        if (!fittedDistance) return;
        const float distance = std::clamp(*fittedDistance, 10.0f, 240.0f);
        camera_.position = {
            center.x,
            center.y - std::sin(pitch) * distance,
            center.z - std::cos(pitch) * distance
        };
        camera_.yaw = 0.0f;
        camera_.pitch = pitch;
    }

    void UpdateWindowTitle(int fps) {
        if (fps > 0) lastMeasuredFps_ = fps;
        const size_t texturedBatchCount = static_cast<size_t>(std::count_if(
            batches_.begin(), batches_.end(), [](const DrawBatch& batch) {
                return static_cast<bool>(batch.texture);
            }));
        const size_t normalMappedBatchCount = static_cast<size_t>(std::count_if(
            batches_.begin(), batches_.end(), [](const DrawBatch& batch) {
                return static_cast<bool>(batch.normalMapTexture);
            }));
        const size_t pbrMappedBatchCount = static_cast<size_t>(std::count_if(
            batches_.begin(), batches_.end(), [](const DrawBatch& batch) {
                return static_cast<bool>(batch.roughnessMapTexture) ||
                    static_cast<bool>(batch.metalnessMapTexture) ||
                    static_cast<bool>(batch.emissiveMapTexture);
            }));
        std::wostringstream profileText;
        profileText << std::fixed << std::setprecision(2)
            << L"CPU EMA ms C:" << profileEmaMs_[static_cast<size_t>(ProfileStage::Camera)]
            << L" Lua:" << profileEmaMs_[static_cast<size_t>(ProfileStage::Luau)]
            << L" Dyn:" << profileEmaMs_[static_cast<size_t>(ProfileStage::Dynamic)]
            << L" Submit:" << profileEmaMs_[static_cast<size_t>(ProfileStage::RenderSubmit)]
            << L" Present:" << profileEmaMs_[static_cast<size_t>(ProfileStage::Present)]
            << L" | GPU EMA ms @" << width_ << L"x" << height_ << L" Shadow:"
            << gpuProfileEmaMs_[static_cast<size_t>(GpuProfileStage::Shadow)]
            << L" Scene:" << gpuProfileEmaMs_[static_cast<size_t>(GpuProfileStage::Scene)]
            << L" Resolve:" << gpuProfileEmaMs_[static_cast<size_t>(GpuProfileStage::Resolve)]
            << L" Bloom@" << std::max<UINT>(1, width_ / 2) << L"x"
            << std::max<UINT>(1, height_ / 2) << L":"
            << gpuProfileEmaMs_[static_cast<size_t>(GpuProfileStage::Bloom)]
            << L" Composite:" << gpuProfileEmaMs_[static_cast<size_t>(GpuProfileStage::Composite)]
            << L" Total:" << gpuProfileEmaMs_[static_cast<size_t>(GpuProfileStage::Total)];
        const gbnet::Snapshot network = nativeSession_.GetSnapshot();
        std::wstring networkStatus;
        if (!nativeSessionError_.empty()) {
            networkStatus = L"Multiplayer: " + Utf8ToWideForTitle(nativeSessionError_) + L" — ";
        } else if (!nativeSettingsError_.empty()) {
            networkStatus = L"Settings: " + Utf8ToWideForTitle(nativeSettingsError_) + L" — ";
        } else if (!network.chatError.empty()) {
            networkStatus = L"Multiplayer: " + Utf8ToWideForTitle(network.chatError) + L" — ";
        } else if (network.connecting) {
            networkStatus = L"Connecting multiplayer — ";
        } else if (network.connected) {
            networkStatus = L"Session " + Utf8ToWideForTitle(network.code) +
                L" (" + std::to_wstring(network.players.size()) + L" players) — ";
            if (!network.error.empty()) {
                networkStatus = L"Multiplayer warning: " +
                    Utf8ToWideForTitle(network.error) + L" — " + networkStatus;
            }
            if (!network.messages.empty()) {
                const gbnet::ChatMessage& latest = network.messages.back();
                networkStatus += L"Chat [" + Utf8ToWideForTitle(latest.name) + L"]: " +
                    Utf8ToWideForTitle(latest.text) + L" — ";
            }
        } else if (!network.error.empty()) {
            networkStatus = L"Multiplayer: " + Utf8ToWideForTitle(network.error) + L" — ";
        }
        if (chatInputActive_) {
            networkStatus = L"Chat (Enter sends, Esc cancels): " + chatDraft_ + L" — ";
        }
        std::wstring title = L"GreenBlox Native Engine — " + networkStatus + currentWorldTitle_ +
            L" — " + std::to_wstring(parts_.size()) + L" parts — " +
            std::to_wstring(batches_.size()) + L" shape batches — " +
            L"Visible static instances: " +
            std::to_wstring(visibleStaticInstanceCount_) + L"/" +
            std::to_wstring(totalCullableInstanceCount_) + L" — " +
            std::to_wstring(lighting_.workspaceLightCount) +
            (lighting_.workspaceLightCount == 1 ? L" light — " : L" lights — ") +
            std::to_wstring(lighting_.localShadowLightCount) +
            L" local shadow lights — " +
            std::to_wstring(particleEmitters_.size()) +
            (particleEmitters_.size() == 1
                ? L" particle emitter — "
                : L" particle emitters — ") +
            std::to_wstring(parentedEntityCount_) + L" nested — " +
            std::to_wstring(customModelCount_) +
            (customModelCount_ == 1 ? L" imported model — " : L" imported models — ") +
            std::to_wstring(texturedModelGroupCount_) +
            (texturedModelGroupCount_ == 1 ? L" textured group — " : L" textured groups — ") +
            std::to_wstring(texturedBatchCount) +
            (texturedBatchCount == 1 ? L" textured batch — " : L" textured batches — ") +
            std::to_wstring(normalMappedBatchCount) +
            (normalMappedBatchCount == 1 ? L" normal-mapped batch — " : L" normal-mapped batches — ") +
            std::to_wstring(pbrMappedBatchCount) +
            (pbrMappedBatchCount == 1 ? L" PBR-mapped batch — " : L" PBR-mapped batches — ") +
            std::to_wstring(transparentPbrPartCount_) +
            (transparentPbrPartCount_ == 1
                ? L" transparent PBR part — "
                : L" transparent PBR parts — ") +
            (lighting_.avatarEquipment.items.empty()
                ? L""
                : L"Avatar equipment: " +
                    std::to_wstring(lighting_.avatarEquipment.items.size()) + L" items — ") +
            (avatarEquipmentMaterialSectionCount_ == 0
                ? L""
                : L"Avatar material sections: " +
                    std::to_wstring(avatarEquipmentMaterialSectionCount_) + L" — ") +
            (avatarEquipmentWarnings_.empty()
                ? L""
                : L"Avatar equipment warnings: " +
                    std::to_wstring(avatarEquipmentWarnings_.size()) + L" — ") +
            (lighting_.shadowsEnabled ? L"sun shadows — " : L"shadows off — ") +
            (skyboxTexture_ ? L"panoramic sky — " : L"flat sky — ") +
            (textureWarningCount_ > 0
                ? L"texture warnings: " + std::to_wstring(textureWarningCount_) + L" — "
                : L"") +
            std::to_wstring(terrainColliderCount_) +
            (terrainColliderCount_ == 1 ? L" terrain collider — " : L" terrain colliders — ") +
            std::to_wstring(modelColliderBoxCount_) +
            L" imported model collision boxes — " +
            std::to_wstring(gameplayTriggers_.size()) + L" gameplay triggers — " +
            (dynamicBodies_.empty()
                ? L""
                : L"Dynamic bodies: " + std::to_wstring(dynamicBodies_.size()) + L" — ") +
            (collisionDebug_ ? L"Collision debug ON (F3) — " : L"Collision debug F3 — ") +
            L"Coins: " + std::to_wstring(coins_) + L" — Deaths: " + std::to_wstring(deaths_) + L" — Stage " +
            std::to_wstring(stage_) + (won_ ? L" — Won — " : L" — ") +
            (luaScriptExecutedCount_ + luaScriptFailedCount_ + luaScriptSkippedCount_ > 0 ||
                luaSession_.IsStarted()
                ? L"Lua: " + std::to_wstring(luaScriptExecutedCount_) + L" run, " +
                    std::to_wstring(luaScriptFailedCount_) + L" failed, " +
                    std::to_wstring(luaScriptSkippedCount_) + L" skipped, " +
                    std::to_wstring(luaCreatedPartCount_) + L" Lua parts, Heartbeat: " +
                    std::to_wstring(luaHeartbeatCallbacksRun_) + L" callbacks, " +
                    std::to_wstring(luaHeartbeatFailedCount_) + L" failed — "
                : L"") +
            profileText.str() + L" — " +
            (playerMode_ ? L"Player mode — " : L"Free camera — ") +
            (fps > 0 ? std::to_wstring(fps) + L" FPS" : L"measuring FPS");
        if (collisionDebug_ && !player_.BodyImpulses().empty()) {
            float totalPushImpulse = 0.0f;
            for (const gbphysics::BodyImpulse& impulse : player_.BodyImpulses()) {
                totalPushImpulse += std::sqrt(
                    impulse.impulse.x * impulse.impulse.x +
                    impulse.impulse.y * impulse.impulse.y +
                    impulse.impulse.z * impulse.impulse.z);
            }
            if (std::isfinite(totalPushImpulse)) {
                title += L" — Player push J:" +
                    std::to_wstring(totalPushImpulse);
            }
        }
        wchar_t physicsDiagnostics[2]{};
        if (playerMode_ && GetEnvironmentVariableW(
                L"GREENBLOX_NATIVE_PHYSICS_DIAGNOSTICS",
                physicsDiagnostics, static_cast<DWORD>(std::size(physicsDiagnostics))) > 0) {
            float terrainHeight = 0.0f;
            const bool hasTerrainHeight = collisionWorld_.SampleTerrainHeight(
                player_.position.x, player_.position.z, terrainHeight);
            std::wostringstream diagnostics;
            diagnostics << std::fixed << std::setprecision(2)
                << L" | Player (" << player_.position.x << L", "
                << player_.position.y << L", " << player_.position.z
                << L") grounded=" << (player_.grounded ? 1 : 0)
                << L" terrain=";
            if (hasTerrainHeight) diagnostics << terrainHeight;
            else diagnostics << L"none";
            title += diagnostics.str();
        }
        SetWindowTextW(window_, title.c_str());
    }

    void AdjustMenuSetting(int item, int direction) {
        bool changed = true;
        switch (item) {
        case 6:
            shadowsPreferenceEnabled_ = !shadowsPreferenceEnabled_;
            lighting_.shadowsEnabled =
                shadowsPreferenceEnabled_ && graphicsQuality_ >= 3;
            shadowDirty_ = true;
            break;
        case 7:
            showFps_ = !showFps_;
            break;
        case 8:
            nativeSensitivity_ = std::clamp(
                nativeSensitivity_ + static_cast<float>(direction) * 0.0002f,
                0.0006f, 0.0042f);
            break;
        default:
            changed = false;
            break;
        }
        if (changed) SaveNativeSettings();
    }

    bool DrawHud(FXMMATRIX viewProjection) {
        if (!hudRenderTarget_ || !playerMode_ || studioEditorMode_) return true;
        context_->OMSetRenderTargets(0, nullptr, nullptr);
        hudRenderTarget_->BeginDraw();
        hudRenderTarget_->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
        HRESULT textRenderError = S_OK;
        constexpr std::array<float, 7> fontSizes{
            11.0f, 12.0f, 13.0f, 14.0f, 15.0f, 18.0f, 20.0f
        };

        const auto text = [&](std::wstring_view value, D2D1_RECT_F bounds,
                              ID2D1Brush* brush, float size = 15.0f,
                              DWRITE_TEXT_ALIGNMENT alignment = DWRITE_TEXT_ALIGNMENT_LEADING) {
            if (value.empty() || FAILED(textRenderError)) return;
            const auto font = std::find(fontSizes.begin(), fontSizes.end(), size);
            const size_t fontIndex = font == fontSizes.end()
                ? 4 : static_cast<size_t>(std::distance(fontSizes.begin(), font));
            IDWriteTextFormat* format = hudTextFormats_[fontIndex].Get();
            textRenderError = format->SetTextAlignment(alignment);
            if (FAILED(textRenderError)) return;
            hudRenderTarget_->DrawText(
                value.data(), static_cast<UINT32>(value.size()), format,
                &bounds, brush, D2D1_DRAW_TEXT_OPTIONS_CLIP);
        };
        const auto panel = [&](D2D1_RECT_F bounds, ID2D1Brush* brush = nullptr) {
            const D2D1_ROUNDED_RECT rounded = D2D1::RoundedRect(bounds, 9.0f, 9.0f);
            hudRenderTarget_->FillRoundedRectangle(
                &rounded, brush ? brush : hudPanelBrush_.Get());
            hudRenderTarget_->DrawRoundedRectangle(
                &rounded, hudBorderBrush_.Get(), 1.0f);
        };
        const auto endDraw = [&]() {
            const HRESULT drawResult = hudRenderTarget_->EndDraw();
            const HRESULT result = FAILED(textRenderError) ? textRenderError : drawResult;
            if (FAILED(result)) {
                ShowFailure(L"Native Engine HUD rendering failed.", result);
                return false;
            }
            return true;
        };
        const float windowWidth = static_cast<float>(width_);
        const float windowHeight = static_cast<float>(height_);
        const gbnet::Snapshot network = nativeSession_.GetSnapshot();
        if (network.connected) {
            const int64_t nowMilliseconds = std::chrono::duration_cast<
                std::chrono::milliseconds>(
                    std::chrono::system_clock::now().time_since_epoch()).count();
            const auto normalizeChatTimestamp = [](int64_t timestamp) {
                return timestamp > 0 && timestamp < 100000000000LL
                    ? timestamp * 1000 : timestamp;
            };
            using ChatBubble = std::pair<std::string_view, int64_t>;
            std::unordered_map<uint64_t, std::vector<ChatBubble>> chatBubblesByUser;
            for (const gbnet::ChatMessage& message : network.messages) {
                const int64_t createdAt = normalizeChatTimestamp(message.createdAt);
                const int64_t age = nowMilliseconds - createdAt;
                if (createdAt <= 0 || age < -2000 || age > 10000) continue;
                chatBubblesByUser[message.userId].emplace_back(message.text, createdAt);
            }
            if (!localChatBubbleText_.empty() &&
                nowMilliseconds - localChatBubbleCreatedAt_ <= 10000) {
                auto& localBubbles = chatBubblesByUser[network.userId];
                const bool alreadyReceived = std::any_of(
                    localBubbles.begin(), localBubbles.end(),
                    [&](const ChatBubble& bubble) {
                        const int64_t earliest = std::min(
                            bubble.second, localChatBubbleCreatedAt_);
                        const int64_t latest = std::max(
                            bubble.second, localChatBubbleCreatedAt_);
                        return bubble.first == localChatBubbleText_ &&
                            latest - earliest <= 3000;
                    });
                if (!alreadyReceived) {
                    localBubbles.emplace_back(
                        localChatBubbleText_, localChatBubbleCreatedAt_);
                }
            }
            for (auto& [userId, messages] : chatBubblesByUser) {
                static_cast<void>(userId);
                std::stable_sort(messages.begin(), messages.end(),
                    [](const ChatBubble& left, const ChatBubble& right) {
                        return left.second < right.second;
                    });
                if (messages.size() > 3) {
                    messages.erase(messages.begin(), messages.end() - 3);
                }
            }

            const auto projectPoint = [&](float x, float y, float z,
                                          D2D1_POINT_2F& point,
                                          float* depth = nullptr) {
                const XMVECTOR clip = XMVector4Transform(
                    XMVectorSet(x, y, z, 1.0f), viewProjection);
                XMFLOAT4 projected{};
                XMStoreFloat4(&projected, clip);
                if (!std::isfinite(projected.x) || !std::isfinite(projected.y) ||
                    !std::isfinite(projected.z) || !std::isfinite(projected.w) ||
                    projected.w <= 0.001f) {
                    return false;
                }
                const float ndcX = projected.x / projected.w;
                const float ndcY = projected.y / projected.w;
                const float ndcZ = projected.z / projected.w;
                if (ndcX < -1.0f || ndcX > 1.0f ||
                    ndcY < -1.0f || ndcY > 1.0f ||
                    ndcZ < 0.0f || ndcZ > 1.0f) {
                    return false;
                }
                point = {
                    (ndcX * 0.5f + 0.5f) * windowWidth,
                    (0.5f - ndcY * 0.5f) * windowHeight
                };
                if (depth) *depth = projected.w;
                return true;
            };
            const auto isOccluded = [&](float x, float y, float z) {
                const gbphysics::Vec3 origin{
                    camera_.position.x, camera_.position.y, camera_.position.z
                };
                const gbphysics::Vec3 target{ x, y, z };
                return gbphysics::LineOfSightBlocked(
                    nameOcclusionWorld_, &dynamicBodyCollisionWorld_,
                    origin, target);
            };
            const auto drawChatBubble = [&](std::string_view messageText,
                                            int64_t createdAt,
                                            float x, float y, float z,
                                            float stackOffset) -> float {
                createdAt = normalizeChatTimestamp(createdAt);
                const int64_t age = nowMilliseconds - createdAt;
                constexpr int64_t bubbleLifetimeMilliseconds = 10000;
                if (createdAt <= 0 || age < -2000 ||
                    age > bubbleLifetimeMilliseconds) {
                    return 0.0f;
                }

                D2D1_POINT_2F anchor{};
                if (!projectPoint(x, y, z, anchor) || isOccluded(x, y, z)) return 0.0f;
                const std::wstring content = Utf8ToWideForTitle(messageText);
                const float bubbleWidth = std::clamp(
                    34.0f + static_cast<float>(content.size()) * 7.2f,
                    116.0f, 320.0f);
                const size_t charactersPerLine = std::max<size_t>(
                    1, static_cast<size_t>((bubbleWidth - 26.0f) / 7.5f));
                const size_t lineCount = std::clamp<size_t>(
                    (content.size() + charactersPerLine - 1) / charactersPerLine,
                    1, 6);
                const float bubbleHeight =
                    16.0f + static_cast<float>(lineCount) * 18.0f;
                const float left = std::clamp(
                    anchor.x - bubbleWidth * 0.5f,
                    4.0f, std::max(4.0f, windowWidth - bubbleWidth - 4.0f));
                const float bottom = anchor.y - 9.0f - stackOffset;
                const D2D1_RECT_F bubble{
                    left, bottom - bubbleHeight, left + bubbleWidth, bottom
                };
                if (bubble.top < 4.0f || bubble.bottom > windowHeight) return 0.0f;

                const float opacity = std::clamp(
                    static_cast<float>(bubbleLifetimeMilliseconds - age) / 2000.0f,
                    0.0f, 1.0f);
                hudBubbleBrush_->SetOpacity(opacity);
                hudBubbleTextBrush_->SetOpacity(opacity);
                const D2D1_ROUNDED_RECT roundedBubble =
                    D2D1::RoundedRect(bubble, 12.0f, 12.0f);
                hudRenderTarget_->FillRoundedRectangle(
                    &roundedBubble, hudBubbleBrush_.Get());
                text(content,
                     { bubble.left + 12.0f, bubble.top + 6.0f,
                       bubble.right - 12.0f, bubble.bottom - 6.0f },
                     hudBubbleTextBrush_.Get(), 14.0f, DWRITE_TEXT_ALIGNMENT_CENTER);
                hudBubbleBrush_->SetOpacity(1.0f);
                hudBubbleTextBrush_->SetOpacity(1.0f);
                return bubbleHeight;
            };
            const auto drawPlayerName = [&](const gbnet::PlayerState& player,
                                            float x, float y, float z) {
                if (player.name.empty()) return;

                D2D1_POINT_2F anchor{};
                float depth = 0.0f;
                if (!projectPoint(x, y + 1.18f, z, anchor, &depth) ||
                    isOccluded(x, y + 1.18f, z)) {
                    return;
                }
                const std::wstring name = Utf8ToWideForTitle(player.name);
                const float fontSize = std::clamp(150.0f / depth, 8.0f, 20.0f);
                const auto nameFont = std::min_element(
                    fontSizes.begin(), fontSizes.end(),
                    [fontSize](float left, float right) {
                        return std::abs(left - fontSize) < std::abs(right - fontSize);
                    });
                IDWriteTextFormat* nameFormat =
                    hudNameTextFormats_[static_cast<size_t>(
                        std::distance(fontSizes.begin(), nameFont))].Get();
                textRenderError = nameFormat->SetTextAlignment(
                    DWRITE_TEXT_ALIGNMENT_CENTER);
                if (FAILED(textRenderError)) return;

                const float halfWidth = std::clamp(
                    static_cast<float>(name.size()) * *nameFont * 0.36f + 4.0f,
                    18.0f, 82.0f);
                const D2D1_RECT_F bounds{
                    anchor.x - halfWidth, anchor.y - *nameFont - 5.0f,
                    anchor.x + halfWidth, anchor.y + 2.0f
                };
                if (bounds.left < 2.0f || bounds.right > windowWidth - 2.0f ||
                    bounds.top < 2.0f || bounds.bottom > windowHeight) {
                    return;
                }
                const auto drawNameText = [&](float offsetX, float offsetY,
                                              ID2D1Brush* brush) {
                    const D2D1_RECT_F textBounds = D2D1::RectF(
                        bounds.left + offsetX, bounds.top + offsetY,
                        bounds.right + offsetX, bounds.bottom + offsetY);
                    hudRenderTarget_->DrawText(
                        name.data(), static_cast<UINT32>(name.size()),
                        nameFormat, &textBounds,
                        brush, D2D1_DRAW_TEXT_OPTIONS_CLIP);
                };
                drawNameText(-1.0f, 0.0f, hudNameOutlineBrush_.Get());
                drawNameText(1.0f, 0.0f, hudNameOutlineBrush_.Get());
                drawNameText(0.0f, -1.0f, hudNameOutlineBrush_.Get());
                drawNameText(0.0f, 1.0f, hudNameOutlineBrush_.Get());
                drawNameText(0.0f, 0.0f, hudTextBrush_.Get());

                const auto chat = chatBubblesByUser.find(player.userId);
                if (chat != chatBubblesByUser.end()) {
                    float stackOffset = 0.0f;
                    for (auto bubble = chat->second.rbegin();
                         bubble != chat->second.rend(); ++bubble) {
                        const float bubbleHeight = drawChatBubble(
                            bubble->first, bubble->second,
                            x, y + 1.85f, z, stackOffset);
                        if (bubbleHeight <= 0.0f) break;
                        stackOffset += bubbleHeight + 5.0f;
                    }
                }
            };

            if (cameraFollowCurrentDistance_ > 0.35f) {
                const auto localPlayer = std::find_if(
                    network.players.begin(), network.players.end(),
                    [&network](const gbnet::PlayerState& player) {
                        return player.userId == network.userId;
                    });
                if (localPlayer != network.players.end()) {
                    drawPlayerName(
                        *localPlayer,
                        player_.position.x,
                        player_.position.y -
                            (player_.IsSitting() ? gbavatar::kSittingRenderOffsetY : 0.0f),
                        player_.position.z);
                }
            }
            for (const gbnet::PlayerState& player : network.players) {
                if (player.userId == network.userId) continue;
                float x = player.x;
                float y = player.y;
                float z = player.z;
                const auto animation = remoteAvatarAnimations_.find(player.userId);
                if (animation != remoteAvatarAnimations_.end()) {
                    const auto transform = animation->second.RenderTransform();
                    x = transform.x;
                    y = transform.y;
                    z = transform.z;
                    if (animation->second.IsSitting()) {
                        y -= gbavatar::kSittingRenderOffsetY;
                    }
                }
                drawPlayerName(player, x, y, z);
            }
        }
        if (g_externalHudEnabled) return endDraw();

        if (showFps_ && lastMeasuredFps_ > 0) {
            const std::wstring fpsLabel = std::to_wstring(lastMeasuredFps_) + L" FPS";
            D2D1_RECT_F fpsBadge{
                windowWidth - 112.0f, windowHeight - 42.0f,
                windowWidth - 16.0f, windowHeight - 12.0f
            };
            panel(fpsBadge);
            text(fpsLabel,
                 { fpsBadge.left + 8.0f, fpsBadge.top + 4.0f,
                   fpsBadge.right - 8.0f, fpsBadge.bottom - 3.0f },
                 hudTextBrush_.Get(), 12.0f, DWRITE_TEXT_ALIGNMENT_CENTER);
        }

        const auto chromeButton = [&](float x) {
            const D2D1_ROUNDED_RECT button = D2D1::RoundedRect(
                D2D1::RectF(x, 16.0f, x + 36.0f, 52.0f), 18.0f, 18.0f);
            hudRenderTarget_->FillRoundedRectangle(&button, hudButtonBrush_.Get());
            hudRenderTarget_->DrawRoundedRectangle(&button, hudBorderBrush_.Get(), 1.0f);
        };
        chromeButton(16.0f);
        if (network.connected) chromeButton(60.0f);
        chromeButton(windowWidth - 52.0f);
        for (int line = 0; line < 3; ++line) {
            const float y = 27.0f + static_cast<float>(line) * 7.0f;
            hudRenderTarget_->DrawLine(
                D2D1::Point2F(25.0f, y), D2D1::Point2F(43.0f, y),
                hudTextBrush_.Get(), 2.0f);
            hudRenderTarget_->FillEllipse(
                D2D1::Ellipse(D2D1::Point2F(windowWidth - 41.0f + line * 7.0f, 34.0f), 1.7f, 1.7f),
                hudTextBrush_.Get());
        }
        if (network.connected) {
            D2D1_ROUNDED_RECT chatGlyph = D2D1::RoundedRect(
                D2D1::RectF(69.0f, 25.0f, 87.0f, 40.0f), 4.0f, 4.0f);
            hudRenderTarget_->DrawRoundedRectangle(&chatGlyph, hudTextBrush_.Get(), 2.0f);
            hudRenderTarget_->DrawLine(
                D2D1::Point2F(72.0f, 39.0f), D2D1::Point2F(70.0f, 44.0f),
                hudTextBrush_.Get(), 2.0f);
        }

        if (network.connected && !network.players.empty()) {
            std::vector<const gbnet::PlayerState*> players;
            players.reserve(network.players.size());
            for (const gbnet::PlayerState& player : network.players) {
                players.push_back(&player);
            }
            std::sort(players.begin(), players.end(),
                [](const gbnet::PlayerState* left, const gbnet::PlayerState* right) {
                    if (left->coins != right->coins) return left->coins > right->coins;
                    if (left->stage != right->stage) return left->stage > right->stage;
                    return left->name < right->name;
                });
            const size_t visiblePlayers = std::min<size_t>(players.size(), 6);
            const auto localPlayer = std::find_if(
                players.begin(), players.end(), [&network](const gbnet::PlayerState* player) {
                    return player->userId == network.userId;
                });
            const bool pinLocalPlayer = localPlayer != players.end() &&
                static_cast<size_t>(std::distance(players.begin(), localPlayer)) >= visiblePlayers;
            constexpr float leaderboardRowHeight = 42.0f;
            const float leaderboardWidth = std::min(232.0f, windowWidth - 36.0f);
            const float leaderboardHeight = leaderboardCollapsed_
                ? 38.0f
                : 44.0f + static_cast<float>(visiblePlayers) * leaderboardRowHeight +
                    (pinLocalPlayer ? leaderboardRowHeight : 0.0f) +
                    (network.code.empty() ? 0.0f : 28.0f);
            D2D1_RECT_F leaderboard{
                windowWidth - leaderboardWidth - 16.0f, 64.0f,
                windowWidth - 16.0f, 64.0f + leaderboardHeight
            };
            panel(leaderboard);
            text(L"Лидеры  ·  " + std::to_wstring(players.size()),
                 { leaderboard.left + 10.0f, leaderboard.top + 7.0f,
                   leaderboard.right - 10.0f, leaderboard.top + 31.0f },
                 hudAccentBrush_.Get(), 12.0f);
            for (size_t index = 0; !leaderboardCollapsed_ && index < visiblePlayers; ++index) {
                const gbnet::PlayerState& player = *players[index];
                const float rowTop = leaderboard.top + 38.0f +
                    static_cast<float>(index) * leaderboardRowHeight;
                text(std::to_wstring(index + 1),
                     { leaderboard.left + 8.0f, rowTop + 1.0f,
                       leaderboard.left + 25.0f, rowTop + 19.0f },
                     hudAccentBrush_.Get(), 11.0f, DWRITE_TEXT_ALIGNMENT_CENTER);
                const std::wstring name = Utf8ToWideForTitle(player.name);
                text(name, { leaderboard.left + 30.0f, rowTop,
                             leaderboard.right - 8.0f, rowTop + 19.0f },
                     player.userId == network.userId
                         ? hudAccentBrush_.Get() : hudTextBrush_.Get(), 12.0f);
                std::wstring stats = L"Монеты " + std::to_wstring(std::max(0, player.coins)) +
                    L"  ·  Смерти " + std::to_wstring(std::max(0, player.deaths));
                if (player.stage > 0) stats += L"  ·  " + std::to_wstring(player.stage);
                text(stats,
                     { leaderboard.left + 30.0f, rowTop + 18.0f,
                       leaderboard.right - 8.0f, rowTop + 40.0f },
                     hudTextBrush_.Get(), 11.0f);
            }
            if (!leaderboardCollapsed_ && pinLocalPlayer) {
                const gbnet::PlayerState& player = **localPlayer;
                const float rowTop = leaderboard.top + 38.0f +
                    static_cast<float>(visiblePlayers) * leaderboardRowHeight;
                text(L"…",
                     { leaderboard.left + 8.0f, rowTop - 2.0f, leaderboard.right - 8.0f, rowTop + 6.0f },
                     hudTextBrush_.Get(), 11.0f, DWRITE_TEXT_ALIGNMENT_CENTER);
                text(std::to_wstring(static_cast<size_t>(
                         std::distance(players.begin(), localPlayer)) + 1),
                     { leaderboard.left + 8.0f, rowTop + 3.0f,
                       leaderboard.left + 25.0f, rowTop + 20.0f },
                     hudAccentBrush_.Get(), 11.0f, DWRITE_TEXT_ALIGNMENT_CENTER);
                text(Utf8ToWideForTitle(player.name),
                     { leaderboard.left + 30.0f, rowTop + 2.0f,
                       leaderboard.right - 8.0f, rowTop + 20.0f },
                     hudAccentBrush_.Get(), 12.0f);
                text(L"Монеты " + std::to_wstring(std::max(0, player.coins)) +
                         L"  ·  Смерти " + std::to_wstring(std::max(0, player.deaths)),
                     { leaderboard.left + 30.0f, rowTop + 19.0f,
                       leaderboard.right - 8.0f, rowTop + 40.0f },
                     hudTextBrush_.Get(), 11.0f);
            }
            if (!leaderboardCollapsed_ && !network.code.empty()) {
                std::wstring codeLabel = L"Код  " + Utf8ToWideForTitle(network.code);
                if (Clock::now() < sessionCodeCopiedUntil_) codeLabel = L"Скопировано";
                text(codeLabel,
                     { leaderboard.left + 10.0f, leaderboard.bottom - 24.0f,
                       leaderboard.right - 10.0f, leaderboard.bottom - 4.0f },
                     hudAccentBrush_.Get(), 11.0f);
            }
        }

        if (chatOverlayOpen_ && network.connected) {
            const size_t messageCount = std::min<size_t>(network.messages.size(), 8);
            const float chatHeight = std::min(360.0f, 120.0f + static_cast<float>(messageCount) * 24.0f);
            D2D1_RECT_F chat{
                16.0f, 72.0f,
                std::min(366.0f, windowWidth - 16.0f),
                72.0f + chatHeight
            };
            panel(chat);
            text(L"Чат",
                 { chat.left + 14.0f, chat.top + 8.0f, chat.right - 52.0f, chat.top + 30.0f },
                 hudAccentBrush_.Get(), 12.0f);
            text(L"×",
                 { chat.right - 38.0f, chat.top + 5.0f, chat.right - 10.0f, chat.top + 31.0f },
                 hudTextBrush_.Get(), 18.0f, DWRITE_TEXT_ALIGNMENT_CENTER);
            const size_t firstMessage = network.messages.size() - messageCount;
            for (size_t index = 0; index < messageCount; ++index) {
                const gbnet::ChatMessage& message = network.messages[firstMessage + index];
                std::wstring line = Utf8ToWideForTitle(message.name) + L": " +
                    Utf8ToWideForTitle(message.text);
                text(line, { chat.left + 14.0f, chat.top + 36.0f +
                                 static_cast<float>(index) * 24.0f,
                             chat.right - 12.0f, chat.top + 59.0f +
                                 static_cast<float>(index) * 24.0f },
                     hudTextBrush_.Get(), 12.0f);
            }
            D2D1_RECT_F input{
                chat.left + 10.0f, chat.bottom - 48.0f,
                chat.right - 10.0f, chat.bottom - 10.0f
            };
            panel(input);
            std::wstring inputLabel = L"Нажмите /, чтобы написать";
            if (chatInputActive_) inputLabel = L"> " + chatDraft_;
            text(inputLabel,
                 { input.left + 12.0f, input.top + 7.0f,
                   input.right - 10.0f, input.bottom - 5.0f },
                 hudTextBrush_.Get(), 12.0f);
            if (network.messages.empty()) {
                text(L"Сообщений пока нет",
                     { chat.left + 14.0f, chat.top + 40.0f,
                       chat.right - 12.0f, chat.top + 65.0f },
                     hudTextBrush_.Get(), 12.0f);
            }
        }

        if (menuOpen_) {
            const D2D1_RECT_F overlayBounds =
                D2D1::RectF(0.0f, 0.0f, windowWidth, windowHeight);
            hudRenderTarget_->FillRectangle(
                &overlayBounds, hudDimBrush_.Get());
            const float panelWidth = std::min(780.0f, windowWidth - 32.0f);
            const float panelHeight = std::min(580.0f, windowHeight - 32.0f);
            const float left = (windowWidth - panelWidth) * 0.5f;
            const float top = (windowHeight - panelHeight) * 0.5f;
            const float centerX = left + panelWidth * 0.5f;
            D2D1_RECT_F menuPanel{
                left, top, left + panelWidth, top + panelHeight
            };
            panel(menuPanel);
            const gbnet::Snapshot menuNetwork = network;
            const std::vector<int> tabs = VisibleMenuTabs();
            constexpr std::array<std::wstring_view, 8> labels{
                L"Игроки", L"Образ", L"Мир", L"Модули",
                L"Чат", L"Голос", L"Настройки", L"Справка"
            };
            const float tabWidth = panelWidth / static_cast<float>(tabs.size());
            for (size_t index = 0; index < tabs.size(); ++index) {
                const int tabId = tabs[index];
                const float tabLeft = left + static_cast<float>(index) * tabWidth;
                if (tabId == menuPage_) {
                    D2D1_RECT_F activeTab{
                        tabLeft + 1.0f, top + 1.0f, tabLeft + tabWidth - 1.0f, top + 78.0f
                    };
                    hudRenderTarget_->FillRectangle(&activeTab, hudButtonBrush_.Get());
                    D2D1_RECT_F underline{
                        tabLeft + 8.0f, top + 76.0f, tabLeft + tabWidth - 8.0f, top + 79.0f
                    };
                    hudRenderTarget_->FillRectangle(&underline, hudAccentBrush_.Get());
                }
                text(labels[static_cast<size_t>(tabId)],
                     { tabLeft + 2.0f, top + 27.0f, tabLeft + tabWidth - 2.0f, top + 57.0f },
                     tabId == menuPage_ ? hudTextBrush_.Get() : hudAccentBrush_.Get(),
                     13.0f, DWRITE_TEXT_ALIGNMENT_CENTER);
            }

            const float bodyTop = top + 94.0f;
            const float bodyBottom = top + panelHeight - 78.0f;
            if (menuPage_ == 6) {
                const std::array<std::pair<std::wstring_view, std::wstring>, 11> settings{{
                    { L"Режим графики", L"Недоступно в Native Engine" },
                    { L"Качество графики", L"Недоступно в Native Engine" },
                    { L"Режим камеры", L"Недоступно в Native Engine" },
                    { L"Схема управления", L"Недоступно в Native Engine" },
                    { L"Громкость", L"Недоступно в Native Engine" },
                    { L"Полноэкранный режим", L"Недоступно в Native Engine" },
                    { L"Тени", lighting_.shadowsEnabled ? L"Включены" : L"Выключены" },
                    { L"Показывать FPS", showFps_ ? L"Включено" : L"Выключено" },
                    { L"Чувствительность камеры",
                      std::to_wstring(static_cast<int>(std::lround(
                          (nativeSensitivity_ - 0.0006f) / (0.0042f - 0.0006f) * 100.0f))) + L"%" },
                    { L"Без звука", L"Недоступно в Native Engine" },
                    { L"Язык", L"Недоступно в Native Engine" }
                }};
                for (size_t index = 0; index < settings.size(); ++index) {
                    const float rowTop = bodyTop + static_cast<float>(index) * 32.0f;
                    D2D1_RECT_F row{
                        left + 18.0f, rowTop, left + panelWidth - 18.0f, rowTop + 28.0f
                    };
                    panel(row, static_cast<int>(index) == selectedMenuItem_
                        ? hudButtonBrush_.Get() : hudPanelBrush_.Get());
                    text(settings[index].first,
                         { row.left + 12.0f, row.top + 3.0f,
                           centerX - 8.0f, row.bottom - 2.0f },
                         hudTextBrush_.Get(), 13.0f);
                    text(settings[index].second,
                         { centerX + 8.0f, row.top + 3.0f,
                           row.right - 12.0f, row.bottom - 2.0f },
                         index == 6 || index == 7 || index == 8
                             ? hudAccentBrush_.Get() : hudTextBrush_.Get(),
                         12.0f, DWRITE_TEXT_ALIGNMENT_TRAILING);
                }
                const int elapsedSeconds = static_cast<int>(gameplayElapsed_);
                const std::wstring elapsed = std::to_wstring(elapsedSeconds / 60) + L":" +
                    (elapsedSeconds % 60 < 10 ? L"0" : L"") +
                    std::to_wstring(elapsedSeconds % 60);
                text(L"FPS " + std::to_wstring(lastMeasuredFps_) +
                         L"  ·  Parts " + std::to_wstring(parts_.size()) +
                         L"  ·  Time " + elapsed,
                     { left + 22.0f, bodyBottom - 26.0f, left + panelWidth - 22.0f, bodyBottom },
                     hudTextBrush_.Get(), 12.0f);
            } else if (menuPage_ == 0) {
                if (!menuNetwork.connected || menuNetwork.players.empty()) {
                    text(L"В этой сессии нет других игроков.",
                         { left + 24.0f, bodyTop + 4.0f, left + panelWidth - 24.0f, bodyTop + 38.0f },
                         hudTextBrush_.Get(), 14.0f);
                } else {
                    std::vector<const gbnet::PlayerState*> players;
                    for (const gbnet::PlayerState& player : menuNetwork.players) {
                        players.push_back(&player);
                    }
                    std::sort(players.begin(), players.end(),
                        [&menuNetwork](const gbnet::PlayerState* a, const gbnet::PlayerState* b) {
                            const bool aIsLocal = a->userId == menuNetwork.userId;
                            const bool bIsLocal = b->userId == menuNetwork.userId;
                            if (aIsLocal != bIsLocal) return aIsLocal;
                            if (a->coins != b->coins) return a->coins > b->coins;
                            if (a->stage != b->stage) return a->stage > b->stage;
                            return a->name < b->name;
                        });
                    const size_t visible = std::min<size_t>(
                        players.size(), static_cast<size_t>(std::max(1.0f, (bodyBottom - bodyTop) / 46.0f)));
                    for (size_t index = 0; index < visible; ++index) {
                        const gbnet::PlayerState& player = *players[index];
                        const float rowTop = bodyTop + static_cast<float>(index) * 46.0f;
                        D2D1_RECT_F row{
                            left + 18.0f, rowTop, left + panelWidth - 18.0f, rowTop + 40.0f
                        };
                        panel(row);
                        text(std::to_wstring(index + 1) + L". " + Utf8ToWideForTitle(player.name),
                             { row.left + 12.0f, row.top + 4.0f, row.right - 250.0f, row.bottom - 3.0f },
                             player.userId == menuNetwork.userId
                                 ? hudAccentBrush_.Get() : hudTextBrush_.Get(), 13.0f);
                        text(L"Монеты " + std::to_wstring(player.coins) +
                                 L"  ·  Смерти " + std::to_wstring(player.deaths) +
                                 L"  ·  Этап " + std::to_wstring(player.stage),
                             { row.right - 248.0f, row.top + 4.0f, row.right - 12.0f, row.bottom - 3.0f },
                             hudTextBrush_.Get(), 12.0f, DWRITE_TEXT_ALIGNMENT_TRAILING);
                    }
                }
            } else if (menuPage_ == 4 && menuNetwork.connected) {
                const size_t count = std::min<size_t>(menuNetwork.messages.size(), 8);
                const size_t first = menuNetwork.messages.size() - count;
                for (size_t index = 0; index < count; ++index) {
                    const gbnet::ChatMessage& message = menuNetwork.messages[first + index];
                    const float rowTop = bodyTop + static_cast<float>(index) * 35.0f;
                    text(Utf8ToWideForTitle(message.name) + L": " +
                             Utf8ToWideForTitle(message.text),
                         { left + 22.0f, rowTop, left + panelWidth - 22.0f, rowTop + 30.0f },
                         hudTextBrush_.Get(), 13.0f);
                }
                D2D1_RECT_F input{
                    left + 18.0f, bodyBottom - 42.0f, left + panelWidth - 18.0f, bodyBottom - 2.0f
                };
                panel(input);
                text(chatInputActive_ ? L"> " + chatDraft_ : L"Нажмите здесь, чтобы написать сообщение",
                     { input.left + 12.0f, input.top + 7.0f, input.right - 12.0f, input.bottom - 4.0f },
                     hudTextBrush_.Get(), 13.0f);
            } else {
                std::wstring message;
                if (menuPage_ == 1) message = L"Редактор внешности пока недоступен в Native Engine.";
                else if (menuPage_ == 2) message = L"Дерево мира пока недоступно в Native Engine.";
                else if (menuPage_ == 3) message = L"Управление модулями пока недоступно в Native Engine.";
                else if (menuPage_ == 5) message = L"Голосовой чат пока недоступен в Native Engine.";
                else if (menuPage_ == 7) message =
                    L"WASD / стрелки — движение   ·   Мышь — обзор   ·   Space — прыжок   ·   Shift — бег";
                else message = L"Нет данных для этой вкладки.";
                text(message,
                     { left + 24.0f, bodyTop + 4.0f, left + panelWidth - 24.0f, bodyTop + 74.0f },
                     hudTextBrush_.Get(), 14.0f);
            }

            const float footerTop = top + panelHeight - 68.0f;
            const std::array<std::wstring_view, 4> footerLabels{
                L"Выйти  (L)", L"Респаун  (R)", L"Сбросить прогресс", L"Продолжить  (Esc)"
            };
            for (size_t index = 0; index < footerLabels.size(); ++index) {
                const float buttonWidth = panelWidth / 4.0f;
                D2D1_RECT_F button{
                    left + static_cast<float>(index) * buttonWidth + 6.0f,
                    footerTop + 8.0f,
                    left + static_cast<float>(index + 1) * buttonWidth - 6.0f,
                    top + panelHeight - 8.0f
                };
                panel(button, index == 3 ? hudButtonBrush_.Get() : hudPanelBrush_.Get());
                text(footerLabels[index],
                     { button.left + 4.0f, button.top + 8.0f, button.right - 4.0f, button.bottom - 4.0f },
                     index == 0 ? hudWarningBrush_.Get()
                         : index == 2 ? hudAccentBrush_.Get() : hudTextBrush_.Get(),
                     12.0f, DWRITE_TEXT_ALIGNMENT_CENTER);
            }
        }

        return endDraw();
    }

    bool CreateRenderTargets() {
        ComPtr<ID3D11Texture2D> backBuffer;
        HRESULT result = swapChain_->GetBuffer(0, IID_PPV_ARGS(backBuffer.GetAddressOf()));
        if (FAILED(result)) {
            ShowFailure(L"Could not access the Direct3D back buffer.", result);
            return false;
        }
        backBuffer_ = backBuffer;
        result = device_->CreateRenderTargetView(
            backBuffer_.Get(), nullptr, backBufferRenderTarget_.GetAddressOf());
        if (FAILED(result)) {
            ShowFailure(L"Could not create the presentation render target.", result);
            return false;
        }

        D3D11_TEXTURE2D_DESC sceneDescription{};
        sceneDescription.Width = width_;
        sceneDescription.Height = height_;
        sceneDescription.MipLevels = 1;
        sceneDescription.ArraySize = 1;
        sceneDescription.Format = DXGI_FORMAT_R16G16B16A16_FLOAT;
        sceneDescription.SampleDesc.Count = sampleCount_;
        sceneDescription.SampleDesc.Quality = sampleQuality_;
        sceneDescription.Usage = D3D11_USAGE_DEFAULT;
        sceneDescription.BindFlags = D3D11_BIND_RENDER_TARGET;
        if (sampleCount_ > 1) {
            result = device_->CreateTexture2D(
                &sceneDescription, nullptr, renderTargetTexture_.GetAddressOf());
            if (FAILED(result)) {
                ShowFailure(L"Could not create the multisampled HDR scene target.", result);
                return false;
            }
            result = device_->CreateRenderTargetView(
                renderTargetTexture_.Get(), nullptr, renderTarget_.GetAddressOf());
        } else {
            sceneDescription.BindFlags |= D3D11_BIND_SHADER_RESOURCE;
            result = device_->CreateTexture2D(
                &sceneDescription, nullptr, sceneTexture_.GetAddressOf());
            if (FAILED(result)) {
                ShowFailure(L"Could not create the HDR scene texture.", result);
                return false;
            }
            result = device_->CreateRenderTargetView(
                sceneTexture_.Get(), nullptr, renderTarget_.GetAddressOf());
        }
        if (FAILED(result)) {
            ShowFailure(L"Could not create the HDR scene render target.", result);
            return false;
        }
        if (sampleCount_ > 1) {
            sceneDescription.SampleDesc.Count = 1;
            sceneDescription.SampleDesc.Quality = 0;
            sceneDescription.BindFlags = D3D11_BIND_SHADER_RESOURCE;
            result = device_->CreateTexture2D(
                &sceneDescription, nullptr, sceneTexture_.GetAddressOf());
            if (FAILED(result)) {
                ShowFailure(L"Could not create the resolved HDR scene texture.", result);
                return false;
            }
        }
        result = device_->CreateShaderResourceView(
            sceneTexture_.Get(), nullptr, sceneShaderView_.GetAddressOf());
        if (FAILED(result)) {
            ShowFailure(L"Could not create the HDR scene shader view.", result);
            return false;
        }

        const auto createBloomTarget = [&](ComPtr<ID3D11Texture2D>& texture,
            ComPtr<ID3D11RenderTargetView>& target,
            ComPtr<ID3D11ShaderResourceView>& shaderView) {
            D3D11_TEXTURE2D_DESC description{};
            description.Width = std::max<UINT>(1, width_ / 2);
            description.Height = std::max<UINT>(1, height_ / 2);
            description.MipLevels = 1;
            description.ArraySize = 1;
            description.Format = DXGI_FORMAT_R16G16B16A16_FLOAT;
            description.SampleDesc.Count = 1;
            description.Usage = D3D11_USAGE_DEFAULT;
            description.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
            HRESULT createResult = device_->CreateTexture2D(
                &description, nullptr, texture.GetAddressOf());
            if (FAILED(createResult)) return createResult;
            createResult = device_->CreateRenderTargetView(
                texture.Get(), nullptr, target.GetAddressOf());
            if (FAILED(createResult)) return createResult;
            return device_->CreateShaderResourceView(
                texture.Get(), nullptr, shaderView.GetAddressOf());
        };
        result = createBloomTarget(bloomTextureA_, bloomRenderTargetA_, bloomShaderViewA_);
        if (FAILED(result)) {
            ShowFailure(L"Could not create the first bloom target.", result);
            return false;
        }
        result = createBloomTarget(bloomTextureB_, bloomRenderTargetB_, bloomShaderViewB_);
        if (FAILED(result)) {
            ShowFailure(L"Could not create the second bloom target.", result);
            return false;
        }

        D3D11_TEXTURE2D_DESC linearDepthDescription{};
        linearDepthDescription.Width = width_;
        linearDepthDescription.Height = height_;
        linearDepthDescription.MipLevels = 1;
        linearDepthDescription.ArraySize = 1;
        linearDepthDescription.Format = DXGI_FORMAT_R32_FLOAT;
        linearDepthDescription.SampleDesc.Count = sampleCount_;
        linearDepthDescription.SampleDesc.Quality = sampleQuality_;
        linearDepthDescription.Usage = D3D11_USAGE_DEFAULT;
        linearDepthDescription.BindFlags = D3D11_BIND_RENDER_TARGET;
        if (multisampledDepthResolveSupported_) {
            linearDepthDescription.BindFlags |= D3D11_BIND_SHADER_RESOURCE;
        }
        if (sampleCount_ > 1) {
            result = device_->CreateTexture2D(
                &linearDepthDescription, nullptr, linearDepthMsaaTexture_.GetAddressOf());
            if (FAILED(result)) {
                ShowFailure(L"Could not create the multisampled scene-depth target.", result);
                return false;
            }
            result = device_->CreateRenderTargetView(
                linearDepthMsaaTexture_.Get(), nullptr,
                linearDepthRenderTarget_.GetAddressOf());
            if (FAILED(result)) {
                ShowFailure(L"Could not create the multisampled scene-depth render target.", result);
                return false;
            }
            if (multisampledDepthResolveSupported_) {
                D3D11_SHADER_RESOURCE_VIEW_DESC multisampledDepthViewDescription{};
                multisampledDepthViewDescription.Format = DXGI_FORMAT_R32_FLOAT;
                multisampledDepthViewDescription.ViewDimension =
                    D3D11_SRV_DIMENSION_TEXTURE2DMS;
                result = device_->CreateShaderResourceView(
                    linearDepthMsaaTexture_.Get(), &multisampledDepthViewDescription,
                    linearDepthMsaaShaderView_.GetAddressOf());
                if (FAILED(result)) {
                    ShowFailure(L"Could not create the multisampled scene-depth shader view.", result);
                    return false;
                }
            }
        } else {
            result = device_->CreateTexture2D(
                &linearDepthDescription, nullptr, linearDepthTexture_.GetAddressOf());
            if (FAILED(result)) {
                ShowFailure(L"Could not create the linear scene-depth texture.", result);
                return false;
            }
            result = device_->CreateRenderTargetView(
                linearDepthTexture_.Get(), nullptr,
                linearDepthRenderTarget_.GetAddressOf());
        }
        if (FAILED(result)) {
            ShowFailure(L"Could not create the linear scene-depth render target.", result);
            return false;
        }
        if (sampleCount_ > 1) {
            linearDepthDescription.SampleDesc.Count = 1;
            linearDepthDescription.SampleDesc.Quality = 0;
            linearDepthDescription.BindFlags =
                D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
            result = device_->CreateTexture2D(
                &linearDepthDescription, nullptr, linearDepthTexture_.GetAddressOf());
            if (FAILED(result)) {
                ShowFailure(L"Could not create the resolved scene-depth texture.", result);
                return false;
            }
            result = device_->CreateRenderTargetView(
                linearDepthTexture_.Get(), nullptr,
                linearDepthResolveRenderTarget_.GetAddressOf());
            if (FAILED(result)) {
                ShowFailure(L"Could not create the resolved scene-depth render target.", result);
                return false;
            }
        }
        result = device_->CreateShaderResourceView(
            linearDepthTexture_.Get(), nullptr, linearDepthShaderView_.GetAddressOf());
        if (FAILED(result)) {
            ShowFailure(L"Could not create the scene-depth shader view.", result);
            return false;
        }

        D3D11_TEXTURE2D_DESC depthDescription{};
        depthDescription.Width = width_;
        depthDescription.Height = height_;
        depthDescription.MipLevels = 1;
        depthDescription.ArraySize = 1;
        depthDescription.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
        depthDescription.SampleDesc.Count = sampleCount_;
        depthDescription.SampleDesc.Quality = sampleQuality_;
        depthDescription.Usage = D3D11_USAGE_DEFAULT;
        depthDescription.BindFlags = D3D11_BIND_DEPTH_STENCIL;
        result = device_->CreateTexture2D(&depthDescription, nullptr, depthTexture_.GetAddressOf());
        if (FAILED(result)) {
            ShowFailure(L"Could not create the depth buffer.", result);
            return false;
        }
        result = device_->CreateDepthStencilView(depthTexture_.Get(), nullptr, depthView_.GetAddressOf());
        if (FAILED(result)) {
            ShowFailure(L"Could not create the depth view.", result);
            return false;
        }
        return CreateHudRenderTarget();
    }

    bool CreateHudFactories() {
        HRESULT result = D2D1CreateFactory(
            D2D1_FACTORY_TYPE_SINGLE_THREADED,
            d2dFactory_.GetAddressOf());
        if (FAILED(result)) {
            ShowFailure(L"Could not initialize the Native Engine HUD renderer.", result);
            return false;
        }
        result = DWriteCreateFactory(
            DWRITE_FACTORY_TYPE_SHARED,
            __uuidof(IDWriteFactory),
            reinterpret_cast<IUnknown**>(writeFactory_.GetAddressOf()));
        if (FAILED(result)) {
            ShowFailure(L"Could not initialize the Native Engine text renderer.", result);
            return false;
        }
        constexpr std::array<float, 7> fontSizes{ 11.0f, 12.0f, 13.0f, 14.0f,
                                                   15.0f, 18.0f, 20.0f };
        for (size_t index = 0; index < fontSizes.size(); ++index) {
            result = writeFactory_->CreateTextFormat(
                L"Segoe UI",
                nullptr,
                DWRITE_FONT_WEIGHT_NORMAL,
                DWRITE_FONT_STYLE_NORMAL,
                DWRITE_FONT_STRETCH_NORMAL,
                fontSizes[index],
                L"",
                hudTextFormats_[index].GetAddressOf());
            if (FAILED(result)) {
                ShowFailure(L"Could not create the Native Engine HUD font.", result);
                return false;
            }
            result = hudTextFormats_[index]->SetWordWrapping(DWRITE_WORD_WRAPPING_WRAP);
            if (FAILED(result)) {
                ShowFailure(L"Could not configure the Native Engine HUD font.", result);
                return false;
            }
        }
        for (size_t index = 0; index < fontSizes.size(); ++index) {
            result = writeFactory_->CreateTextFormat(
                L"Segoe UI",
                nullptr,
                DWRITE_FONT_WEIGHT_BOLD,
                DWRITE_FONT_STYLE_NORMAL,
                DWRITE_FONT_STRETCH_NORMAL,
                fontSizes[index],
                L"",
                hudNameTextFormats_[index].GetAddressOf());
            if (FAILED(result)) {
                ShowFailure(L"Could not create the player name font.", result);
                return false;
            }
            result = hudNameTextFormats_[index]->SetWordWrapping(
                DWRITE_WORD_WRAPPING_NO_WRAP);
            if (FAILED(result)) {
                ShowFailure(L"Could not configure the player name font.", result);
                return false;
            }
        }
        return true;
    }

    bool CreateHudRenderTarget() {
        if (!d2dFactory_ || !backBuffer_) return false;
        ComPtr<IDXGISurface> surface;
        HRESULT result = backBuffer_.As(&surface);
        if (FAILED(result)) {
            ShowFailure(L"Could not access the HUD presentation surface.", result);
            return false;
        }
        const D2D1_RENDER_TARGET_PROPERTIES properties =
            D2D1::RenderTargetProperties(
                D2D1_RENDER_TARGET_TYPE_DEFAULT,
                D2D1::PixelFormat(
                    DXGI_FORMAT_R8G8B8A8_UNORM,
                    D2D1_ALPHA_MODE_PREMULTIPLIED),
                96.0f,
                96.0f);
        result = d2dFactory_->CreateDxgiSurfaceRenderTarget(
            surface.Get(),
            &properties,
            hudRenderTarget_.GetAddressOf());
        if (FAILED(result)) {
            ShowFailure(L"Could not create the Native Engine HUD surface.", result);
            return false;
        }
        const auto createBrush = [&](D2D1_COLOR_F color,
                                     ComPtr<ID2D1SolidColorBrush>& brush) {
            const HRESULT brushResult =
                hudRenderTarget_->CreateSolidColorBrush(color, brush.GetAddressOf());
            if (FAILED(brushResult)) {
                ShowFailure(L"Could not create a Native Engine HUD brush.", brushResult);
                return false;
            }
            return true;
        };
        return createBrush(D2D1::ColorF(0.0f, 0.0f, 0.0f, 0.48f), hudDimBrush_) &&
            createBrush(D2D1::ColorF(0.015f, 0.025f, 0.035f, 0.76f), hudPanelBrush_) &&
            createBrush(D2D1::ColorF(0.06f, 0.09f, 0.11f, 0.92f), hudButtonBrush_) &&
            createBrush(D2D1::ColorF(0.15f, 0.20f, 0.22f, 0.9f), hudBorderBrush_) &&
            createBrush(D2D1::ColorF(0.92f, 0.96f, 0.97f, 0.98f), hudTextBrush_) &&
            createBrush(D2D1::ColorF(0.0f, 0.0f, 0.0f, 0.9f), hudNameOutlineBrush_) &&
            createBrush(D2D1::ColorF(0.88f, 0.89f, 0.90f, 0.98f), hudBubbleBrush_) &&
            createBrush(D2D1::ColorF(0.12f, 0.13f, 0.14f, 1.0f), hudBubbleTextBrush_) &&
            createBrush(D2D1::ColorF(0.47f, 0.95f, 0.70f, 1.0f), hudAccentBrush_) &&
            createBrush(D2D1::ColorF(1.0f, 0.65f, 0.48f, 1.0f), hudWarningBrush_);
    }

    bool CreateShadowResources() {
        D3D11_TEXTURE2D_DESC textureDescription{};
        textureDescription.Width = kShadowMapSize;
        textureDescription.Height = kShadowMapSize;
        textureDescription.MipLevels = 1;
        textureDescription.ArraySize = 1;
        textureDescription.Format = DXGI_FORMAT_R32_TYPELESS;
        textureDescription.SampleDesc.Count = 1;
        textureDescription.Usage = D3D11_USAGE_DEFAULT;
        textureDescription.BindFlags = D3D11_BIND_DEPTH_STENCIL | D3D11_BIND_SHADER_RESOURCE;
        HRESULT result = device_->CreateTexture2D(
            &textureDescription, nullptr, shadowTexture_.GetAddressOf());
        if (FAILED(result)) {
            ShowFailure(L"Could not create the sun shadow map texture.", result);
            return false;
        }

        D3D11_DEPTH_STENCIL_VIEW_DESC depthDescription{};
        depthDescription.Format = DXGI_FORMAT_D32_FLOAT;
        depthDescription.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
        result = device_->CreateDepthStencilView(
            shadowTexture_.Get(), &depthDescription, shadowDepthView_.GetAddressOf());
        if (FAILED(result)) {
            ShowFailure(L"Could not create the sun shadow depth view.", result);
            return false;
        }

        D3D11_SHADER_RESOURCE_VIEW_DESC resourceDescription{};
        resourceDescription.Format = DXGI_FORMAT_R32_FLOAT;
        resourceDescription.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
        resourceDescription.Texture2D.MipLevels = 1;
        result = device_->CreateShaderResourceView(
            shadowTexture_.Get(), &resourceDescription, shadowShaderView_.GetAddressOf());
        if (FAILED(result)) {
            ShowFailure(L"Could not create the sun shadow sampling view.", result);
            return false;
        }

        textureDescription.Width = kLocalShadowMapSize;
        textureDescription.Height = kLocalShadowMapSize;
        textureDescription.ArraySize = kLocalShadowArraySize;
        result = device_->CreateTexture2D(
            &textureDescription, nullptr, localShadowTexture_.GetAddressOf());
        if (FAILED(result)) {
            ShowFailure(L"Could not create local-light shadow maps.", result);
            return false;
        }
        for (UINT slice = 0; slice < kLocalShadowArraySize; ++slice) {
            D3D11_DEPTH_STENCIL_VIEW_DESC localDepthDescription{};
            localDepthDescription.Format = DXGI_FORMAT_D32_FLOAT;
            localDepthDescription.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2DARRAY;
            localDepthDescription.Texture2DArray.MipSlice = 0;
            localDepthDescription.Texture2DArray.FirstArraySlice = slice;
            localDepthDescription.Texture2DArray.ArraySize = 1;
            result = device_->CreateDepthStencilView(
                localShadowTexture_.Get(), &localDepthDescription,
                localShadowDepthViews_[slice].GetAddressOf());
            if (FAILED(result)) {
                ShowFailure(L"Could not create a local-light shadow depth view.", result);
                return false;
            }
        }

        D3D11_SHADER_RESOURCE_VIEW_DESC localResourceDescription{};
        localResourceDescription.Format = DXGI_FORMAT_R32_FLOAT;
        localResourceDescription.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2DARRAY;
        localResourceDescription.Texture2DArray.MostDetailedMip = 0;
        localResourceDescription.Texture2DArray.MipLevels = 1;
        localResourceDescription.Texture2DArray.FirstArraySlice = 0;
        localResourceDescription.Texture2DArray.ArraySize = kLocalShadowArraySize;
        result = device_->CreateShaderResourceView(
            localShadowTexture_.Get(), &localResourceDescription,
            localShadowShaderView_.GetAddressOf());
        if (FAILED(result)) {
            ShowFailure(L"Could not create the local-light shadow sampling view.", result);
            return false;
        }
        return true;
    }

    bool CreatePipeline() {
        ComPtr<ID3DBlob> vertexCode;
        ComPtr<ID3DBlob> shadowVertexCode;
        ComPtr<ID3DBlob> pixelCode;
        ComPtr<ID3DBlob> postVertexCode;
        ComPtr<ID3DBlob> depthResolveCode;
        ComPtr<ID3DBlob> bloomExtractCode;
        ComPtr<ID3DBlob> bloomBlurCode;
        ComPtr<ID3DBlob> compositeCode;
        ComPtr<ID3DBlob> particleVertexCode;
        ComPtr<ID3DBlob> particlePixelCode;
        ComPtr<ID3DBlob> errors;
        WriteNativeErrorLog("startup: compiling VSMain");
        HRESULT result = D3DCompile(
            kShaderSource.c_str(), kShaderSource.size(), nullptr, nullptr, nullptr,
            "VSMain", "vs_4_0", D3DCOMPILE_ENABLE_STRICTNESS, 0,
            vertexCode.GetAddressOf(), errors.GetAddressOf());
        if (FAILED(result)) {
            ShowShaderFailure(L"Vertex shader compilation failed.", errors.Get());
            return false;
        }
        WriteNativeErrorLog("startup: compiled VSMain");
        errors.Reset();
        WriteNativeErrorLog("startup: compiling VSShadowMain");
        result = D3DCompile(
            kShaderSource.c_str(), kShaderSource.size(), nullptr, nullptr, nullptr,
            "VSShadowMain", "vs_4_0", D3DCOMPILE_ENABLE_STRICTNESS, 0,
            shadowVertexCode.GetAddressOf(), errors.GetAddressOf());
        if (FAILED(result)) {
            ShowShaderFailure(L"Shadow vertex shader compilation failed.", errors.Get());
            return false;
        }
        WriteNativeErrorLog("startup: compiled VSShadowMain");
        errors.Reset();
        WriteNativeErrorLog("startup: compiling PSMain");
        result = D3DCompile(
            kShaderSource.c_str(), kShaderSource.size(), nullptr, nullptr, nullptr,
            "PSMain", "ps_4_0", D3DCOMPILE_ENABLE_STRICTNESS, 0,
            pixelCode.GetAddressOf(), errors.GetAddressOf());
        if (FAILED(result)) {
            ShowShaderFailure(L"Pixel shader compilation failed.", errors.Get());
            return false;
        }
        WriteNativeErrorLog("startup: compiled PSMain");
        const auto compileEffectShader = [&](const char* source, size_t sourceLength,
            const char* entryPoint, const char* profile, ComPtr<ID3DBlob>& code,
            const wchar_t* failureMessage) {
            errors.Reset();
            WriteNativeErrorLog(std::string("startup: compiling ") + entryPoint);
            const HRESULT compileResult = D3DCompile(
                source, sourceLength, nullptr, nullptr, nullptr,
                entryPoint, profile, D3DCOMPILE_ENABLE_STRICTNESS, 0,
                code.GetAddressOf(), errors.GetAddressOf());
            if (SUCCEEDED(compileResult)) {
                WriteNativeErrorLog(std::string("startup: compiled ") + entryPoint);
            }
            if (FAILED(compileResult)) ShowShaderFailure(failureMessage, errors.Get());
            return SUCCEEDED(compileResult);
        };
        if (!compileEffectShader(kPostShaderSource, std::strlen(kPostShaderSource),
                "VSPost", "vs_4_0", postVertexCode,
                L"Post-process vertex shader compilation failed.") ||
        (sampleCount_ > 1 && multisampledDepthResolveSupported_ &&
            !compileEffectShader(kPostShaderSource, std::strlen(kPostShaderSource),
                "PSResolveLinearDepth", "ps_4_1", depthResolveCode,
                L"Multisampled depth resolve shader compilation failed.")) ||
            !compileEffectShader(kPostShaderSource, std::strlen(kPostShaderSource),
                "PSBloomExtract", "ps_4_0", bloomExtractCode,
                L"Bloom extraction shader compilation failed.") ||
            !compileEffectShader(kPostShaderSource, std::strlen(kPostShaderSource),
                "PSBloomBlur", "ps_4_0", bloomBlurCode,
                L"Bloom blur shader compilation failed.") ||
            !compileEffectShader(kPostShaderSource, std::strlen(kPostShaderSource),
                "PSComposite", "ps_4_0", compositeCode,
                L"Post-process composite shader compilation failed.") ||
            !compileEffectShader(kParticleShaderSource, std::strlen(kParticleShaderSource),
                "VSParticle", "vs_4_0", particleVertexCode,
                L"Particle vertex shader compilation failed.") ||
            !compileEffectShader(kParticleShaderSource, std::strlen(kParticleShaderSource),
                "PSParticle", "ps_4_0", particlePixelCode,
                L"Particle pixel shader compilation failed.")) {
            return false;
        }

        result = device_->CreateVertexShader(
            vertexCode->GetBufferPointer(), vertexCode->GetBufferSize(), nullptr, vertexShader_.GetAddressOf());
        if (FAILED(result)) {
            ShowFailure(L"Could not create the vertex shader.", result);
            return false;
        }
        result = device_->CreateVertexShader(
            shadowVertexCode->GetBufferPointer(), shadowVertexCode->GetBufferSize(),
            nullptr, shadowVertexShader_.GetAddressOf());
        if (FAILED(result)) {
            ShowFailure(L"Could not create the shadow vertex shader.", result);
            return false;
        }
        result = device_->CreatePixelShader(
            pixelCode->GetBufferPointer(), pixelCode->GetBufferSize(), nullptr, pixelShader_.GetAddressOf());
        if (FAILED(result)) {
            ShowFailure(L"Could not create the pixel shader.", result);
            return false;
        }
        result = device_->CreateVertexShader(
            postVertexCode->GetBufferPointer(), postVertexCode->GetBufferSize(),
            nullptr, postVertexShader_.GetAddressOf());
        if (FAILED(result)) {
            ShowFailure(L"Could not create the post-process vertex shader.", result);
            return false;
        }
        if (depthResolveCode) {
            result = device_->CreatePixelShader(
                depthResolveCode->GetBufferPointer(), depthResolveCode->GetBufferSize(),
                nullptr, depthResolveShader_.GetAddressOf());
            if (FAILED(result)) {
                ShowFailure(L"Could not create the multisampled depth resolve shader.", result);
                return false;
            }
        }
        result = device_->CreatePixelShader(
            bloomExtractCode->GetBufferPointer(), bloomExtractCode->GetBufferSize(),
            nullptr, bloomExtractShader_.GetAddressOf());
        if (FAILED(result)) {
            ShowFailure(L"Could not create the bloom extraction shader.", result);
            return false;
        }
        result = device_->CreatePixelShader(
            bloomBlurCode->GetBufferPointer(), bloomBlurCode->GetBufferSize(),
            nullptr, bloomBlurShader_.GetAddressOf());
        if (FAILED(result)) {
            ShowFailure(L"Could not create the bloom blur shader.", result);
            return false;
        }
        result = device_->CreatePixelShader(
            compositeCode->GetBufferPointer(), compositeCode->GetBufferSize(),
            nullptr, compositeShader_.GetAddressOf());
        if (FAILED(result)) {
            ShowFailure(L"Could not create the post-process composite shader.", result);
            return false;
        }
        result = device_->CreateVertexShader(
            particleVertexCode->GetBufferPointer(), particleVertexCode->GetBufferSize(),
            nullptr, particleVertexShader_.GetAddressOf());
        if (FAILED(result)) {
            ShowFailure(L"Could not create the particle vertex shader.", result);
            return false;
        }
        result = device_->CreatePixelShader(
            particlePixelCode->GetBufferPointer(), particlePixelCode->GetBufferSize(),
            nullptr, particlePixelShader_.GetAddressOf());
        if (FAILED(result)) {
            ShowFailure(L"Could not create the particle pixel shader.", result);
            return false;
        }

        const D3D11_INPUT_ELEMENT_DESC elements[] = {
            { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 },
            { "NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0 },
            { "COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 24, D3D11_INPUT_PER_VERTEX_DATA, 0 },
            { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 40, D3D11_INPUT_PER_VERTEX_DATA, 0 },
            { "TANGENT", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 48, D3D11_INPUT_PER_VERTEX_DATA, 0 },
            { "WORLD", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, 0, D3D11_INPUT_PER_INSTANCE_DATA, 1 },
            { "WORLD", 1, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, 16, D3D11_INPUT_PER_INSTANCE_DATA, 1 },
            { "WORLD", 2, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, 32, D3D11_INPUT_PER_INSTANCE_DATA, 1 },
            { "WORLD", 3, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, 48, D3D11_INPUT_PER_INSTANCE_DATA, 1 },
            { "INSTANCENORMAL", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, 64, D3D11_INPUT_PER_INSTANCE_DATA, 1 },
            { "INSTANCENORMAL", 1, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, 80, D3D11_INPUT_PER_INSTANCE_DATA, 1 },
            { "INSTANCENORMAL", 2, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, 96, D3D11_INPUT_PER_INSTANCE_DATA, 1 },
            { "TINT", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, 128, D3D11_INPUT_PER_INSTANCE_DATA, 1 },
            { "SURFACE", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, 144, D3D11_INPUT_PER_INSTANCE_DATA, 1 },
            { "EMISSIVE", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, 160, D3D11_INPUT_PER_INSTANCE_DATA, 1 },
            { "UVTRANSFORM", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, 176, D3D11_INPUT_PER_INSTANCE_DATA, 1 }
        };
        result = device_->CreateInputLayout(
            elements, static_cast<UINT>(std::size(elements)),
            vertexCode->GetBufferPointer(), vertexCode->GetBufferSize(), inputLayout_.GetAddressOf());
        if (FAILED(result)) {
            ShowFailure(L"Could not create the vertex input layout.", result);
            return false;
        }
        const D3D11_INPUT_ELEMENT_DESC particleElements[] = {
            { "CORNER", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 },
            { "CENTER", 0, DXGI_FORMAT_R32G32B32_FLOAT, 1, 0, D3D11_INPUT_PER_INSTANCE_DATA, 1 },
            { "SIZE", 0, DXGI_FORMAT_R32_FLOAT, 1, 12, D3D11_INPUT_PER_INSTANCE_DATA, 1 },
            { "COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, 16, D3D11_INPUT_PER_INSTANCE_DATA, 1 },
            { "BLENDMODE", 0, DXGI_FORMAT_R32_UINT, 1, 32, D3D11_INPUT_PER_INSTANCE_DATA, 1 }
        };
        result = device_->CreateInputLayout(
            particleElements, static_cast<UINT>(std::size(particleElements)),
            particleVertexCode->GetBufferPointer(), particleVertexCode->GetBufferSize(),
            particleInputLayout_.GetAddressOf());
        if (FAILED(result)) {
            ShowFailure(L"Could not create the particle input layout.", result);
            return false;
        }

        D3D11_BUFFER_DESC constantDescription{};
        constantDescription.ByteWidth = sizeof(SceneConstants);
        constantDescription.Usage = D3D11_USAGE_DEFAULT;
        constantDescription.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        result = device_->CreateBuffer(&constantDescription, nullptr, constantBuffer_.GetAddressOf());
        if (FAILED(result)) {
            ShowFailure(L"Could not create the scene constant buffer.", result);
            return false;
        }
        D3D11_BUFFER_DESC effectConstantDescription{};
        effectConstantDescription.ByteWidth = sizeof(PostProcessConstants);
        effectConstantDescription.Usage = D3D11_USAGE_DEFAULT;
        effectConstantDescription.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        result = device_->CreateBuffer(
            &effectConstantDescription, nullptr, postProcessConstantBuffer_.GetAddressOf());
        if (FAILED(result)) {
            ShowFailure(L"Could not create the post-process constant buffer.", result);
            return false;
        }
        effectConstantDescription.ByteWidth = sizeof(ParticleSceneConstants);
        result = device_->CreateBuffer(
            &effectConstantDescription, nullptr, particleConstantBuffer_.GetAddressOf());
        if (FAILED(result)) {
            ShowFailure(L"Could not create the particle constant buffer.", result);
            return false;
        }
        D3D11_SAMPLER_DESC samplerDescription{};
        samplerDescription.Filter = D3D11_FILTER_ANISOTROPIC;
        samplerDescription.AddressU = D3D11_TEXTURE_ADDRESS_WRAP;
        samplerDescription.AddressV = D3D11_TEXTURE_ADDRESS_WRAP;
        samplerDescription.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
        samplerDescription.MaxAnisotropy = 8;
        samplerDescription.MaxLOD = D3D11_FLOAT32_MAX;
        result = device_->CreateSamplerState(&samplerDescription, sampler_.GetAddressOf());
        if (FAILED(result)) {
            ShowFailure(L"Could not create the material texture sampler.", result);
            return false;
        }
        D3D11_SAMPLER_DESC postSamplerDescription{};
        postSamplerDescription.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        postSamplerDescription.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
        postSamplerDescription.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
        postSamplerDescription.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
        postSamplerDescription.MaxLOD = D3D11_FLOAT32_MAX;
        result = device_->CreateSamplerState(
            &postSamplerDescription, postSampler_.GetAddressOf());
        if (FAILED(result)) {
            ShowFailure(L"Could not create the post-process sampler.", result);
            return false;
        }
        D3D11_SAMPLER_DESC environmentSamplerDescription{};
        environmentSamplerDescription.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        environmentSamplerDescription.AddressU = D3D11_TEXTURE_ADDRESS_WRAP;
        environmentSamplerDescription.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
        environmentSamplerDescription.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
        environmentSamplerDescription.MaxLOD = D3D11_FLOAT32_MAX;
        result = device_->CreateSamplerState(
            &environmentSamplerDescription, environmentSampler_.GetAddressOf());
        if (FAILED(result)) {
            ShowFailure(L"Could not create the environment reflection sampler.", result);
            return false;
        }
        D3D11_SAMPLER_DESC shadowSamplerDescription{};
        shadowSamplerDescription.Filter = D3D11_FILTER_COMPARISON_MIN_MAG_LINEAR_MIP_POINT;
        shadowSamplerDescription.AddressU = D3D11_TEXTURE_ADDRESS_BORDER;
        shadowSamplerDescription.AddressV = D3D11_TEXTURE_ADDRESS_BORDER;
        shadowSamplerDescription.AddressW = D3D11_TEXTURE_ADDRESS_BORDER;
        shadowSamplerDescription.BorderColor[0] = 1.0f;
        shadowSamplerDescription.BorderColor[1] = 1.0f;
        shadowSamplerDescription.BorderColor[2] = 1.0f;
        shadowSamplerDescription.BorderColor[3] = 1.0f;
        shadowSamplerDescription.ComparisonFunc = D3D11_COMPARISON_LESS_EQUAL;
        shadowSamplerDescription.MinLOD = 0.0f;
        shadowSamplerDescription.MaxLOD = D3D11_FLOAT32_MAX;
        result = device_->CreateSamplerState(
            &shadowSamplerDescription, shadowSampler_.GetAddressOf());
        if (FAILED(result)) {
            ShowFailure(L"Could not create the shadow comparison sampler.", result);
            return false;
        }
        return true;
    }

    bool CreateParticleResources() {
        static constexpr ParticleVertex quad[] = {
            { { -1.0f, -1.0f } }, { { -1.0f, 1.0f } }, { { 1.0f, 1.0f } },
            { { -1.0f, -1.0f } }, { { 1.0f, 1.0f } }, { { 1.0f, -1.0f } }
        };
        D3D11_BUFFER_DESC vertexDescription{};
        vertexDescription.ByteWidth = sizeof(quad);
        vertexDescription.Usage = D3D11_USAGE_IMMUTABLE;
        vertexDescription.BindFlags = D3D11_BIND_VERTEX_BUFFER;
        D3D11_SUBRESOURCE_DATA vertexData{};
        vertexData.pSysMem = quad;
        HRESULT result = device_->CreateBuffer(
            &vertexDescription, &vertexData, particleQuadBuffer_.GetAddressOf());
        if (FAILED(result)) {
            ShowFailure(L"Could not create the particle billboard geometry.", result);
            return false;
        }

        D3D11_BUFFER_DESC instanceDescription{};
        instanceDescription.ByteWidth = static_cast<UINT>(
            kMaximumParticleInstances * sizeof(ParticleInstance));
        instanceDescription.Usage = D3D11_USAGE_DYNAMIC;
        instanceDescription.BindFlags = D3D11_BIND_VERTEX_BUFFER;
        instanceDescription.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        result = device_->CreateBuffer(
            &instanceDescription, nullptr, particleInstanceBuffer_.GetAddressOf());
        if (FAILED(result)) {
            ShowFailure(L"Could not create the particle instance buffer.", result);
            return false;
        }
        particleInstances_.reserve(kMaximumParticleInstances);
        return true;
    }

    static void AssignTangents(std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices) {
        std::vector<XMFLOAT3> tangentSums(vertices.size());
        std::vector<XMFLOAT3> bitangentSums(vertices.size());
        for (size_t triangle = 0; triangle + 2 < indices.size(); triangle += 3) {
            const uint32_t first = indices[triangle];
            const uint32_t second = indices[triangle + 1];
            const uint32_t third = indices[triangle + 2];
            const Vertex& a = vertices[first];
            const Vertex& b = vertices[second];
            const Vertex& c = vertices[third];
            const XMVECTOR edge1 = XMLoadFloat3(&b.position) - XMLoadFloat3(&a.position);
            const XMVECTOR edge2 = XMLoadFloat3(&c.position) - XMLoadFloat3(&a.position);
            const float du1 = b.uv.x - a.uv.x;
            const float dv1 = b.uv.y - a.uv.y;
            const float du2 = c.uv.x - a.uv.x;
            const float dv2 = c.uv.y - a.uv.y;
            const float determinant = du1 * dv2 - du2 * dv1;
            if (std::abs(determinant) < 1e-8f) continue;
            const float reciprocal = 1.0f / determinant;
            XMFLOAT3 tangent{};
            XMFLOAT3 bitangent{};
            XMStoreFloat3(&tangent, (edge1 * dv2 - edge2 * dv1) * reciprocal);
            XMStoreFloat3(&bitangent, (edge2 * du1 - edge1 * du2) * reciprocal);
            for (uint32_t index : { first, second, third }) {
                tangentSums[index].x += tangent.x;
                tangentSums[index].y += tangent.y;
                tangentSums[index].z += tangent.z;
                bitangentSums[index].x += bitangent.x;
                bitangentSums[index].y += bitangent.y;
                bitangentSums[index].z += bitangent.z;
            }
        }

        for (size_t index = 0; index < vertices.size(); ++index) {
            const XMVECTOR normal = XMVector3Normalize(XMLoadFloat3(&vertices[index].normal));
            const XMVECTOR tangentSum = XMLoadFloat3(&tangentSums[index]);
            XMVECTOR tangent = tangentSum - normal * XMVectorGetX(XMVector3Dot(normal, tangentSum));
            if (XMVectorGetX(XMVector3LengthSq(tangent)) < 1e-8f) {
                const XMVECTOR fallbackAxis = std::abs(XMVectorGetY(normal)) < 0.999f
                    ? XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f)
                    : XMVectorSet(1.0f, 0.0f, 0.0f, 0.0f);
                tangent = XMVector3Cross(fallbackAxis, normal);
            }
            tangent = XMVector3Normalize(tangent);
            const XMVECTOR bitangent = XMVector3Cross(normal, tangent);
            const float handedness =
                XMVectorGetX(XMVector3Dot(bitangent, XMLoadFloat3(&bitangentSums[index]))) < 0.0f
                ? -1.0f
                : 1.0f;
            XMStoreFloat3(&vertices[index].normal, normal);
            XMFLOAT3 tangentValue{};
            XMStoreFloat3(&tangentValue, tangent);
            vertices[index].tangent.x = tangentValue.x;
            vertices[index].tangent.y = tangentValue.y;
            vertices[index].tangent.z = tangentValue.z;
            vertices[index].tangent.w = handedness;
        }
    }

    void ReportAvatarEquipmentWarning(std::string warning) {
        std::string line = "[GreenBlox avatar equipment] " + warning + "\n";
        OutputDebugStringA(line.c_str());
        avatarEquipmentWarnings_.push_back(std::move(warning));
    }

    bool CreateGeometryBuffer(
        const GeometryData& geometry,
        GeometryBuffer& output,
        bool showFailure = true) {
        const auto reportFailure = [this, showFailure](
            const wchar_t* message, HRESULT error) {
            if (showFailure) {
                ShowFailure(message, error);
                return;
            }
            std::ostringstream warning;
            warning << "could not allocate optional model geometry (HRESULT 0x"
                    << std::hex << std::uppercase
                    << static_cast<unsigned long>(error) << ")";
            ReportAvatarEquipmentWarning(warning.str());
        };
        if (geometry.vertices.empty() || geometry.indices.empty() ||
            geometry.vertices.size() > std::numeric_limits<UINT>::max() / sizeof(Vertex) ||
            geometry.indices.size() > std::numeric_limits<UINT>::max() / sizeof(uint32_t)) {
            reportFailure(L"Geometry exceeds the supported Direct3D buffer size.", E_OUTOFMEMORY);
            return false;
        }

        std::vector<Vertex> vertices = geometry.vertices;
        AssignTangents(vertices, geometry.indices);
        D3D11_BUFFER_DESC vertexDescription{};
        vertexDescription.ByteWidth = static_cast<UINT>(vertices.size() * sizeof(Vertex));
        vertexDescription.Usage = D3D11_USAGE_IMMUTABLE;
        vertexDescription.BindFlags = D3D11_BIND_VERTEX_BUFFER;
        D3D11_SUBRESOURCE_DATA vertexData{};
        vertexData.pSysMem = vertices.data();
        HRESULT result = device_->CreateBuffer(
            &vertexDescription, &vertexData, output.vertices.GetAddressOf());
        if (FAILED(result)) {
            reportFailure(L"Could not create geometry vertices.", result);
            return false;
        }

        D3D11_BUFFER_DESC indexDescription{};
        indexDescription.ByteWidth = static_cast<UINT>(geometry.indices.size() * sizeof(uint32_t));
        indexDescription.Usage = D3D11_USAGE_IMMUTABLE;
        indexDescription.BindFlags = D3D11_BIND_INDEX_BUFFER;
        D3D11_SUBRESOURCE_DATA indexData{};
        indexData.pSysMem = geometry.indices.data();
        result = device_->CreateBuffer(
            &indexDescription, &indexData, output.indices.GetAddressOf());
        if (FAILED(result)) {
            reportFailure(L"Could not create geometry indices.", result);
            return false;
        }
        output.indexCount = static_cast<UINT>(geometry.indices.size());
        return true;
    }

    void LoadAvatarEquipment() {
        avatarEquipmentRenderItems_.clear();
        avatarEquipmentWarnings_.clear();
        avatarEquipmentMaterialSectionCount_ = 0;
        for (const std::string& warning : lighting_.avatarEquipment.warnings) {
            ReportAvatarEquipmentWarning(warning);
        }

        const auto appendPrimitive = [this](
            const gbavatar::EquipmentItem& item,
            Shape shape,
            XMFLOAT3 dimensions,
            XMFLOAT3 localOffset,
            XMFLOAT4 tint) {
            if (avatarEquipmentRenderItems_.size() >= kAvatarEquipmentMaxInstanceCount) {
                ReportAvatarEquipmentWarning(
                    "the catalog item exceeded the avatar render primitive limit");
                return;
            }
            AvatarEquipmentRenderItem renderItem;
            renderItem.item = item;
            renderItem.shape = shape;
            renderItem.dimensions = dimensions;
            renderItem.localOffset = localOffset;
            renderItem.tint = tint;
            avatarEquipmentRenderItems_.push_back(std::move(renderItem));
        };

        for (const gbavatar::EquipmentItem& item : lighting_.avatarEquipment.items) {
            try {
                if (item.modelBytes) {
                    GeometryData geometry = ReadAvatarEquipmentModel(item);
                    AvatarEquipmentRenderItem renderItem;
                    renderItem.item = item;
                    renderItem.item.modelBytes.reset();
                    renderItem.item.modelFormat.clear();
                    renderItem.tint = ParseColor(
                        item.color, { 1.0f, 1.0f, 1.0f, 1.0f });
                    renderItem.hasCustomGeometry = true;
                    if (!geometry.materialSections.empty()) {
                        std::unordered_map<
                            std::string, ComPtr<ID3D11ShaderResourceView>> sectionTextures;
                        for (const EmbeddedTextureData& embedded :
                             geometry.embeddedBaseColorTextures) {
                            embeddedTextureImages_.insert_or_assign(
                                embedded.key, embedded.bytes);
                            ComPtr<ID3D11ShaderResourceView> texture;
                            if (CreateTextureFromStudioUrl(embedded.key, texture)) {
                                sectionTextures.emplace(embedded.key, std::move(texture));
                            } else {
                                ReportAvatarEquipmentWarning(
                                    "catalog item " + std::to_string(item.id) +
                                    " could not create an embedded base-color texture");
                            }
                        }
                        bool geometryCreated = true;
                        for (const GeometryMaterialSection& sourceSection :
                             geometry.materialSections) {
                            GeometryData sectionGeometry;
                            sectionGeometry.vertices = sourceSection.vertices;
                            sectionGeometry.indices = sourceSection.indices;
                            AvatarEquipmentMaterialDraw sectionDraw;
                            if (!CreateGeometryBuffer(
                                sectionGeometry, sectionDraw.geometry, false)) {
                                geometryCreated = false;
                                break;
                            }
                            if (!sourceSection.baseColorTextureKey.empty()) {
                                const auto texture = sectionTextures.find(
                                    sourceSection.baseColorTextureKey);
                                if (texture != sectionTextures.end()) {
                                    sectionDraw.texture = texture->second;
                                }
                            }
                            renderItem.materialSections.push_back(
                                std::move(sectionDraw));
                        }
                        if (!geometryCreated) {
                            ReportAvatarEquipmentWarning(
                                "catalog item " + std::to_string(item.id) +
                                " was skipped because its GPU geometry could not be created");
                            continue;
                        }
                        avatarEquipmentMaterialSectionCount_ +=
                            renderItem.materialSections.size();
                    } else {
                        if (!geometry.embeddedBaseColorImage.empty()) {
                            embeddedTextureImages_.insert_or_assign(
                                geometry.embeddedBaseColorTextureKey,
                                std::move(geometry.embeddedBaseColorImage));
                            if (!CreateTextureFromStudioUrl(
                                geometry.embeddedBaseColorTextureKey,
                                renderItem.texture)) {
                                ReportAvatarEquipmentWarning(
                                    "catalog item " + std::to_string(item.id) +
                                    " could not create its embedded base-color texture");
                            }
                        }
                        if (!CreateGeometryBuffer(
                            geometry, renderItem.customGeometry, false)) {
                            ReportAvatarEquipmentWarning(
                                "catalog item " + std::to_string(item.id) +
                                " was skipped because its GPU geometry could not be created");
                            continue;
                        }
                    }
                    avatarEquipmentRenderItems_.push_back(std::move(renderItem));
                    continue;
                }

                if (item.slot == gbavatar::EquipmentSlot::Shirt ||
                    item.slot == gbavatar::EquipmentSlot::Pants) {
                    continue;
                }

                const float scale = 0.34f;
                const XMFLOAT4 tint = ParseColor(
                    item.color, { 0.12f, 0.84f, 0.38f, 1.0f });
                const auto add = [&](Shape shape, XMFLOAT3 dimensions, XMFLOAT3 offset) {
                    appendPrimitive(item, shape, dimensions, offset, tint);
                };
                const std::string_view shape = item.shape.empty()
                    ? std::string_view("hat")
                    : std::string_view(item.shape);
                if (item.slot == gbavatar::EquipmentSlot::Gear) {
                    if (item.gearType == "sword") {
                        add(Shape::Block,
                            { 0.14f * scale, 1.1f * scale, 0.14f * scale },
                            { 0.0f, 0.65f * scale, 0.0f });
                        add(Shape::Block,
                            { 0.3f * scale, 0.12f * scale, 0.12f * scale },
                            { 0.0f, 0.05f * scale, 0.0f });
                    } else if (item.gearType == "staff") {
                        add(Shape::Cylinder,
                            { 0.12f * scale, 1.6f * scale, 0.12f * scale }, {});
                        add(Shape::Sphere,
                            { 0.44f * scale, 0.44f * scale, 0.44f * scale },
                            { 0.0f, 0.85f * scale, 0.0f });
                    } else if (item.gearType == "gun") {
                        add(Shape::Block,
                            { 0.18f * scale, 0.5f * scale, 0.6f * scale },
                            { 0.0f, 0.3f * scale, 0.0f });
                        add(Shape::Block,
                            { 0.12f * scale, 0.12f * scale, 0.5f * scale },
                            { 0.0f, 0.0f, -0.45f * scale });
                    } else {
                        add(Shape::Cylinder,
                            { 0.2f * scale, 0.9f * scale, 0.2f * scale }, {});
                    }
                    continue;
                }

                if (item.slot == gbavatar::EquipmentSlot::Face) {
                    add(Shape::Block,
                        { 0.5f * scale, 0.5f * scale, 0.12f * scale }, {});
                } else if (shape == "crown") {
                    add(Shape::Cylinder,
                        { 0.92f * scale, 0.5f * scale, 0.92f * scale },
                        { 0.0f, 0.2f * scale, 0.0f });
                } else if (shape == "noob") {
                    add(Shape::Block,
                        { 0.9f * scale, 0.5f * scale, 0.9f * scale },
                        { 0.0f, 0.2f * scale, 0.0f });
                } else if (shape == "tophat") {
                    add(Shape::Cylinder,
                        { 0.64f * scale, 0.85f * scale, 0.64f * scale },
                        { 0.0f, 0.32f * scale, 0.0f });
                    add(Shape::Cylinder,
                        { 1.2f * scale, 0.06f * scale, 1.2f * scale },
                        { 0.0f, -0.1f * scale, 0.0f });
                } else if (shape == "cone") {
                    add(Shape::Cone,
                        { 0.8f * scale, 0.7f * scale, 0.8f * scale },
                        { 0.0f, 0.2f * scale, 0.0f });
                } else {
                    add(Shape::Sphere,
                        { scale, scale, scale }, { 0.0f, 0.2f * scale, 0.0f });
                    add(Shape::Cylinder,
                        { 1.1f * scale, 0.05f * scale, 1.1f * scale }, {});
                }
            } catch (const std::exception& error) {
                ReportAvatarEquipmentWarning(
                    "catalog item " + std::to_string(item.id) + " was skipped: " +
                    error.what());
            }
        }
        for (gbavatar::EquipmentItem& item : lighting_.avatarEquipment.items) {
            item.modelBytes.reset();
        }
    }

    bool CreateGeometries() {
        for (size_t shape = 0; shape < kShapeCount; ++shape) {
            GeometryData geometry = MakeGeometry(static_cast<Shape>(shape));
            if (!CreateGeometryBuffer(geometry, geometries_[shape])) return false;
        }
        return CreateGeometryBuffer(MakeSkyboxGeometry(), skyboxGeometry_);
    }

    bool CreatePlayerInstanceBuffer() {
        D3D11_BUFFER_DESC description{};
        description.ByteWidth =
            sizeof(InstanceData) * kPlayerAvatarPartCount * kMaximumSessionPlayers;
        description.Usage = D3D11_USAGE_DYNAMIC;
        description.BindFlags = D3D11_BIND_VERTEX_BUFFER;
        description.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        const HRESULT result = device_->CreateBuffer(
            &description, nullptr, playerInstanceBuffer_.GetAddressOf());
        if (FAILED(result)) {
            ShowFailure(L"Could not create the player instance buffer.", result);
            return false;
        }
        return true;
    }

    bool CreateAvatarEquipmentInstanceBuffer() {
        D3D11_BUFFER_DESC description{};
        description.ByteWidth = sizeof(InstanceData) * kAvatarEquipmentMaxInstanceCount;
        description.Usage = D3D11_USAGE_DYNAMIC;
        description.BindFlags = D3D11_BIND_VERTEX_BUFFER;
        description.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        const HRESULT result = device_->CreateBuffer(
            &description, nullptr, avatarEquipmentInstanceBuffer_.GetAddressOf());
        if (FAILED(result)) {
            ShowFailure(L"Could not create the avatar equipment instance buffer.", result);
            return false;
        }
        return true;
    }

    bool CreateSkyboxInstanceBuffer() {
        D3D11_BUFFER_DESC description{};
        description.ByteWidth = sizeof(InstanceData);
        description.Usage = D3D11_USAGE_DYNAMIC;
        description.BindFlags = D3D11_BIND_VERTEX_BUFFER;
        description.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        const HRESULT result = device_->CreateBuffer(
            &description, nullptr, skyboxInstanceBuffer_.GetAddressOf());
        if (FAILED(result)) {
            ShowFailure(L"Could not create the skybox instance buffer.", result);
            return false;
        }
        return true;
    }

    void DrawSkybox(FXMMATRIX viewProjection) {
        const bool hasVolumetricSky =
            lighting_.volumetricEnabled &&
            lighting_.volumetricIntensity > 0.0f &&
            lighting_.fogParameters.y > 0.5f;
        const bool hasClouds = cloudsEnabled_ && graphicsQuality_ >= 3;
        if (!skyboxTexture_ && !hasVolumetricSky && !hasClouds) return;

        D3D11_MAPPED_SUBRESOURCE mapped{};
        const HRESULT result = context_->Map(
            skyboxInstanceBuffer_.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped);
        if (FAILED(result)) {
            ShowFailure(L"Could not update the skybox instance.", result);
            PostQuitMessage(1);
            return;
        }
        const XMMATRIX world =
            XMMatrixScaling(100.0f, 100.0f, 100.0f) *
            XMMatrixTranslation(camera_.position.x, camera_.position.y, camera_.position.z);
        XMVECTOR determinant{};
        const XMMATRIX normal = XMMatrixTranspose(XMMatrixInverse(&determinant, world));
        InstanceData instance{};
        XMStoreFloat4x4(&instance.world, world);
        XMStoreFloat4x4(&instance.normal, normal);
        instance.tint = { 1.0f, 1.0f, 1.0f, 1.0f };
        *static_cast<InstanceData*>(mapped.pData) = instance;
        context_->Unmap(skyboxInstanceBuffer_.Get(), 0);

        SceneConstants constants{};
        XMStoreFloat4x4(&constants.viewProjection, viewProjection);
        XMStoreFloat4x4(
            &constants.shadowViewProjection, XMLoadFloat4x4(&shadowViewProjection_));
        constants.sunDirection = lighting_.sunDirection;
        constants.sunColor = lighting_.sunColor;
        constants.fogColor = lighting_.skyColor;
        constants.fogParameters = lighting_.fogParameters;
        constants.cameraPosition = {
            camera_.position.x, camera_.position.y, camera_.position.z, 1.0f
        };
        const float cameraCosPitch = std::cos(camera_.pitch);
        constants.cameraForward = {
            std::sin(camera_.yaw) * cameraCosPitch,
            std::sin(camera_.pitch),
            std::cos(camera_.yaw) * cameraCosPitch,
            0.0f
        };
        constants.materialFlags = {
            skyboxTexture_ ? 1.0f : 0.0f,
            2.0f,
            lighting_.exposure,
            lighting_.toneMapping ? 1.0f : 0.0f
        };
        constants.environmentParameters = {
            skyboxTexture_ ? 1.0f : 0.0f,
            8.0f,
            hasClouds ? 1.0f : 0.0f,
            static_cast<float>(graphicsQuality_)
        };
        for (UINT index = 0; index < lighting_.lightCount; ++index) {
            constants.lightPositionRange[index] = lighting_.lights[index].positionRange;
            constants.lightColorIntensity[index] = lighting_.lights[index].colorIntensity;
            constants.lightDirectionType[index] = lighting_.lights[index].directionType;
            constants.lightParameters[index] = lighting_.lights[index].parameters;
        }
        constants.lightCount.x = static_cast<float>(lighting_.lightCount);
        constants.volumetricParameters = {
            lighting_.volumetricEnabled ? 1.0f : 0.0f,
            lighting_.volumetricIntensity,
            lighting_.volumetricAnisotropy,
            0.0f
        };
        constants.shadowParameters = {
            lighting_.shadowsEnabled ? 1.0f : 0.0f,
            1.0f / static_cast<float>(kShadowMapSize),
            0.58f,
            0.0012f
        };
        FillLocalShadowConstants(constants);
        context_->UpdateSubresource(constantBuffer_.Get(), 0, nullptr, &constants, 0, 0);
        ID3D11ShaderResourceView* texture = skyboxTexture_.Get();
        context_->PSSetShaderResources(0, 1, &texture);
        ID3D11ShaderResourceView* shadowTexture = shadowShaderView_.Get();
        context_->PSSetShaderResources(5, 1, &shadowTexture);
        ID3D11ShaderResourceView* localShadowTexture = localShadowShaderView_.Get();
        context_->PSSetShaderResources(7, 1, &localShadowTexture);
        context_->PSSetSamplers(0, 1, sampler_.GetAddressOf());
        context_->PSSetSamplers(1, 1, shadowSampler_.GetAddressOf());
        constexpr UINT strides[] = { sizeof(Vertex), sizeof(InstanceData) };
        constexpr UINT offsets[] = { 0, 0 };
        ID3D11Buffer* buffers[] = {
            skyboxGeometry_.vertices.Get(), skyboxInstanceBuffer_.Get()
        };
        context_->IASetVertexBuffers(0, static_cast<UINT>(std::size(buffers)), buffers, strides, offsets);
        context_->IASetIndexBuffer(skyboxGeometry_.indices.Get(), DXGI_FORMAT_R32_UINT, 0);
        context_->DrawIndexedInstanced(skyboxGeometry_.indexCount, 1, 0, 0, 0);
        ID3D11ShaderResourceView* noTexture = nullptr;
        context_->PSSetShaderResources(0, 1, &noTexture);
    }

    void DrawPlayer(FXMMATRIX viewProjection) {
        if (!UpdatePlayerInstanceBuffer()) return;
        if (playerInstanceCount_ == 0) return;

        SceneConstants constants{};
        XMStoreFloat4x4(&constants.viewProjection, viewProjection);
        XMStoreFloat4x4(&constants.shadowViewProjection, XMLoadFloat4x4(&shadowViewProjection_));
        constants.shadowParameters = {
            lighting_.shadowsEnabled ? 1.0f : 0.0f,
            1.0f / static_cast<float>(kShadowMapSize),
            0.58f,
            0.0012f
        };
        constants.sunDirection = lighting_.sunDirection;
        constants.sunColor = lighting_.sunColor;
        constants.ambientColor = lighting_.ambientColor;
        constants.groundAmbientColor = lighting_.groundAmbientColor;
        constants.fogColor = lighting_.fogColor;
        constants.fogParameters = lighting_.fogParameters;
        constants.cameraPosition = {
            camera_.position.x, camera_.position.y, camera_.position.z, 1.0f
        };
        const float cameraCosPitch = std::cos(camera_.pitch);
        constants.cameraForward = {
            std::sin(camera_.yaw) * cameraCosPitch,
            std::sin(camera_.pitch),
            std::cos(camera_.yaw) * cameraCosPitch,
            0.0f
        };
        for (UINT index = 0; index < lighting_.lightCount; ++index) {
            constants.lightPositionRange[index] = lighting_.lights[index].positionRange;
            constants.lightColorIntensity[index] = lighting_.lights[index].colorIntensity;
            constants.lightDirectionType[index] = lighting_.lights[index].directionType;
            constants.lightParameters[index] = lighting_.lights[index].parameters;
        }
        constants.lightCount.x = static_cast<float>(lighting_.lightCount);
        FillLocalShadowConstants(constants);
        constants.materialFlags.z = lighting_.exposure;
        constants.materialFlags.w = lighting_.toneMapping ? 1.0f : 0.0f;
        constants.environmentParameters = {
            skyboxTexture_ ? 1.0f : 0.0f,
            8.0f,
            0.0f,
            0.0f
        };
        constants.volumetricParameters.x =
            lighting_.volumetricEnabled ? 1.0f : 0.0f;
        constants.volumetricParameters.y = lighting_.volumetricIntensity;
        constants.volumetricParameters.z = lighting_.volumetricAnisotropy;
        ID3D11ShaderResourceView* shadowTexture = shadowShaderView_.Get();
        context_->PSSetShaderResources(5, 1, &shadowTexture);
        ID3D11ShaderResourceView* localShadowTexture = localShadowShaderView_.Get();
        context_->PSSetShaderResources(7, 1, &localShadowTexture);
        ID3D11ShaderResourceView* environmentTexture = skyboxTexture_.Get();
        context_->PSSetShaderResources(6, 1, &environmentTexture);
        context_->PSSetSamplers(1, 1, shadowSampler_.GetAddressOf());
        context_->PSSetSamplers(2, 1, environmentSampler_.GetAddressOf());
        context_->UpdateSubresource(constantBuffer_.Get(), 0, nullptr, &constants, 0, 0);

        constexpr UINT strides[] = { sizeof(Vertex), sizeof(InstanceData) };
        constexpr UINT offsets[] = { 0, 0 };
        ID3D11Buffer* buffers[] = {
            geometries_[ShapeIndex(Shape::Block)].vertices.Get(),
            playerInstanceBuffer_.Get()
        };
        context_->IASetVertexBuffers(0, static_cast<UINT>(std::size(buffers)), buffers, strides, offsets);
        context_->IASetIndexBuffer(
            geometries_[ShapeIndex(Shape::Block)].indices.Get(), DXGI_FORMAT_R32_UINT, 0);
        context_->DrawIndexedInstanced(
            geometries_[ShapeIndex(Shape::Block)].indexCount, playerInstanceCount_, 0, 0, 0);

        if (cameraFollowCurrentDistance_ > 0.35f &&
            !avatarEquipmentRenderItems_.empty() &&
            UpdateAvatarEquipmentInstanceBuffer()) {
            context_->PSSetSamplers(0, 1, sampler_.GetAddressOf());
            for (size_t index = 0; index < avatarEquipmentRenderItems_.size(); ++index) {
                const AvatarEquipmentRenderItem& item =
                    avatarEquipmentRenderItems_[index];
                const auto drawGeometry = [&](const GeometryBuffer& geometry,
                                              ID3D11ShaderResourceView* texture) {
                    context_->PSSetShaderResources(0, 1, &texture);
                    constants.materialFlags.x = texture ? 1.0f : 0.0f;
                    context_->UpdateSubresource(
                        constantBuffer_.Get(), 0, nullptr, &constants, 0, 0);
                    ID3D11Buffer* equipmentBuffers[] = {
                        geometry.vertices.Get(), avatarEquipmentInstanceBuffer_.Get()
                    };
                    context_->IASetVertexBuffers(
                        0,
                        static_cast<UINT>(std::size(equipmentBuffers)),
                        equipmentBuffers,
                        strides,
                        offsets);
                    context_->IASetIndexBuffer(
                        geometry.indices.Get(), DXGI_FORMAT_R32_UINT, 0);
                    context_->DrawIndexedInstanced(
                        geometry.indexCount,
                        1,
                        0,
                        0,
                        static_cast<UINT>(index));
                };
                if (!item.materialSections.empty()) {
                    for (const AvatarEquipmentMaterialDraw& section :
                         item.materialSections) {
                        drawGeometry(section.geometry, section.texture.Get());
                    }
                } else {
                    const GeometryBuffer& geometry = item.hasCustomGeometry
                        ? item.customGeometry
                        : geometries_[ShapeIndex(item.shape)];
                    drawGeometry(geometry, item.texture.Get());
                }
            }
            ID3D11ShaderResourceView* noTexture = nullptr;
            context_->PSSetShaderResources(0, 1, &noTexture);
        }
    }

    std::array<InstanceData, kPlayerAvatarPartCount> MakePlayerInstances(
        const gbnet::PlayerState* remote = nullptr) const {
        std::array<float, 4> limbRotations = player_.LimbRotations();
        gbavatar::RemoteAvatarAnimator::Transform remoteTransform{};
        bool remoteSitting = false;
        if (remote) {
            const auto animation = remoteAvatarAnimations_.find(remote->userId);
            if (animation == remoteAvatarAnimations_.end()) {
                remoteTransform = { remote->x, remote->y, remote->z, remote->face };
            } else {
                limbRotations = animation->second.LimbRotations();
                remoteTransform = animation->second.RenderTransform();
                remoteSitting = animation->second.IsSitting();
            }
        }
        const auto playerColor = [this](size_t index, std::string_view fallback) {
            return ParseColor(lighting_.playerColors[index], ParseColor(fallback, { 1, 1, 1, 1 }));
        };
        const auto avatarColor = [&](size_t index, std::string_view fallback) {
            if (remote && !remote->avatarColors[index].empty()) {
                return ParseColor(remote->avatarColors[index], ParseColor(fallback, { 1, 1, 1, 1 }));
            }
            if (remote && index == 1 && !remote->avatarColor.empty()) {
                return ParseColor(remote->avatarColor, ParseColor(fallback, { 1, 1, 1, 1 }));
            }
            return playerColor(index, fallback);
        };
        gbavatar::AppearanceColors appearance{};
        appearance[gbavatar::ColorIndex(gbavatar::ColorSlot::Head)] =
            avatarColor(0, "#f5cd30");
        appearance[gbavatar::ColorIndex(gbavatar::ColorSlot::Torso)] =
            avatarColor(1, "#0a52a0");
        appearance[gbavatar::ColorIndex(gbavatar::ColorSlot::LeftArm)] =
            avatarColor(2, "#f5cd30");
        appearance[gbavatar::ColorIndex(gbavatar::ColorSlot::RightArm)] =
            avatarColor(3, "#f5cd30");
        appearance[gbavatar::ColorIndex(gbavatar::ColorSlot::LeftLeg)] =
            avatarColor(4, "#4b6b3b");
        appearance[gbavatar::ColorIndex(gbavatar::ColorSlot::RightLeg)] =
            avatarColor(5, "#4b6b3b");
        appearance[gbavatar::ColorIndex(gbavatar::ColorSlot::Shirt)] =
            avatarColor(6, "#0a52a0");
        appearance[gbavatar::ColorIndex(gbavatar::ColorSlot::Face)] =
            ParseColor("#1b2a35", { 1, 1, 1, 1 });
        if (!remote) for (const gbavatar::EquipmentItem& item : lighting_.avatarEquipment.items) {
            if (item.color.empty()) continue;
            const XMFLOAT4 color = ParseColor(item.color, { 1, 1, 1, 1 });
            switch (item.slot) {
            case gbavatar::EquipmentSlot::Face:
                appearance[gbavatar::ColorIndex(gbavatar::ColorSlot::Face)] = color;
                break;
            case gbavatar::EquipmentSlot::Shirt:
                appearance[gbavatar::ColorIndex(gbavatar::ColorSlot::Shirt)] = color;
                break;
            case gbavatar::EquipmentSlot::Pants:
                appearance[gbavatar::ColorIndex(gbavatar::ColorSlot::LeftLeg)] = color;
                appearance[gbavatar::ColorIndex(gbavatar::ColorSlot::RightLeg)] = color;
                break;
            default:
                break;
            }
        }
        const XMFLOAT3 avatarPosition = remote
            ? XMFLOAT3{
                remoteTransform.x,
                remoteTransform.y - (remoteSitting ? gbavatar::kSittingRenderOffsetY : 0.0f),
                remoteTransform.z
            }
            : XMFLOAT3{
                player_.position.x,
                player_.position.y -
                    (player_.IsSitting() ? gbavatar::kSittingRenderOffsetY : 0.0f),
                player_.position.z
            };
        const gbavatar::RenderInstances rendered =
            gbavatar::BuildRenderInstances(
                gbavatar::kR6Definition,
                avatarPosition,
                remote ? remoteTransform.facing : player_.facing,
                limbRotations,
                appearance);
        std::array<InstanceData, kPlayerAvatarPartCount> instances{};
        for (size_t index = 0; index < rendered.size(); ++index) {
            instances[index].world = rendered[index].world;
            instances[index].normal = rendered[index].normal;
            instances[index].tint = rendered[index].tint;
            instances[index].surface = rendered[index].surface;
        }
        return instances;
    }

    void UpdateRemoteAvatarAnimations(float delta) {
        const gbnet::Snapshot network = nativeSession_.GetSnapshot();
        UpdateNetworkDynamicBodies(network);
        for (auto iterator = remoteAvatarAnimations_.begin();
             iterator != remoteAvatarAnimations_.end();) {
            const uint64_t userId = iterator->first;
            const bool playerPresent = std::any_of(
                network.players.begin(), network.players.end(),
                [&network, userId](const gbnet::PlayerState& player) {
                    return player.userId == userId &&
                        player.userId != network.userId;
                });
            if (playerPresent) ++iterator;
            else iterator = remoteAvatarAnimations_.erase(iterator);
        }
        if (network.playerUpdateSequence != lastRemotePlayerUpdateSequence_) {
            for (const gbnet::PlayerState& player : network.players) {
                if (player.userId == network.userId) continue;
                remoteAvatarAnimations_[player.userId].PushSnapshot(
                    player.x, player.y, player.z, player.face, player.grounded);
            }
            lastRemotePlayerUpdateSequence_ = network.playerUpdateSequence;
        }
        for (auto& [userId, animator] : remoteAvatarAnimations_) {
            (void)userId;
            animator.Update(delta);
            const auto& transform = animator.RenderTransform();
            const gbphysics::Vec3 position{ transform.x, transform.y, transform.z };
            const bool sitting = std::any_of(
                seatSurfaces_.begin(), seatSurfaces_.end(),
                [&animator, &position](const gbavatar::SeatSurface& seat) {
                    return gbavatar::IsSeatContact(position, animator.Grounded(), seat);
                });
            animator.SetSitting(sitting);
        }
    }

    void UpdateNetworkDynamicBodies(const gbnet::Snapshot& network) {
        networkSessionConnected_ = network.connected;
        localPhysicsUserId_ = network.userId;
        if (!network.connected) {
            dynamicPhysicsOwnerUserId_ = 0;
            remotePhysicsAuthority_ = false;
            physicsOwnershipClaimRequested_ = false;
            physicsOwnershipClaimSentDuringContact_ = false;
            return;
        }

        const gbnet::PlayerState* owner = nullptr;
        for (const gbnet::PlayerState& player : network.players) {
            if (!player.dynamicBodies.empty()) {
                owner = &player;
                break;
            }
        }
        dynamicPhysicsOwnerUserId_ = owner ? owner->userId : 0;
        remotePhysicsAuthority_ = owner && owner->userId != network.userId;
        if (owner && owner->userId == network.userId) {
            physicsOwnershipClaimRequested_ = false;
        }
        if (network.playerUpdateSequence == lastRemotePhysicsUpdateSequence_) return;
        lastRemotePhysicsUpdateSequence_ = network.playerUpdateSequence;
        if (!remotePhysicsAuthority_ || !owner) return;

        for (const gbnet::ReplicatedBodyState& remoteBody : owner->dynamicBodies) {
            const auto found = dynamicBodyIndicesByNetworkId_.find(remoteBody.id);
            if (found == dynamicBodyIndicesByNetworkId_.end() ||
                found->second >= dynamicBodies_.size()) {
                continue;
            }
            DynamicBodyState& state = dynamicBodies_[found->second];
            const gbphysics::Vec3 previous = state.body.position;
            state.body.position = {
                remoteBody.position.x, remoteBody.position.y, remoteBody.position.z
            };
            state.body.rotation = {
                remoteBody.rotation.x, remoteBody.rotation.y, remoteBody.rotation.z
            };
            state.body.velocity = {
                remoteBody.velocity.x, remoteBody.velocity.y, remoteBody.velocity.z
            };
            state.body.angularVelocity = {
                remoteBody.angularVelocity.x,
                remoteBody.angularVelocity.y,
                remoteBody.angularVelocity.z
            };
            state.body.grounded = remoteBody.grounded;
            state.pendingNetworkDisplacement.x += state.body.position.x - previous.x;
            state.pendingNetworkDisplacement.y += state.body.position.y - previous.y;
            state.pendingNetworkDisplacement.z += state.body.position.z - previous.z;
        }
    }

    bool UpdatePlayerInstanceBuffer() {
        D3D11_MAPPED_SUBRESOURCE mapped{};
        const HRESULT result = context_->Map(
            playerInstanceBuffer_.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped);
        if (FAILED(result)) {
            ShowFailure(L"Could not update the player instance.", result);
            PostQuitMessage(1);
            return false;
        }
        auto* instances = static_cast<InstanceData*>(mapped.pData);
        UINT instanceCount = 0;
        const bool includeLocalPlayer = cameraFollowCurrentDistance_ > 0.35f;
        if (includeLocalPlayer) {
            const auto localInstances = MakePlayerInstances();
            std::memcpy(
                instances,
                localInstances.data(),
                sizeof(InstanceData) * kPlayerAvatarPartCount);
            instanceCount = kPlayerAvatarPartCount;
        }
        const gbnet::Snapshot network = nativeSession_.GetSnapshot();
        for (const gbnet::PlayerState& player : network.players) {
            if (player.userId == network.userId || instanceCount >=
                    kPlayerAvatarPartCount * kMaximumSessionPlayers) {
                continue;
            }
            const auto remoteInstances = MakePlayerInstances(&player);
            std::memcpy(
                instances + instanceCount,
                remoteInstances.data(),
                sizeof(InstanceData) * kPlayerAvatarPartCount);
            instanceCount += kPlayerAvatarPartCount;
        }
        playerInstanceCount_ = instanceCount;
        context_->Unmap(playerInstanceBuffer_.Get(), 0);
        return true;
    }

    bool UpdateAvatarEquipmentInstanceBuffer() {
        if (avatarEquipmentRenderItems_.empty()) return true;
        D3D11_MAPPED_SUBRESOURCE mapped{};
        const HRESULT result = context_->Map(
            avatarEquipmentInstanceBuffer_.Get(),
            0,
            D3D11_MAP_WRITE_DISCARD,
            0,
            &mapped);
        if (FAILED(result)) {
            if (!avatarEquipmentBufferWarningIssued_) {
                ReportAvatarEquipmentWarning(
                    "the equipment instance buffer could not be updated");
                avatarEquipmentBufferWarningIssued_ = true;
            }
            return false;
        }

        auto* instances = static_cast<InstanceData*>(mapped.pData);
        for (size_t index = 0; index < avatarEquipmentRenderItems_.size(); ++index) {
            const AvatarEquipmentRenderItem& renderItem =
                avatarEquipmentRenderItems_[index];
            const gbavatar::EquipmentItem& item = renderItem.item;
            const XMMATRIX local =
                XMMatrixScaling(
                    renderItem.dimensions.x * item.scale.x,
                    renderItem.dimensions.y * item.scale.y,
                    renderItem.dimensions.z * item.scale.z) *
                XMMatrixTranslation(
                    renderItem.localOffset.x * item.scale.x,
                    renderItem.localOffset.y * item.scale.y,
                    renderItem.localOffset.z * item.scale.z) *
                XMMatrixRotationRollPitchYaw(
                    item.rotation.x, item.rotation.y, item.rotation.z) *
                XMMatrixTranslation(item.offset.x, item.offset.y, item.offset.z);
            const XMMATRIX attachment = gbavatar::BuildAttachmentTransform(
                gbavatar::kR6Definition,
                item.attachTo,
                {
                    player_.position.x,
                    player_.position.y -
                        (player_.IsSitting() ? gbavatar::kSittingRenderOffsetY : 0.0f),
                    player_.position.z
                },
                player_.facing,
                player_.LimbRotations());
            const XMMATRIX world = local * attachment;
            XMVECTOR determinant{};
            const XMMATRIX normal =
                XMMatrixTranspose(XMMatrixInverse(&determinant, world));
            InstanceData& instance = instances[index];
            XMStoreFloat4x4(&instance.world, world);
            XMStoreFloat4x4(&instance.normal, normal);
            instance.tint = renderItem.tint;
            instance.surface = { 0.55f, 0.15f, 0.0f, 0.0f };
            instance.emissive = {};
        }
        context_->Unmap(avatarEquipmentInstanceBuffer_.Get(), 0);
        return true;
    }

    bool UpdateShadowCamera() {
        if (!lighting_.shadowsEnabled) return false;
        constexpr float radius = 60.0f;
        constexpr float lightDistance = 180.0f;
        const float texelSize = (radius * 2.0f) / static_cast<float>(kShadowMapSize);
        const XMFLOAT3 target{
            std::round(camera_.position.x / texelSize) * texelSize,
            std::round(camera_.position.y / texelSize) * texelSize,
            std::round(camera_.position.z / texelSize) * texelSize
        };
        const bool moved =
            !std::isfinite(shadowTarget_.x) ||
            target.x != shadowTarget_.x || target.y != shadowTarget_.y || target.z != shadowTarget_.z;
        if (moved) {
            shadowTarget_ = target;
            shadowDirty_ = true;
        }

        XMVECTOR sunDirection = XMVector3Normalize(XMLoadFloat4(&lighting_.sunDirection));
        if (XMVectorGetX(XMVector3LengthSq(sunDirection)) < 0.0001f) {
            sunDirection = XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f);
        }
        const XMVECTOR targetPosition = XMLoadFloat3(&target);
        const XMVECTOR eyePosition = targetPosition + sunDirection * lightDistance;
        XMVECTOR up = XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f);
        if (std::abs(XMVectorGetX(XMVector3Dot(sunDirection, up))) > 0.98f) {
            up = XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f);
        }
        const XMMATRIX lightView = XMMatrixLookAtLH(eyePosition, targetPosition, up);
        const XMMATRIX lightProjection = XMMatrixOrthographicLH(
            radius * 2.0f, radius * 2.0f, 1.0f, lightDistance * 2.0f);
        XMStoreFloat4x4(&shadowViewProjection_, lightView * lightProjection);
        return shadowDirty_;
    }

    bool UpdateAnimatedCoins() {
        for (DrawBatch& batch : batches_) {
            if (!batch.animatedCoins || !batch.instances) continue;
            if (batch.baseCoinInstances.size() != batch.coinPartIndices.size()) {
                ShowFailure(L"The animated coin batch is inconsistent.", E_UNEXPECTED);
                return false;
            }
            D3D11_MAPPED_SUBRESOURCE mapped{};
            const HRESULT result = context_->Map(
                batch.instances.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped);
            if (FAILED(result)) {
                ShowFailure(L"Could not update animated coin instances.", result);
                return false;
            }
            auto* instances = static_cast<InstanceData*>(mapped.pData);
            for (size_t i = 0; i < batch.baseCoinInstances.size(); ++i) {
                const size_t partIndex = batch.coinPartIndices[i];
                if (partIndex >= parts_.size()) {
                    context_->Unmap(batch.instances.Get(), 0);
                    ShowFailure(L"An animated coin no longer belongs to the loaded world.", E_UNEXPECTED);
                    return false;
                }
                instances[i] = batch.baseCoinInstances[i];
                const ScenePart& part = parts_[partIndex];
                const XMFLOAT3 center = part.position;
                const float bob = std::sin(gameplayElapsed_ * 2.0f + static_cast<float>(partIndex)) * 0.2f;
                const XMMATRIX world = XMLoadFloat4x4(&instances[i].world) *
                    XMMatrixTranslation(-center.x, -center.y, -center.z) *
                    XMMatrixRotationY(gameplayElapsed_ * 2.5f) *
                    XMMatrixTranslation(center.x, center.y + bob, center.z);
                XMVECTOR determinant{};
                const XMMATRIX normal = XMMatrixTranspose(XMMatrixInverse(&determinant, world));
                XMStoreFloat4x4(&instances[i].world, world);
                XMStoreFloat4x4(&instances[i].normal, normal);
            }
            context_->Unmap(batch.instances.Get(), 0);
        }
        return true;
    }

    void RebuildNameOcclusionWorld() {
        std::vector<gbphysics::Aabb> bounds;
        bounds.reserve(parts_.size());
        for (size_t index = 0; index < parts_.size(); ++index) {
            const ScenePart& part = parts_[index];
            if (!part.visible || part.water || part.dynamicBody ||
                part.shape == Shape::Terrain || part.color.w < 0.98f ||
                (part.hasTextureTint && part.textureTint.w < 0.98f)) {
                continue;
            }

            const XMMATRIX world = part.hasWorldTransform
                ? XMLoadFloat4x4(&part.worldTransform)
                : XMMatrixScaling(part.size.x, part.size.y, part.size.z) *
                    XMMatrixRotationRollPitchYaw(
                        part.rotation.x, part.rotation.y, part.rotation.z) *
                    XMMatrixTranslation(part.position.x, part.position.y, part.position.z);
            XMFLOAT3 localMinimum{ -0.5f, -0.5f, -0.5f };
            XMFLOAT3 localMaximum{ 0.5f, 0.5f, 0.5f };
            if (part.customGeometry && !part.customGeometry->vertices.empty()) {
                localMinimum = {
                    std::numeric_limits<float>::max(),
                    std::numeric_limits<float>::max(),
                    std::numeric_limits<float>::max()
                };
                localMaximum = {
                    std::numeric_limits<float>::lowest(),
                    std::numeric_limits<float>::lowest(),
                    std::numeric_limits<float>::lowest()
                };
                for (const Vertex& vertex : part.customGeometry->vertices) {
                    localMinimum.x = std::min(localMinimum.x, vertex.position.x);
                    localMinimum.y = std::min(localMinimum.y, vertex.position.y);
                    localMinimum.z = std::min(localMinimum.z, vertex.position.z);
                    localMaximum.x = std::max(localMaximum.x, vertex.position.x);
                    localMaximum.y = std::max(localMaximum.y, vertex.position.y);
                    localMaximum.z = std::max(localMaximum.z, vertex.position.z);
                }
            }
            gbphysics::Aabb partBounds{
                { std::numeric_limits<float>::max(), std::numeric_limits<float>::max(),
                  std::numeric_limits<float>::max() },
                { std::numeric_limits<float>::lowest(), std::numeric_limits<float>::lowest(),
                  std::numeric_limits<float>::lowest() }
            };
            for (float x : { localMinimum.x, localMaximum.x }) {
                for (float y : { localMinimum.y, localMaximum.y }) {
                    for (float z : { localMinimum.z, localMaximum.z }) {
                        XMFLOAT3 corner{};
                        XMStoreFloat3(&corner, XMVector3TransformCoord(
                            XMVectorSet(x, y, z, 1.0f), world));
                        partBounds.minimum.x = std::min(partBounds.minimum.x, corner.x);
                        partBounds.minimum.y = std::min(partBounds.minimum.y, corner.y);
                        partBounds.minimum.z = std::min(partBounds.minimum.z, corner.z);
                        partBounds.maximum.x = std::max(partBounds.maximum.x, corner.x);
                        partBounds.maximum.y = std::max(partBounds.maximum.y, corner.y);
                        partBounds.maximum.z = std::max(partBounds.maximum.z, corner.z);
                    }
                }
            }
            partBounds.entityId = index + 1;
            bounds.push_back(partBounds);
        }
        nameOcclusionWorld_.Rebuild(std::move(bounds));
    }

    static gbphysics::Aabb ScriptPartBounds(const ScenePart& part, uint64_t entityId) {
        const float cosine = std::cos(part.rotation.y);
        const float sine = std::sin(part.rotation.y);
        const float halfX = part.size.x * 0.5f;
        const float halfY = part.size.y * 0.5f;
        const float halfZ = part.size.z * 0.5f;
        const float extentX = std::abs(cosine) * halfX + std::abs(sine) * halfZ;
        const float extentZ = std::abs(sine) * halfX + std::abs(cosine) * halfZ;
        gbphysics::Aabb bounds{
            { part.position.x - extentX,
              part.position.y - halfY,
              part.position.z - extentZ },
            { part.position.x + extentX,
              part.position.y + halfY,
              part.position.z + extentZ }
        };
        if (std::abs(part.rotation.y) > 0.000001f) {
            bounds.shape = gbphysics::ColliderShape::OrientedBox;
            bounds.orientedCenter = {
                part.position.x, part.position.y, part.position.z
            };
            bounds.orientedAxes = {{
                { cosine, 0.0f, -sine },
                { 0.0f, 1.0f, 0.0f },
                { sine, 0.0f, cosine }
            }};
            bounds.orientedHalfExtents = { halfX, halfY, halfZ };
        }
        bounds.entityId = entityId;
        return bounds;
    }

    bool UpdateLuaScripts(float delta) {
        if (!luaSession_.IsStarted()) return true;
        const gblua::StepResult step = luaSession_.Step(delta);
        luaHeartbeatCallbacksRun_ += step.callbacksRun;
        luaHeartbeatFailedCount_ += step.callbacksFailed;
        luaCreatedPartCount_ = step.createdParts.size();
        for (const std::string& message : step.messages) {
            const std::string line = "[GreenBlox Lua] " + message + "\n";
            OutputDebugStringA(line.c_str());
        }
        for (const std::string& error : step.errors) {
            const std::string line = "[GreenBlox Lua heartbeat error] " + error + "\n";
            OutputDebugStringA(line.c_str());
        }

        bool rebuildBatches = false;
        bool rebuildCollisions = false;
        bool visualsChanged = false;
        std::vector<std::pair<uint64_t, gbphysics::Vec3>> frameDisplacements;
        struct FrameRotation {
            uint64_t entityId;
            gbphysics::Vec3 previousCenter;
            float deltaRadians;
        };
        std::vector<FrameRotation> frameRotations;
        const auto findPart = [&](uint64_t id) {
            return std::find_if(luaPartIndices_.begin(), luaPartIndices_.end(),
                [id](const auto& entry) { return entry.first == id; });
        };
        const auto applyPart = [&](ScenePart& target, const gblua::CreatedPart& source) {
            const float rotationY =
                source.rotationY * 0.017453292519943295769f;
            const bool transformChanged =
                target.position.x != source.position[0] ||
                target.position.y != source.position[1] ||
                target.position.z != source.position[2] ||
                target.size.x != source.size[0] ||
                target.size.y != source.size[1] ||
                target.size.z != source.size[2] ||
                target.rotation.y != rotationY;
            const XMFLOAT4 color{
                std::clamp(source.color[0], 0.0f, 1.0f),
                std::clamp(source.color[1], 0.0f, 1.0f),
                std::clamp(source.color[2], 0.0f, 1.0f),
                1.0f
            };
            const bool colorChanged =
                target.color.x != color.x || target.color.y != color.y ||
                target.color.z != color.z || target.color.w != color.w;
            target.position = { source.position[0], source.position[1], source.position[2] };
            target.size = { source.size[0], source.size[1], source.size[2] };
            target.rotation = { 0.0f, rotationY, 0.0f };
            target.color = color;
            target.visible = true;
            target.scriptedPart = true;
            return std::pair{ transformChanged, colorChanged };
        };

        for (const gblua::PartChange& change : step.partChanges) {
            auto entry = findPart(change.id);
            if (change.kind == gblua::PartChange::Kind::Created) {
                if (entry == luaPartIndices_.end()) {
                    if (parts_.size() >= kMaximumWorldParts) {
                        ShowFailure(L"Luau scripts exceeded the 100,000 native world-part limit.", E_OUTOFMEMORY);
                        return false;
                    }
                    ScenePart part;
                    part.scriptedPart = true;
                    const size_t partIndex = parts_.size();
                    const auto [transformChanged, colorChanged] = applyPart(part, change.part);
                    static_cast<void>(transformChanged);
                    static_cast<void>(colorChanged);
                    luaPartIndices_.emplace_back(change.id, partIndex);
                    collisionBounds_.push_back(ScriptPartBounds(part, partIndex + 1));
                    collisionPartIndices_.push_back(partIndex);
                    parts_.push_back(part);
                    rebuildBatches = true;
                    rebuildCollisions = true;
                    visualsChanged = true;
                    continue;
                }
                if (entry->second >= parts_.size()) {
                    ShowFailure(L"A Luau-created part no longer belongs to the loaded world.", E_UNEXPECTED);
                    return false;
                }
                ScenePart& part = parts_[entry->second];
                const bool wasVisible = part.visible;
                const auto [transformChanged, colorChanged] = applyPart(part, change.part);
                if (!wasVisible) {
                    const bool hasCollider = std::find(
                        collisionPartIndices_.begin(), collisionPartIndices_.end(), entry->second) !=
                        collisionPartIndices_.end();
                    if (!hasCollider) {
                        collisionBounds_.push_back(ScriptPartBounds(part, entry->second + 1));
                        collisionPartIndices_.push_back(entry->second);
                    }
                    rebuildBatches = true;
                    rebuildCollisions = true;
                } else if (transformChanged) {
                    rebuildCollisions = true;
                }
                visualsChanged = visualsChanged || transformChanged || colorChanged || !wasVisible;
            } else if (change.kind == gblua::PartChange::Kind::Updated) {
                if (entry == luaPartIndices_.end() || entry->second >= parts_.size()) {
                    ShowFailure(L"A Luau part update references an unknown native part.", E_UNEXPECTED);
                    return false;
                }
                const ScenePart& previousPart = parts_[entry->second];
                const gbphysics::Vec3 displacement{
                    change.part.position[0] - previousPart.position.x,
                    change.part.position[1] - previousPart.position.y,
                    change.part.position[2] - previousPart.position.z
                };
                const float nextRotationY =
                    change.part.rotationY * 0.017453292519943295769f;
                const float rotationDelta = std::remainder(
                    nextRotationY - previousPart.rotation.y,
                    6.28318530717958647692f);
                const gbphysics::Vec3 previousCenter{
                    previousPart.position.x,
                    previousPart.position.y,
                    previousPart.position.z
                };
                const auto [transformChanged, colorChanged] =
                    applyPart(parts_[entry->second], change.part);
                if (displacement.x != 0.0f || displacement.y != 0.0f ||
                    displacement.z != 0.0f) {
                    frameDisplacements.emplace_back(entry->second + 1, displacement);
                }
                if (rotationDelta != 0.0f) {
                    frameRotations.push_back({
                        entry->second + 1, previousCenter, rotationDelta
                    });
                }
                rebuildCollisions = rebuildCollisions || transformChanged;
                visualsChanged = visualsChanged || transformChanged || colorChanged;
            } else {
                if (entry == luaPartIndices_.end() || entry->second >= parts_.size()) {
                    ShowFailure(L"A Luau part removal references an unknown native part.", E_UNEXPECTED);
                    return false;
                }
                ScenePart& part = parts_[entry->second];
                if (part.visible) {
                    part.visible = false;
                    rebuildBatches = true;
                    rebuildCollisions = true;
                    visualsChanged = true;
                }
            }
        }

        if (rebuildCollisions) {
            if (collisionBounds_.size() != collisionPartIndices_.size()) {
                ShowFailure(L"The Studio collision-part mapping is inconsistent.", E_UNEXPECTED);
                return false;
            }
            std::vector<gbphysics::Aabb> updatedBounds;
            std::vector<size_t> updatedPartIndices;
            updatedBounds.reserve(collisionBounds_.size());
            updatedPartIndices.reserve(collisionPartIndices_.size());
            for (size_t index = 0; index < collisionBounds_.size(); ++index) {
                const size_t partIndex = collisionPartIndices_[index];
                if (partIndex >= parts_.size()) {
                    ShowFailure(L"A Studio collider no longer belongs to the loaded world.", E_UNEXPECTED);
                    return false;
                }
                const ScenePart& part = parts_[partIndex];
                if (part.scriptedPart && !part.visible) continue;
                updatedBounds.push_back(part.scriptedPart
                    ? ScriptPartBounds(part, partIndex + 1)
                    : collisionBounds_[index]);
                updatedPartIndices.push_back(partIndex);
            }
            collisionBounds_ = std::move(updatedBounds);
            collisionPartIndices_ = std::move(updatedPartIndices);
            collisionWorld_.Rebuild(collisionBounds_, terrainSurfaces_);
            RebuildNameOcclusionWorld();
            terrainColliderCount_ = collisionWorld_.TerrainCount();
        }
        for (const auto& [entityId, displacement] : frameDisplacements) {
            if (!collisionWorld_.SetFrameDisplacement(entityId, displacement)) {
                ShowFailure(L"A moving Luau platform no longer has a collision surface.", E_UNEXPECTED);
                return false;
            }
        }
        for (const FrameRotation& rotation : frameRotations) {
            if (!collisionWorld_.SetFrameRotationY(
                    rotation.entityId, rotation.previousCenter, rotation.deltaRadians)) {
                ShowFailure(L"A rotating Luau platform no longer has a collision surface.", E_UNEXPECTED);
                return false;
            }
        }

        if (rebuildBatches) {
            std::vector<DrawBatch> updatedBatches;
            std::vector<TransparentPart> updatedTransparentParts;
            ComPtr<ID3D11Buffer> updatedTransparentBuffer;
            if (!BuildBatches(
                    parts_, updatedBatches, updatedTransparentParts, updatedTransparentBuffer,
                    worldWater_ ? &*worldWater_ : nullptr)) {
                return false;
            }
            batches_ = std::move(updatedBatches);
            transparentParts_ = std::move(updatedTransparentParts);
            transparentInstanceBuffer_ = std::move(updatedTransparentBuffer);
        }
        if (visualsChanged) shadowDirty_ = true;
        return true;
    }

    bool UpdateDynamicBodies(float delta) {
        bool moved = false;
        std::vector<gbphysics::DynamicBody*> bodies;
        bodies.reserve(dynamicBodies_.size());
        std::vector<gbphysics::Vec3> previousPositions;
        previousPositions.reserve(dynamicBodies_.size());
        for (DynamicBodyState& state : dynamicBodies_) {
            if (state.partIndex >= parts_.size()) {
                ShowFailure(L"A dynamic rigid body no longer belongs to the loaded world.", E_UNEXPECTED);
                return false;
            }
            bodies.push_back(&state.body);
            previousPositions.push_back(state.body.position);
        }
        if (!remotePhysicsAuthority_ &&
            !dynamicPhysics_.StepWorld(bodies, delta, collisionWorld_)) {
            ShowFailure(L"Dynamic rigid-body simulation received invalid state.", E_INVALIDARG);
            return false;
        }

        for (size_t index = 0; index < dynamicBodies_.size(); ++index) {
            DynamicBodyState& state = dynamicBodies_[index];
            state.frameDisplacement = {
                state.body.position.x - previousPositions[index].x +
                    state.pendingNetworkDisplacement.x,
                state.body.position.y - previousPositions[index].y +
                    state.pendingNetworkDisplacement.y,
                state.body.position.z - previousPositions[index].z +
                    state.pendingNetworkDisplacement.z
            };
            state.pendingNetworkDisplacement = {};
            ScenePart& part = parts_[state.partIndex];
            const XMFLOAT3 nextPosition{
                state.body.position.x, state.body.position.y, state.body.position.z
            };
            const XMFLOAT3 nextRotation{
                state.body.rotation.x, state.body.rotation.y, state.body.rotation.z
            };
            moved = moved || nextPosition.x != part.position.x ||
                nextPosition.y != part.position.y || nextPosition.z != part.position.z;
            moved = moved || nextRotation.x != part.rotation.x ||
                nextRotation.y != part.rotation.y || nextRotation.z != part.rotation.z;
            part.position = nextPosition;
            part.rotation = nextRotation;
            const XMMATRIX world =
                XMMatrixScaling(part.size.x, part.size.y, part.size.z) *
                XMMatrixRotationRollPitchYaw(part.rotation.x, part.rotation.y, part.rotation.z) *
                XMMatrixTranslation(part.position.x, part.position.y, part.position.z);
            XMStoreFloat4x4(&part.worldTransform, world);

            for (GameplayTrigger& trigger : gameplayTriggers_) {
                if (trigger.partIndex != state.partIndex) continue;
                trigger.bounds = {
                    { part.position.x - part.size.x * 0.5f,
                      part.position.y - part.size.y * 0.5f,
                      part.position.z - part.size.z * 0.5f },
                    { part.position.x + part.size.x * 0.5f,
                      part.position.y + part.size.y * 0.5f,
                      part.position.z + part.size.z * 0.5f }
                };
                if (trigger.kind == GameplayTriggerKind::Checkpoint) {
                    trigger.respawn = {
                        part.position.x,
                        trigger.bounds.maximum.y +
                            gbphysics::PlayerController::HalfHeight() + 0.05f,
                        part.position.z
                    };
                }
            }
        }
        if (!RebuildDynamicBodyCollisionWorld()) return false;
        if (moved) shadowDirty_ = true;

        return true;
    }

    bool UpdateDynamicBodyInstanceBuffers() {
        for (DrawBatch& batch : batches_) {
            if (!batch.dynamicInstances) continue;
            if (batch.dynamicPartIndices.size() != batch.baseDynamicInstances.size()) {
                ShowFailure(L"A dynamic instance batch has inconsistent part data.", E_UNEXPECTED);
                return false;
            }
            D3D11_MAPPED_SUBRESOURCE mapped{};
            const HRESULT result = context_->Map(
                batch.instances.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped);
            if (FAILED(result)) {
                ShowFailure(L"Could not update dynamic rigid-body instances.", result);
                return false;
            }
            auto* instances = static_cast<InstanceData*>(mapped.pData);
            for (size_t index = 0; index < batch.dynamicPartIndices.size(); ++index) {
                const size_t partIndex = batch.dynamicPartIndices[index];
                if (partIndex >= parts_.size()) {
                    context_->Unmap(batch.instances.Get(), 0);
                    ShowFailure(L"A dynamic instance references a missing world part.", E_UNEXPECTED);
                    return false;
                }
                const ScenePart& part = parts_[partIndex];
                const XMMATRIX world =
                    XMMatrixScaling(part.size.x * 0.5f, part.size.y * 0.5f, part.size.z * 0.5f) *
                    XMMatrixRotationRollPitchYaw(part.rotation.x, part.rotation.y, part.rotation.z) *
                    XMMatrixTranslation(part.position.x, part.position.y, part.position.z);
                XMVECTOR determinant{};
                const XMMATRIX normal = XMMatrixTranspose(XMMatrixInverse(&determinant, world));
                instances[index] = batch.baseDynamicInstances[index];
                instances[index].tint = part.color;
                XMStoreFloat4x4(&instances[index].world, world);
                XMStoreFloat4x4(&instances[index].normal, normal);
            }
            context_->Unmap(batch.instances.Get(), 0);
        }
        return true;
    }

    bool RebuildDynamicBodyCollisionWorld() {
        std::vector<gbphysics::Aabb> colliders;
        std::unordered_map<uint64_t, size_t> indicesById;
        std::unordered_map<std::string, size_t> networkIndicesById;
        colliders.reserve(dynamicBodies_.size());
        indicesById.reserve(dynamicBodies_.size());
        networkIndicesById.reserve(dynamicBodies_.size());
        for (size_t index = 0; index < dynamicBodies_.size(); ++index) {
            const DynamicBodyState& state = dynamicBodies_[index];
            if (state.partIndex >= parts_.size()) {
                ShowFailure(L"A dynamic rigid body no longer belongs to the loaded world.", E_UNEXPECTED);
                return false;
            }
            const uint64_t entityId = state.partIndex + 1;
            gbphysics::Aabb bounds = gbphysics::DynamicBodyBounds(state.body);
            bounds.entityId = entityId;
            bounds.cameraIgnore = true;
            bounds.frameDisplacement = state.frameDisplacement;
            bounds.dynamicBody = true;
            bounds.mass = state.body.mass;
            bounds.velocity = state.body.velocity;
            bounds.restitution = state.body.restitution;
            bounds.angularVelocity = state.body.angularVelocity;
            const gbphysics::DynamicBodyRotationBasis basis =
                gbphysics::GetDynamicBodyRotationBasis(state.body.rotation);
            bounds.centerOfMass = state.body.position;
            if (state.body.wedge) {
                bounds.centerOfMass.x += basis.xAxis.x * (state.body.halfExtents.x / 3.0f) -
                    basis.yAxis.x * (state.body.halfExtents.y / 3.0f);
                bounds.centerOfMass.y += basis.xAxis.y * (state.body.halfExtents.x / 3.0f) -
                    basis.yAxis.y * (state.body.halfExtents.y / 3.0f);
                bounds.centerOfMass.z += basis.xAxis.z * (state.body.halfExtents.x / 3.0f) -
                    basis.yAxis.z * (state.body.halfExtents.y / 3.0f);
            }
            bounds.hasCenterOfMass = true;
            if (state.body.sphere) {
                bounds.shape = gbphysics::ColliderShape::Sphere;
                bounds.radius = gbphysics::DynamicBodySphereRadius(state.body);
                bounds.segmentStart = state.body.position;
                bounds.segmentEnd = state.body.position;
            } else if (!state.body.wedge) {
                bounds.shape = gbphysics::ColliderShape::OrientedBox;
                bounds.orientedCenter = state.body.position;
                bounds.orientedAxes = {
                    basis.xAxis, basis.yAxis, basis.zAxis
                };
                bounds.orientedHalfExtents = state.body.halfExtents;
            }
            colliders.push_back(bounds);
            if (!indicesById.emplace(entityId, index).second) {
                ShowFailure(L"Dynamic rigid bodies contain duplicate entity IDs.", E_UNEXPECTED);
                return false;
            }
            if (state.networkId.empty() ||
                !networkIndicesById.emplace(state.networkId, index).second) {
                ShowFailure(L"Dynamic rigid bodies contain duplicate network IDs.", E_UNEXPECTED);
                return false;
            }
        }
        dynamicBodyCollisionWorld_.Rebuild(std::move(colliders));
        dynamicBodyIndicesById_ = std::move(indicesById);
        dynamicBodyIndicesByNetworkId_ = std::move(networkIndicesById);
        return true;
    }

    void PruneGlbGpuCache() {
        for (auto entry = glbGpuCache_.begin(); entry != glbGpuCache_.end();) {
            if (entry->second.source.expired()) entry = glbGpuCache_.erase(entry);
            else ++entry;
        }
    }

    static uint32_t NextParticleRandom(ParticleEmitterState& emitter) {
        uint32_t value = emitter.randomState;
        value ^= value >> 16;
        value *= 0x7feb352du;
        value ^= value >> 15;
        value *= 0x846ca68bu;
        value ^= value >> 16;
        emitter.randomState = value == 0 ? 1 : value;
        return emitter.randomState;
    }

    static float ParticleRandomUnit(ParticleEmitterState& emitter) {
        return static_cast<float>(NextParticleRandom(emitter) >> 8) *
            (1.0f / 16777216.0f);
    }

    void UpdateParticleEmitters(float delta) {
        if (!particleEffectsEnabled_) return;
        for (ParticleEmitterState& emitter : particleEmitters_) {
            if (emitter.sourcePartIndex < parts_.size() &&
                parts_[emitter.sourcePartIndex].hasWorldTransform) {
                emitter.worldTransform =
                    parts_[emitter.sourcePartIndex].worldTransform;
            }
            for (ParticleState& particle : emitter.particles) {
                if (particle.age < 0.0f) continue;
                particle.age += delta;
                if (particle.age >= particle.lifetime) {
                    particle.age = -1.0f;
                    continue;
                }
                particle.velocity.y += emitter.gravity * delta;
                const float dragFactor = std::exp(-emitter.drag * delta);
                particle.velocity.x *= dragFactor;
                particle.velocity.y *= dragFactor;
                particle.velocity.z *= dragFactor;
                particle.position.x += particle.velocity.x * delta;
                particle.position.y += particle.velocity.y * delta;
                particle.position.z += particle.velocity.z * delta;
            }
            if (!emitter.active || emitter.rate <= 0.0f || emitter.particles.empty()) continue;

            emitter.spawnRemainder = std::min(
                emitter.spawnRemainder + emitter.rate * delta,
                static_cast<float>(emitter.particles.size()));
            const size_t spawnCount = static_cast<size_t>(emitter.spawnRemainder);
            emitter.spawnRemainder -= static_cast<float>(spawnCount);
            for (size_t spawnIndex = 0; spawnIndex < spawnCount; ++spawnIndex) {
                auto slot = std::find_if(
                    emitter.particles.begin(), emitter.particles.end(),
                    [](const ParticleState& particle) { return particle.age < 0.0f; });
                if (slot == emitter.particles.end()) break;

                float localX = ParticleRandomUnit(emitter) - 0.5f;
                float localY = ParticleRandomUnit(emitter) - 0.5f;
                float localZ = ParticleRandomUnit(emitter) - 0.5f;
                if (emitter.shape == 1) {
                    const float z = ParticleRandomUnit(emitter) * 2.0f - 1.0f;
                    const float angle = ParticleRandomUnit(emitter) * XM_2PI;
                    const float radius = std::cbrt(ParticleRandomUnit(emitter)) * 0.5f;
                    const float radial = radius *
                        std::sqrt(std::max(0.0f, 1.0f - z * z));
                    localX = std::cos(angle) * radial;
                    localY = z * radius;
                    localZ = std::sin(angle) * radial;
                } else if (emitter.shape == 2) {
                    const float height = 1.0f -
                        std::cbrt(1.0f - ParticleRandomUnit(emitter));
                    const float angle = ParticleRandomUnit(emitter) * XM_2PI;
                    const float radius = std::sqrt(ParticleRandomUnit(emitter)) *
                        (0.5f * (1.0f - height));
                    localX = std::cos(angle) * radius;
                    localY = height - 0.5f;
                    localZ = std::sin(angle) * radius;
                }

                const XMMATRIX world = XMLoadFloat4x4(&emitter.worldTransform);
                XMFLOAT3 worldPosition{};
                XMStoreFloat3(&worldPosition, XMVector3TransformCoord(
                    XMVectorSet(localX, localY, localZ, 1.0f), world));
                const float spreadRadians = XMConvertToRadians(emitter.spreadAngle);
                const float cosine = 1.0f - ParticleRandomUnit(emitter) *
                    (1.0f - std::cos(spreadRadians));
                const float sine = std::sqrt(std::max(0.0f, 1.0f - cosine * cosine));
                const float directionAngle = ParticleRandomUnit(emitter) * XM_2PI;
                XMVECTOR localVelocity = XMVectorSet(
                    sine * std::cos(directionAngle),
                    cosine,
                    sine * std::sin(directionAngle),
                    0.0f);
                XMVECTOR worldVelocity = XMVector3TransformNormal(localVelocity, world);
                worldVelocity = XMVectorScale(
                    XMVector3Normalize(worldVelocity), emitter.speed);
                XMFLOAT3 velocity{};
                XMStoreFloat3(&velocity, worldVelocity);
                slot->position = worldPosition;
                slot->velocity = velocity;
                slot->age = 0.0f;
                slot->lifetime = emitter.lifetime *
                    (0.8f + ParticleRandomUnit(emitter) * 0.4f);
            }
        }
    }

    void DrawParticles(FXMMATRIX viewProjection, FXMVECTOR cameraDirection) {
        particleInstances_.clear();
        if (!particleEffectsEnabled_) return;
        for (const ParticleEmitterState& emitter : particleEmitters_) {
            for (const ParticleState& particle : emitter.particles) {
                if (particle.age < 0.0f || particle.lifetime <= 0.0f) continue;
                const float progress = std::clamp(particle.age / particle.lifetime, 0.0f, 1.0f);
                const auto interpolate = [progress](float start, float end) {
                    return start + (end - start) * progress;
                };
                particleInstances_.push_back({
                    particle.position,
                    emitter.size * (1.0f - 0.5f * progress),
                    {
                        interpolate(emitter.startColor.x, emitter.endColor.x),
                        interpolate(emitter.startColor.y, emitter.endColor.y),
                        interpolate(emitter.startColor.z, emitter.endColor.z),
                        interpolate(emitter.startColor.w, emitter.endColor.w) *
                            (1.0f - progress)
                    },
                    emitter.blendMode
                });
                particleInstances_.back().size = interpolate(
                    emitter.startSize, emitter.endSize);
                const float brightness = 1.0f + emitter.emissiveIntensity;
                particleInstances_.back().color.x *= brightness;
                particleInstances_.back().color.y *= brightness;
                particleInstances_.back().color.z *= brightness;
            }
        }
        if (particleInstances_.empty()) return;

        const XMFLOAT3 cameraPosition = camera_.position;
        const auto distanceSquared = [&cameraPosition](const ParticleInstance& particle) {
            const float dx = particle.position.x - cameraPosition.x;
            const float dy = particle.position.y - cameraPosition.y;
            const float dz = particle.position.z - cameraPosition.z;
            return dx * dx + dy * dy + dz * dz;
        };
        std::stable_sort(particleInstances_.begin(), particleInstances_.end(),
            [&distanceSquared](const ParticleInstance& left, const ParticleInstance& right) {
                if (left.blendMode != right.blendMode) {
                    return left.blendMode < right.blendMode;
                }
                return distanceSquared(left) > distanceSquared(right);
            });
        const auto firstAdditive = std::find_if(
            particleInstances_.begin(), particleInstances_.end(),
            [](const ParticleInstance& particle) { return particle.blendMode > 0; });
        const UINT alphaCount = static_cast<UINT>(
            std::distance(particleInstances_.begin(), firstAdditive));
        const UINT additiveCount = static_cast<UINT>(
            std::distance(firstAdditive, particleInstances_.end()));

        D3D11_MAPPED_SUBRESOURCE mapped{};
        const HRESULT mapResult = context_->Map(
            particleInstanceBuffer_.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped);
        if (FAILED(mapResult)) {
            ShowFailure(L"Could not update particle instances.", mapResult);
            PostQuitMessage(1);
            return;
        }
        std::memcpy(mapped.pData, particleInstances_.data(),
            particleInstances_.size() * sizeof(ParticleInstance));
        context_->Unmap(particleInstanceBuffer_.Get(), 0);

        XMVECTOR worldUp = XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f);
        XMVECTOR cameraRight = XMVector3Normalize(
            XMVector3Cross(worldUp, cameraDirection));
        if (XMVectorGetX(XMVector3LengthSq(cameraRight)) < 0.0001f) {
            cameraRight = XMVectorSet(1.0f, 0.0f, 0.0f, 0.0f);
        }
        const XMVECTOR cameraUp = XMVector3Normalize(
            XMVector3Cross(cameraDirection, cameraRight));
        ParticleSceneConstants constants{};
        XMStoreFloat4x4(&constants.viewProjection, viewProjection);
        XMStoreFloat4(&constants.cameraRight, cameraRight);
        XMStoreFloat4(&constants.cameraUp, cameraUp);
        context_->UpdateSubresource(
            particleConstantBuffer_.Get(), 0, nullptr, &constants, 0, 0);

        constexpr float blendFactors[] = { 0.0f, 0.0f, 0.0f, 0.0f };
        context_->OMSetDepthStencilState(transparentDepthState_.Get(), 0);
        context_->IASetInputLayout(particleInputLayout_.Get());
        context_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        context_->VSSetShader(particleVertexShader_.Get(), nullptr, 0);
        context_->PSSetShader(particlePixelShader_.Get(), nullptr, 0);
        context_->VSSetConstantBuffers(1, 1, particleConstantBuffer_.GetAddressOf());
        constexpr UINT strides[] = { sizeof(ParticleVertex), sizeof(ParticleInstance) };
        constexpr UINT offsets[] = { 0, 0 };
        ID3D11Buffer* buffers[] = {
            particleQuadBuffer_.Get(), particleInstanceBuffer_.Get()
        };
        context_->IASetVertexBuffers(
            0, static_cast<UINT>(std::size(buffers)), buffers, strides, offsets);
        if (alphaCount > 0) {
            context_->OMSetBlendState(blendState_.Get(), blendFactors, 0xFFFFFFFF);
            context_->DrawInstanced(6, alphaCount, 0, 0);
        }
        if (additiveCount > 0) {
            context_->OMSetBlendState(
                additiveBlendState_.Get(), blendFactors, 0xFFFFFFFF);
            context_->DrawInstanced(6, additiveCount, 0, alphaCount);
        }
        context_->OMSetBlendState(nullptr, blendFactors, 0xFFFFFFFF);
        context_->OMSetDepthStencilState(depthState_.Get(), 0);
    }

    void ResolveLinearDepth() {
        D3D11_VIEWPORT viewport{};
        viewport.Width = static_cast<float>(width_);
        viewport.Height = static_cast<float>(height_);
        viewport.MinDepth = 0.0f;
        viewport.MaxDepth = 1.0f;
        context_->RSSetViewports(1, &viewport);
        context_->RSSetState(rasterizerState_.Get());
        constexpr float blendFactors[] = { 0.0f, 0.0f, 0.0f, 0.0f };
        context_->OMSetBlendState(nullptr, blendFactors, 0xFFFFFFFF);
        context_->OMSetDepthStencilState(nullptr, 0);
        context_->OMSetRenderTargets(
            1, linearDepthResolveRenderTarget_.GetAddressOf(), nullptr);
        context_->IASetInputLayout(nullptr);
        context_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        context_->VSSetShader(postVertexShader_.Get(), nullptr, 0);
        context_->PSSetShader(depthResolveShader_.Get(), nullptr, 0);
        context_->VSSetConstantBuffers(1, 1, postProcessConstantBuffer_.GetAddressOf());
        context_->PSSetConstantBuffers(1, 1, postProcessConstantBuffer_.GetAddressOf());
        const PostProcessConstants constants{
            { static_cast<float>(sampleCount_), 0.0f, 0.0f, 0.0f }, {}
        };
        context_->UpdateSubresource(
            postProcessConstantBuffer_.Get(), 0, nullptr, &constants, 0, 0);
        ID3D11ShaderResourceView* multisampledDepth = linearDepthMsaaShaderView_.Get();
        context_->PSSetShaderResources(3, 1, &multisampledDepth);
        context_->Draw(3, 0);
        ID3D11ShaderResourceView* noDepth = nullptr;
        context_->PSSetShaderResources(3, 1, &noDepth);
        context_->OMSetRenderTargets(0, nullptr, nullptr);
        context_->IASetInputLayout(inputLayout_.Get());
        context_->VSSetShader(vertexShader_.Get(), nullptr, 0);
        context_->PSSetShader(pixelShader_.Get(), nullptr, 0);
        context_->VSSetConstantBuffers(0, 1, constantBuffer_.GetAddressOf());
        context_->PSSetConstantBuffers(0, 1, constantBuffer_.GetAddressOf());
        context_->OMSetDepthStencilState(depthState_.Get(), 0);
        context_->RSSetState(rasterizerState_.Get());
    }

    void DrawPostProcess(GpuProfileFrame* profileFrame) {
        const UINT bloomWidth = std::max<UINT>(1, width_ / 2);
        const UINT bloomHeight = std::max<UINT>(1, height_ / 2);
        const auto setViewport = [this](UINT width, UINT height) {
            D3D11_VIEWPORT viewport{};
            viewport.Width = static_cast<float>(width);
            viewport.Height = static_cast<float>(height);
            viewport.MinDepth = 0.0f;
            viewport.MaxDepth = 1.0f;
            context_->RSSetViewports(1, &viewport);
        };
        const auto setConstants = [this](XMFLOAT4 parameters, XMFLOAT4 texelAndDirection) {
            const PostProcessConstants constants{ parameters, texelAndDirection };
            context_->UpdateSubresource(
                postProcessConstantBuffer_.Get(), 0, nullptr, &constants, 0, 0);
        };
        ID3D11ShaderResourceView* source = sceneShaderView_.Get();
        ID3D11ShaderResourceView* noResources[3]{};
        constexpr float blendFactors[] = { 0.0f, 0.0f, 0.0f, 0.0f };
        context_->OMSetBlendState(nullptr, blendFactors, 0xFFFFFFFF);
        context_->OMSetDepthStencilState(nullptr, 0);
        context_->IASetInputLayout(nullptr);
        context_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        context_->VSSetShader(postVertexShader_.Get(), nullptr, 0);
        context_->VSSetConstantBuffers(1, 1, postProcessConstantBuffer_.GetAddressOf());
        context_->PSSetConstantBuffers(1, 1, postProcessConstantBuffer_.GetAddressOf());
        context_->PSSetSamplers(0, 1, postSampler_.GetAddressOf());

        if (lighting_.bloomIntensity > 0.0f) {
            setViewport(bloomWidth, bloomHeight);
            context_->OMSetRenderTargets(1, bloomRenderTargetA_.GetAddressOf(), nullptr);
            context_->PSSetShader(bloomExtractShader_.Get(), nullptr, 0);
            setConstants({
                lighting_.bloomThreshold, lighting_.bloomThreshold * 0.5f,
                0.0f, 0.0f
            }, {});
            context_->PSSetShaderResources(0, 1, &source);
            context_->Draw(3, 0);
            context_->PSSetShaderResources(0, 1, noResources);

            source = bloomShaderViewA_.Get();
            context_->OMSetRenderTargets(1, bloomRenderTargetB_.GetAddressOf(), nullptr);
            context_->PSSetShader(bloomBlurShader_.Get(), nullptr, 0);
            setConstants({}, { 1.0f / bloomWidth, 1.0f / bloomHeight, 1.0f, 0.0f });
            context_->PSSetShaderResources(0, 1, &source);
            context_->Draw(3, 0);
            context_->PSSetShaderResources(0, 1, noResources);

            source = bloomShaderViewB_.Get();
            context_->OMSetRenderTargets(1, bloomRenderTargetA_.GetAddressOf(), nullptr);
            setConstants({}, { 1.0f / bloomWidth, 1.0f / bloomHeight, 0.0f, 1.0f });
            context_->PSSetShaderResources(0, 1, &source);
            context_->Draw(3, 0);
            context_->PSSetShaderResources(0, 1, noResources);
        }
        if (profileFrame) {
            context_->End(profileFrame->stageEnds[
                static_cast<size_t>(GpuProfileStage::Bloom)].Get());
        }

        setViewport(width_, height_);
        context_->OMSetRenderTargets(1, backBufferRenderTarget_.GetAddressOf(), nullptr);
        context_->PSSetShader(compositeShader_.Get(), nullptr, 0);
        setConstants({
            lighting_.bloomThreshold, lighting_.bloomIntensity, lighting_.exposure,
            lighting_.toneMapping ? 1.0f : 0.0f
        }, {
            1.0f / width_,
            1.0f / height_,
            2.0f,
            lighting_.ssaoEnabled ? lighting_.ssaoIntensity : 0.0f
        });
        ID3D11ShaderResourceView* compositeResources[] = {
            sceneShaderView_.Get(), bloomShaderViewA_.Get(),
            linearDepthShaderView_.Get()
        };
        context_->PSSetShaderResources(
            0, static_cast<UINT>(std::size(compositeResources)), compositeResources);
        context_->Draw(3, 0);
        context_->PSSetShaderResources(0, 3, noResources);
        if (profileFrame) {
            context_->End(profileFrame->stageEnds[
                static_cast<size_t>(GpuProfileStage::Composite)].Get());
        }
        context_->OMSetRenderTargets(0, nullptr, nullptr);
        context_->IASetInputLayout(inputLayout_.Get());
        context_->VSSetShader(vertexShader_.Get(), nullptr, 0);
        context_->PSSetShader(pixelShader_.Get(), nullptr, 0);
        context_->VSSetConstantBuffers(0, 1, constantBuffer_.GetAddressOf());
        context_->PSSetConstantBuffers(0, 1, constantBuffer_.GetAddressOf());
        context_->OMSetDepthStencilState(depthState_.Get(), 0);
        context_->RSSetState(rasterizerState_.Get());
    }

    void DrawShadowMap() {
        if (!UpdateShadowCamera()) return;
        const gbrender::Frustum shadowFrustum = gbrender::ExtractFrustum(
            XMLoadFloat4x4(&shadowViewProjection_));
        shadowDirty_ = false;
        ID3D11ShaderResourceView* noResources[6]{};
        context_->PSSetShaderResources(0, static_cast<UINT>(std::size(noResources)), noResources);

        D3D11_VIEWPORT viewport{};
        viewport.Width = static_cast<float>(kShadowMapSize);
        viewport.Height = static_cast<float>(kShadowMapSize);
        viewport.MinDepth = 0.0f;
        viewport.MaxDepth = 1.0f;
        context_->RSSetViewports(1, &viewport);
        context_->RSSetState(shadowRasterizerState_.Get());
        context_->OMSetDepthStencilState(depthState_.Get(), 0);
        context_->OMSetRenderTargets(0, nullptr, shadowDepthView_.Get());
        context_->ClearDepthStencilView(shadowDepthView_.Get(), D3D11_CLEAR_DEPTH, 1.0f, 0);
        context_->VSSetShader(shadowVertexShader_.Get(), nullptr, 0);
        context_->PSSetShader(nullptr, nullptr, 0);

        SceneConstants constants{};
        XMStoreFloat4x4(&constants.shadowViewProjection, XMLoadFloat4x4(&shadowViewProjection_));
        context_->UpdateSubresource(constantBuffer_.Get(), 0, nullptr, &constants, 0, 0);
        context_->VSSetConstantBuffers(0, 1, constantBuffer_.GetAddressOf());

        constexpr UINT strides[] = { sizeof(Vertex), sizeof(InstanceData) };
        constexpr UINT offsets[] = { 0, 0 };
        for (const DrawBatch& batch : batches_) {
            if (batch.transparent) continue;
            if (batch.hasGeometryBounds &&
                !gbrender::Intersects(shadowFrustum, batch.geometryBounds)) continue;
            const GeometryBuffer& geometry = batch.hasCustomGeometry
                ? batch.customGeometry
                : geometries_[ShapeIndex(batch.shape)];
            ID3D11Buffer* buffers[] = { geometry.vertices.Get(), batch.instances.Get() };
            context_->IASetVertexBuffers(0, static_cast<UINT>(std::size(buffers)), buffers, strides, offsets);
            context_->IASetIndexBuffer(geometry.indices.Get(), DXGI_FORMAT_R32_UINT, 0);
            context_->DrawIndexedInstanced(geometry.indexCount, batch.instanceCount, 0, 0, 0);
        }
        if (playerMode_ && cameraFollowCurrentDistance_ > 0.35f && UpdatePlayerInstanceBuffer()) {
            ID3D11Buffer* buffers[] = {
                geometries_[ShapeIndex(Shape::Block)].vertices.Get(),
                playerInstanceBuffer_.Get()
            };
            context_->IASetVertexBuffers(0, static_cast<UINT>(std::size(buffers)), buffers, strides, offsets);
            context_->IASetIndexBuffer(
                geometries_[ShapeIndex(Shape::Block)].indices.Get(), DXGI_FORMAT_R32_UINT, 0);
            context_->DrawIndexedInstanced(
                geometries_[ShapeIndex(Shape::Block)].indexCount, kPlayerAvatarPartCount, 0, 0, 0);
        }
        context_->OMSetRenderTargets(0, nullptr, nullptr);
    }

    void FillLocalShadowConstants(SceneConstants& constants) const {
        constants.localShadowLightIndices = { -1.0f, -1.0f, 0.0f, 0.0f };
        for (size_t slot = 0; slot < lighting_.localShadowLightCount; ++slot) {
            if (slot == 0) {
                constants.localShadowLightIndices.x =
                    static_cast<float>(lighting_.localShadowLightIndices[slot]);
            } else {
                constants.localShadowLightIndices.y =
                    static_cast<float>(lighting_.localShadowLightIndices[slot]);
            }
        }
        for (size_t index = 0; index < localShadowViewProjections_.size(); ++index) {
            constants.localShadowViewProjection[index] = localShadowViewProjections_[index];
        }
    }

    void DrawLocalShadowMaps() {
        if (!lighting_.shadowsEnabled || lighting_.localShadowLightCount == 0) return;
        ID3D11ShaderResourceView* noLocalShadow = nullptr;
        context_->PSSetShaderResources(7, 1, &noLocalShadow);
        context_->VSSetShader(shadowVertexShader_.Get(), nullptr, 0);
        context_->PSSetShader(nullptr, nullptr, 0);
        context_->VSSetConstantBuffers(0, 1, constantBuffer_.GetAddressOf());
        context_->RSSetState(shadowRasterizerState_.Get());
        context_->OMSetDepthStencilState(depthState_.Get(), 0);

        D3D11_VIEWPORT viewport{};
        viewport.Width = static_cast<float>(kLocalShadowMapSize);
        viewport.Height = static_cast<float>(kLocalShadowMapSize);
        viewport.MinDepth = 0.0f;
        viewport.MaxDepth = 1.0f;
        context_->RSSetViewports(1, &viewport);

        const std::array<XMFLOAT3, 6> pointDirections{{
            { 1.0f, 0.0f, 0.0f }, { -1.0f, 0.0f, 0.0f },
            { 0.0f, 1.0f, 0.0f }, { 0.0f, -1.0f, 0.0f },
            { 0.0f, 0.0f, 1.0f }, { 0.0f, 0.0f, -1.0f }
        }};
        const std::array<XMFLOAT3, 6> pointUps{{
            { 0.0f, 1.0f, 0.0f }, { 0.0f, 1.0f, 0.0f },
            { 0.0f, 0.0f, -1.0f }, { 0.0f, 0.0f, 1.0f },
            { 0.0f, 1.0f, 0.0f }, { 0.0f, 1.0f, 0.0f }
        }};
        constexpr UINT strides[] = { sizeof(Vertex), sizeof(InstanceData) };
        constexpr UINT offsets[] = { 0, 0 };

        for (UINT slot = 0; slot < lighting_.localShadowLightCount; ++slot) {
            const UINT lightIndex = lighting_.localShadowLightIndices[slot];
            if (lightIndex >= lighting_.lightCount) continue;
            const SceneLighting::Light& light = lighting_.lights[lightIndex];
            const bool pointLight = light.directionType.w < 0.5f;
            const UINT faceCount = pointLight ? kLocalShadowFacesPerLight : 1;
            const XMVECTOR eye = XMVectorSet(
                light.positionRange.x, light.positionRange.y,
                light.positionRange.z, 1.0f);
            const float nearPlane = std::min(0.1f, light.positionRange.w * 0.5f);
            const float fov = pointLight
                ? XM_PIDIV2
                : 2.0f * std::acos(std::clamp(light.parameters.x, -0.99f, 0.99f));
            const XMMATRIX projection = XMMatrixPerspectiveFovLH(
                fov, 1.0f, nearPlane, light.positionRange.w);

            for (UINT face = 0; face < faceCount; ++face) {
                XMFLOAT3 direction = pointLight
                    ? pointDirections[face]
                    : XMFLOAT3{
                        light.directionType.x,
                        light.directionType.y,
                        light.directionType.z
                    };
                XMFLOAT3 up = pointLight
                    ? pointUps[face]
                    : XMFLOAT3{ 0.0f, 1.0f, 0.0f };
                if (!pointLight &&
                    std::abs(direction.x * up.x + direction.y * up.y +
                        direction.z * up.z) > 0.98f) {
                    up = { 0.0f, 0.0f, 1.0f };
                }
                const XMMATRIX view = XMMatrixLookToLH(
                    eye, XMVector3Normalize(XMLoadFloat3(&direction)),
                    XMLoadFloat3(&up));
                const XMMATRIX viewProjection = view * projection;
                const size_t matrixIndex =
                    static_cast<size_t>(slot * kLocalShadowFacesPerLight + face);
                XMStoreFloat4x4(
                    &localShadowViewProjections_[matrixIndex], viewProjection);
                const gbrender::Frustum frustum =
                    gbrender::ExtractFrustum(viewProjection);

                SceneConstants constants{};
                XMStoreFloat4x4(&constants.shadowViewProjection, viewProjection);
                context_->UpdateSubresource(
                    constantBuffer_.Get(), 0, nullptr, &constants, 0, 0);
                context_->OMSetRenderTargets(
                    0, nullptr, localShadowDepthViews_[matrixIndex].Get());
                context_->ClearDepthStencilView(
                    localShadowDepthViews_[matrixIndex].Get(),
                    D3D11_CLEAR_DEPTH, 1.0f, 0);

                for (const DrawBatch& batch : batches_) {
                    if (batch.transparent || (batch.hasGeometryBounds &&
                        !gbrender::Intersects(frustum, batch.geometryBounds))) continue;
                    const GeometryBuffer& geometry = batch.hasCustomGeometry
                        ? batch.customGeometry
                        : geometries_[ShapeIndex(batch.shape)];
                    ID3D11Buffer* buffers[] = {
                        geometry.vertices.Get(), batch.instances.Get()
                    };
                    context_->IASetVertexBuffers(
                        0, static_cast<UINT>(std::size(buffers)), buffers, strides, offsets);
                    context_->IASetIndexBuffer(
                        geometry.indices.Get(), DXGI_FORMAT_R32_UINT, 0);
                    context_->DrawIndexedInstanced(
                        geometry.indexCount, batch.instanceCount, 0, 0, 0);
                }
                if (playerMode_ && cameraFollowCurrentDistance_ > 0.35f &&
                    UpdatePlayerInstanceBuffer()) {
                    ID3D11Buffer* buffers[] = {
                        geometries_[ShapeIndex(Shape::Block)].vertices.Get(),
                        playerInstanceBuffer_.Get()
                    };
                    context_->IASetVertexBuffers(
                        0, static_cast<UINT>(std::size(buffers)), buffers, strides, offsets);
                    context_->IASetIndexBuffer(
                        geometries_[ShapeIndex(Shape::Block)].indices.Get(),
                        DXGI_FORMAT_R32_UINT, 0);
                    context_->DrawIndexedInstanced(
                        geometries_[ShapeIndex(Shape::Block)].indexCount,
                        kPlayerAvatarPartCount, 0, 0, 0);
                }
                context_->OMSetRenderTargets(0, nullptr, nullptr);
            }
        }
    }

    bool UpdateVisibleInstanceBuffer(
        DrawBatch& batch, const gbrender::Frustum& frustum) {
        if (batch.cullingInstances.empty()) return true;
        batch.visibleInstances.clear();
        for (const InstanceData& instance : batch.cullingInstances) {
            if (gbrender::Intersects(
                    frustum, gbrender::TransformUnitBox(instance.world))) {
                batch.visibleInstances.push_back(instance);
            }
        }
        batch.visibleInstanceCount =
            static_cast<UINT>(batch.visibleInstances.size());
        if (batch.visibleInstanceCount == batch.instanceCount ||
            batch.visibleInstances.empty()) return true;

        if (!batch.visibleInstanceBuffer) {
            D3D11_BUFFER_DESC description{};
            description.ByteWidth = static_cast<UINT>(
                batch.cullingInstances.size() * sizeof(InstanceData));
            description.Usage = D3D11_USAGE_DYNAMIC;
            description.BindFlags = D3D11_BIND_VERTEX_BUFFER;
            description.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
            const HRESULT result = device_->CreateBuffer(
                &description, nullptr, batch.visibleInstanceBuffer.GetAddressOf());
            if (FAILED(result)) {
                ShowFailure(L"Could not allocate a culled instance buffer.", result);
                return false;
            }
        }

        D3D11_MAPPED_SUBRESOURCE mapped{};
        const HRESULT result = context_->Map(
            batch.visibleInstanceBuffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped);
        if (FAILED(result)) {
            ShowFailure(L"Could not update culled instances.", result);
            return false;
        }
        std::memcpy(
            mapped.pData, batch.visibleInstances.data(),
            batch.visibleInstances.size() * sizeof(InstanceData));
        context_->Unmap(batch.visibleInstanceBuffer.Get(), 0);
        return true;
    }

    void DrawBatches(FXMMATRIX viewProjection) {
        const gbrender::Frustum frustum = gbrender::ExtractFrustum(viewProjection);
        visibleStaticInstanceCount_ = 0;
        totalCullableInstanceCount_ = 0;
        for (DrawBatch& batch : batches_) {
            if (batch.transparent || batch.cullingInstances.empty()) continue;
            if (!UpdateVisibleInstanceBuffer(batch, frustum)) {
                PostQuitMessage(1);
                return;
            }
            totalCullableInstanceCount_ += batch.instanceCount;
            visibleStaticInstanceCount_ += batch.visibleInstanceCount;
        }

        SceneConstants constants{};
        XMStoreFloat4x4(&constants.viewProjection, viewProjection);
        constants.sunDirection = lighting_.sunDirection;
        constants.sunColor = lighting_.sunColor;
        constants.ambientColor = lighting_.ambientColor;
        constants.groundAmbientColor = lighting_.groundAmbientColor;
        constants.fogColor = lighting_.fogColor;
        constants.fogParameters = lighting_.fogParameters;
        constants.cameraPosition = {
            camera_.position.x, camera_.position.y, camera_.position.z, 1.0f
        };
        const float batchCameraCosPitch = std::cos(camera_.pitch);
        constants.cameraForward = {
            std::sin(camera_.yaw) * batchCameraCosPitch,
            std::sin(camera_.pitch),
            std::cos(camera_.yaw) * batchCameraCosPitch,
            0.0f
        };
        for (UINT index = 0; index < lighting_.lightCount; ++index) {
            constants.lightPositionRange[index] = lighting_.lights[index].positionRange;
            constants.lightColorIntensity[index] = lighting_.lights[index].colorIntensity;
            constants.lightDirectionType[index] = lighting_.lights[index].directionType;
            constants.lightParameters[index] = lighting_.lights[index].parameters;
        }
        constants.lightCount.x = static_cast<float>(lighting_.lightCount);
        constants.materialFlags.z = lighting_.exposure;
        constants.materialFlags.w = lighting_.toneMapping ? 1.0f : 0.0f;
        constants.environmentParameters = {
            skyboxTexture_ ? 1.0f : 0.0f,
            8.0f,
            0.0f,
            0.0f
        };
        constants.volumetricParameters.x =
            lighting_.volumetricEnabled ? 1.0f : 0.0f;
        constants.volumetricParameters.y = lighting_.volumetricIntensity;
        constants.volumetricParameters.z = lighting_.volumetricAnisotropy;
        XMStoreFloat4x4(&constants.shadowViewProjection, XMLoadFloat4x4(&shadowViewProjection_));
        constants.shadowParameters = {
            lighting_.shadowsEnabled ? 1.0f : 0.0f,
            1.0f / static_cast<float>(kShadowMapSize),
            0.58f,
            0.0012f
        };
        FillLocalShadowConstants(constants);
        constants.waterParameters.x = gameplayElapsed_;
        ID3D11ShaderResourceView* shadowTexture = shadowShaderView_.Get();
        context_->PSSetShaderResources(5, 1, &shadowTexture);
        ID3D11ShaderResourceView* localShadowTexture = localShadowShaderView_.Get();
        context_->PSSetShaderResources(7, 1, &localShadowTexture);
        ID3D11ShaderResourceView* environmentTexture = skyboxTexture_.Get();
        context_->PSSetShaderResources(6, 1, &environmentTexture);
        context_->PSSetSamplers(1, 1, shadowSampler_.GetAddressOf());
        context_->PSSetSamplers(2, 1, environmentSampler_.GetAddressOf());

        constexpr UINT strides[] = { sizeof(Vertex), sizeof(InstanceData) };
        constexpr UINT offsets[] = { 0, 0 };
        const auto drawBatch = [&](const DrawBatch& batch) {
            if (batch.hasGeometryBounds &&
                !gbrender::Intersects(frustum, batch.geometryBounds)) return;
            UINT instanceCount = batch.instanceCount;
            ID3D11Buffer* instanceBuffer = batch.instances.Get();
            if (!batch.cullingInstances.empty()) {
                instanceCount = batch.visibleInstanceCount;
                if (instanceCount == 0) return;
                if (instanceCount < batch.instanceCount) {
                    instanceBuffer = batch.visibleInstanceBuffer.Get();
                }
            }
            constants.materialFlags.x = batch.texture ? 1.0f : 0.0f;
            constants.materialFlags.y = batch.proceduralTerrain ? 1.0f : 0.0f;
            constants.materialMapFlags = {
                batch.normalMapTexture ? 1.0f : 0.0f,
                batch.roughnessMapTexture ? 1.0f : 0.0f,
                batch.metalnessMapTexture ? 1.0f : 0.0f,
                batch.emissiveMapTexture ? 1.0f : 0.0f
            };
            context_->UpdateSubresource(constantBuffer_.Get(), 0, nullptr, &constants, 0, 0);
            ID3D11ShaderResourceView* texture = batch.texture.Get();
            ID3D11ShaderResourceView* materialMaps[] = {
                batch.normalMapTexture.Get(),
                batch.roughnessMapTexture.Get(),
                batch.metalnessMapTexture.Get(),
                batch.emissiveMapTexture.Get()
            };
            context_->PSSetShaderResources(0, 1, &texture);
            context_->PSSetShaderResources(1, static_cast<UINT>(std::size(materialMaps)), materialMaps);
            context_->PSSetSamplers(0, 1, sampler_.GetAddressOf());
            const GeometryBuffer& geometry = batch.hasCustomGeometry
                ? batch.customGeometry
                : geometries_[ShapeIndex(batch.shape)];
            ID3D11Buffer* buffers[] = { geometry.vertices.Get(), instanceBuffer };
            context_->IASetVertexBuffers(0, static_cast<UINT>(std::size(buffers)), buffers, strides, offsets);
            context_->IASetIndexBuffer(geometry.indices.Get(), DXGI_FORMAT_R32_UINT, 0);
            context_->DrawIndexedInstanced(geometry.indexCount, instanceCount, 0, 0, 0);
        };
        for (const DrawBatch& batch : batches_) {
            if (!batch.transparent) drawBatch(batch);
        }
        ID3D11ShaderResourceView* noTexture = nullptr;
        context_->PSSetShaderResources(0, 1, &noTexture);
        ID3D11ShaderResourceView* noMaterialMaps[4]{};
        context_->PSSetShaderResources(1, static_cast<UINT>(std::size(noMaterialMaps)), noMaterialMaps);
        constants.materialFlags.x = 0.0f;
        constants.materialFlags.y = 0.0f;
        constants.materialMapFlags = {};
        context_->UpdateSubresource(constantBuffer_.Get(), 0, nullptr, &constants, 0, 0);
        if (playerMode_) DrawPlayer(viewProjection);

        std::vector<const DrawBatch*> transparentTerrain;
        for (const DrawBatch& batch : batches_) {
            if (batch.transparent) transparentTerrain.push_back(&batch);
        }
        const auto distanceSquared = [this](const XMFLOAT3& point) {
            const float x = point.x - camera_.position.x;
            const float y = point.y - camera_.position.y;
            const float z = point.z - camera_.position.z;
            return x * x + y * y + z * z;
        };
        std::stable_sort(transparentTerrain.begin(), transparentTerrain.end(),
            [&](const DrawBatch* left, const DrawBatch* right) {
                return distanceSquared(left->center) > distanceSquared(right->center);
            });
        if (!transparentTerrain.empty()) {
            constexpr float blendFactors[] = { 0.0f, 0.0f, 0.0f, 0.0f };
            context_->OMSetDepthStencilState(transparentDepthState_.Get(), 0);
            context_->OMSetBlendState(blendState_.Get(), blendFactors, 0xFFFFFFFF);
            for (const DrawBatch* batch : transparentTerrain) drawBatch(*batch);
            context_->OMSetBlendState(nullptr, blendFactors, 0xFFFFFFFF);
            context_->OMSetDepthStencilState(depthState_.Get(), 0);
            context_->PSSetShaderResources(0, 1, &noTexture);
            context_->PSSetShaderResources(1, static_cast<UINT>(std::size(noMaterialMaps)), noMaterialMaps);
            constants.materialFlags.x = 0.0f;
            constants.materialFlags.y = 0.0f;
            constants.materialMapFlags = {};
            context_->UpdateSubresource(constantBuffer_.Get(), 0, nullptr, &constants, 0, 0);
        }
        if (transparentParts_.empty()) return;
        std::stable_sort(transparentParts_.begin(), transparentParts_.end(), [&distanceSquared](const auto& left, const auto& right) {
            return distanceSquared(left.center) > distanceSquared(right.center);
        });

        D3D11_MAPPED_SUBRESOURCE mapped{};
        const HRESULT mapResult = context_->Map(
            transparentInstanceBuffer_.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped);
        if (FAILED(mapResult)) {
            ShowFailure(L"Could not update transparent instances.", mapResult);
            PostQuitMessage(1);
            return;
        }
        auto* instanceData = static_cast<InstanceData*>(mapped.pData);
        for (size_t index = 0; index < transparentParts_.size(); ++index) {
            instanceData[index] = transparentParts_[index].instance;
        }
        context_->Unmap(transparentInstanceBuffer_.Get(), 0);

        constexpr float blendFactors[] = { 0.0f, 0.0f, 0.0f, 0.0f };
        context_->OMSetDepthStencilState(transparentDepthState_.Get(), 0);
        context_->OMSetBlendState(blendState_.Get(), blendFactors, 0xFFFFFFFF);
        for (UINT index = 0; index < transparentParts_.size(); ++index) {
            const TransparentPart& part = transparentParts_[index];
            constants.materialFlags.x = part.texture ? 1.0f : 0.0f;
            constants.materialFlags.y = 0.0f;
            constants.materialMapFlags = {
                part.normalMapTexture ? 1.0f : 0.0f,
                part.roughnessMapTexture ? 1.0f : 0.0f,
                part.metalnessMapTexture ? 1.0f : 0.0f,
                part.emissiveMapTexture ? 1.0f : 0.0f
            };
            context_->UpdateSubresource(constantBuffer_.Get(), 0, nullptr, &constants, 0, 0);
            ID3D11ShaderResourceView* texture = part.texture.Get();
            ID3D11ShaderResourceView* materialMaps[] = {
                part.normalMapTexture.Get(),
                part.roughnessMapTexture.Get(),
                part.metalnessMapTexture.Get(),
                part.emissiveMapTexture.Get()
            };
            context_->PSSetShaderResources(0, 1, &texture);
            context_->PSSetShaderResources(
                1, static_cast<UINT>(std::size(materialMaps)), materialMaps);
            context_->PSSetSamplers(0, 1, sampler_.GetAddressOf());
            const GeometryBuffer& geometry = part.hasCustomGeometry
                ? part.customGeometry
                : geometries_[ShapeIndex(part.shape)];
            ID3D11Buffer* buffers[] = { geometry.vertices.Get(), transparentInstanceBuffer_.Get() };
            context_->IASetVertexBuffers(0, static_cast<UINT>(std::size(buffers)), buffers, strides, offsets);
            context_->IASetIndexBuffer(geometry.indices.Get(), DXGI_FORMAT_R32_UINT, 0);
            context_->DrawIndexedInstanced(geometry.indexCount, 1, 0, 0, index);
        }
        context_->OMSetBlendState(nullptr, blendFactors, 0xFFFFFFFF);
        context_->OMSetDepthStencilState(depthState_.Get(), 0);
        context_->PSSetShaderResources(0, 1, &noTexture);
        context_->PSSetShaderResources(
            1, static_cast<UINT>(std::size(noMaterialMaps)), noMaterialMaps);
        constants.materialFlags.x = 0.0f;
        constants.materialFlags.y = 0.0f;
        constants.materialMapFlags = {};
        context_->UpdateSubresource(constantBuffer_.Get(), 0, nullptr, &constants, 0, 0);
    }

    void UpdateCameraRotation(float delta) {
        const float rotationBlend = 1.0f - std::pow(0.0001f, delta / 0.028f);
        float yawDelta = std::remainder(camera_.yawTarget - camera_.yaw, XM_2PI);
        camera_.yaw += yawDelta * rotationBlend;
        camera_.pitch += (camera_.pitchTarget - camera_.pitch) * rotationBlend;
    }

    bool DrawStudioEditorOverlay(FXMMATRIX viewProjection) {
        if (!studioEditorMode_ || selectedEntityId_.empty()) return true;
        const auto selected = std::find_if(
            parts_.begin(), parts_.end(),
            [this](const ScenePart& part) { return part.entityId == selectedEntityId_; });
        if (selected == parts_.end() || !selected->visible) return true;

        const XMMATRIX objectWorld = selected->hasWorldTransform
            ? XMLoadFloat4x4(&selected->worldTransform)
            : XMMatrixScaling(selected->size.x, selected->size.y, selected->size.z) *
                XMMatrixRotationRollPitchYaw(
                    selected->rotation.x, selected->rotation.y, selected->rotation.z) *
                XMMatrixTranslation(
                    selected->position.x, selected->position.y, selected->position.z);
        std::vector<InstanceData> instances;
        std::vector<InstanceData> gizmoBlocks;
        std::vector<InstanceData> gizmoCones;
        instances.reserve(1);
        gizmoBlocks.reserve(144);
        gizmoCones.reserve(3);

        const auto makeInstance = [](FXMMATRIX world, const XMFLOAT4& color) {
            InstanceData instance{};
            XMVECTOR determinant{};
            const XMMATRIX normal = XMMatrixTranspose(XMMatrixInverse(&determinant, world));
            XMStoreFloat4x4(&instance.world, world);
            XMStoreFloat4x4(&instance.normal, normal);
            instance.tint = color;
            instance.surface = { 1.0f, 0.0f, 0.0f, 0.0f };
            instance.emissive = { color.x, color.y, color.z, 3.0f };
            return instance;
        };
        instances.push_back(makeInstance(
            XMMatrixScaling(1.025f, 1.025f, 1.025f) * objectWorld,
            { 0.48f, 0.96f, 0.82f, 1.0f }));

        if (studioToolMode_ == "move" || studioToolMode_ == "rotate" ||
            studioToolMode_ == "scale") {
            XMFLOAT3 center{};
            XMStoreFloat3(&center, XMVector3TransformCoord(
                XMVectorZero(), objectWorld));
            const float dx = camera_.position.x - center.x;
            const float dy = camera_.position.y - center.y;
            const float dz = camera_.position.z - center.z;
            const float distance = std::max(0.1f, std::sqrt(dx * dx + dy * dy + dz * dz));
            const float unitsPerPixel = 2.0f * distance *
                std::tan(XMConvertToRadians(58.0f) * 0.5f) /
                static_cast<float>(std::max<UINT>(1, height_));
            const float axisLength = std::clamp(unitsPerPixel * 78.0f, 0.12f, 100.0f);
            const float headLength = axisLength * 0.16f;
            const float thickness = std::max(0.012f, unitsPerPixel * 3.0f);
            const float headRadius = std::max(0.035f, unitsPerPixel * 5.0f);
            const std::array<XMFLOAT3, 3> axes = {
                XMFLOAT3{ 1.0f, 0.0f, 0.0f },
                XMFLOAT3{ 0.0f, 1.0f, 0.0f },
                XMFLOAT3{ 0.0f, 0.0f, 1.0f }
            };
            const std::array<XMFLOAT4, 3> colors = {
                XMFLOAT4{ 1.0f, 0.12f, 0.10f, 1.0f },
                XMFLOAT4{ 0.20f, 1.0f, 0.24f, 1.0f },
                XMFLOAT4{ 0.16f, 0.42f, 1.0f, 1.0f }
            };
            if (studioToolMode_ == "rotate") {
                constexpr size_t segments = 48;
                const float radius = axisLength * 0.88f;
                const float segmentLength =
                    2.0f * radius * std::sin(XM_PI / static_cast<float>(segments)) * 1.15f;
                const float ringThickness = std::max(0.01f, unitsPerPixel * 2.2f);
                for (size_t axisIndex = 0; axisIndex < axes.size(); ++axisIndex) {
                    for (size_t segment = 0; segment < segments; ++segment) {
                        const float angle =
                            (static_cast<float>(segment) + 0.5f) *
                            XM_2PI / static_cast<float>(segments);
                        XMFLOAT3 radial{};
                        XMFLOAT3 tangent{};
                        if (axisIndex == 0) {
                            radial = { 0.0f, std::cos(angle), std::sin(angle) };
                            tangent = { 0.0f, -std::sin(angle), std::cos(angle) };
                        } else if (axisIndex == 1) {
                            radial = { std::cos(angle), 0.0f, std::sin(angle) };
                            tangent = { -std::sin(angle), 0.0f, std::cos(angle) };
                        } else {
                            radial = { std::cos(angle), std::sin(angle), 0.0f };
                            tangent = { -std::sin(angle), std::cos(angle), 0.0f };
                        }
                        const XMFLOAT3 segmentCenter{
                            center.x + radial.x * radius,
                            center.y + radial.y * radius,
                            center.z + radial.z * radius
                        };
                        const XMFLOAT3 reference =
                            std::abs(tangent.y) > 0.95f
                            ? XMFLOAT3{ 0.0f, 0.0f, 1.0f }
                            : XMFLOAT3{ 0.0f, 1.0f, 0.0f };
                        XMFLOAT3 side{
                            reference.y * tangent.z - reference.z * tangent.y,
                            reference.z * tangent.x - reference.x * tangent.z,
                            reference.x * tangent.y - reference.y * tangent.x
                        };
                        const float sideLength = std::sqrt(
                            side.x * side.x + side.y * side.y + side.z * side.z);
                        if (!(sideLength > 1e-5f)) continue;
                        side.x /= sideLength;
                        side.y /= sideLength;
                        side.z /= sideLength;
                        const XMFLOAT3 normal{
                            tangent.y * side.z - tangent.z * side.y,
                            tangent.z * side.x - tangent.x * side.z,
                            tangent.x * side.y - tangent.y * side.x
                        };
                        const XMMATRIX segmentWorld = XMMatrixSet(
                            tangent.x * segmentLength, tangent.y * segmentLength,
                            tangent.z * segmentLength, 0.0f,
                            side.x * ringThickness, side.y * ringThickness,
                            side.z * ringThickness, 0.0f,
                            normal.x * ringThickness, normal.y * ringThickness,
                            normal.z * ringThickness, 0.0f,
                            segmentCenter.x, segmentCenter.y, segmentCenter.z, 1.0f);
                        gizmoBlocks.push_back(
                            makeInstance(segmentWorld, colors[axisIndex]));
                    }
                }
            } else {
                for (size_t axisIndex = 0; axisIndex < axes.size(); ++axisIndex) {
                    const XMFLOAT3& axis = axes[axisIndex];
                    const bool translate = studioToolMode_ == "move";
                    const float shaftLength = translate
                        ? axisLength - headLength
                        : axisLength;
                    XMFLOAT3 shaftScale{ thickness, thickness, thickness };
                    if (axisIndex == 0) shaftScale.x = shaftLength;
                    else if (axisIndex == 1) shaftScale.y = shaftLength;
                    else shaftScale.z = shaftLength;
                    const XMFLOAT3 shaftCenter{
                        center.x + axis.x * shaftLength * 0.5f,
                        center.y + axis.y * shaftLength * 0.5f,
                        center.z + axis.z * shaftLength * 0.5f
                    };
                    const XMMATRIX shaftWorld =
                        XMMatrixScaling(shaftScale.x, shaftScale.y, shaftScale.z) *
                        XMMatrixTranslation(shaftCenter.x, shaftCenter.y, shaftCenter.z);
                    gizmoBlocks.push_back(makeInstance(shaftWorld, colors[axisIndex]));

                    if (translate) {
                        XMMATRIX coneRotation = XMMatrixIdentity();
                        if (axisIndex == 0) coneRotation = XMMatrixRotationZ(-XM_PIDIV2);
                        else if (axisIndex == 2) coneRotation = XMMatrixRotationX(XM_PIDIV2);
                        const XMFLOAT3 coneCenter{
                            center.x + axis.x * (axisLength - headLength * 0.5f),
                            center.y + axis.y * (axisLength - headLength * 0.5f),
                            center.z + axis.z * (axisLength - headLength * 0.5f)
                        };
                        const XMMATRIX coneWorld =
                            XMMatrixScaling(headRadius, headLength * 0.5f, headRadius) *
                            coneRotation *
                            XMMatrixTranslation(coneCenter.x, coneCenter.y, coneCenter.z);
                        gizmoCones.push_back(makeInstance(coneWorld, colors[axisIndex]));
                    } else {
                        const float handleSize = std::max(0.04f, unitsPerPixel * 8.0f);
                        const XMFLOAT3 handleCenter{
                            center.x + axis.x * axisLength,
                            center.y + axis.y * axisLength,
                            center.z + axis.z * axisLength
                        };
                        const XMMATRIX handleWorld =
                            XMMatrixScaling(handleSize, handleSize, handleSize) *
                            XMMatrixTranslation(
                                handleCenter.x, handleCenter.y, handleCenter.z);
                        gizmoBlocks.push_back(makeInstance(handleWorld, colors[axisIndex]));
                    }
                }
            }
        }

        const size_t totalInstances = instances.size() + gizmoBlocks.size() + gizmoCones.size();
        if (totalInstances > std::numeric_limits<UINT>::max() / sizeof(InstanceData)) {
            ShowFailure(L"Studio selection data exceeds the Direct3D limit.", E_OUTOFMEMORY);
            return false;
        }
        const UINT requiredBytes = static_cast<UINT>(totalInstances * sizeof(InstanceData));
        if (!studioEditorInstanceBuffer_ || studioEditorInstanceCapacity_ < requiredBytes) {
            D3D11_BUFFER_DESC description{};
            description.ByteWidth = requiredBytes;
            description.Usage = D3D11_USAGE_DYNAMIC;
            description.BindFlags = D3D11_BIND_VERTEX_BUFFER;
            description.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
            const HRESULT result = device_->CreateBuffer(
                &description, nullptr, studioEditorInstanceBuffer_.GetAddressOf());
            if (FAILED(result)) {
                ShowFailure(L"Could not allocate Studio selection data.", result);
                return false;
            }
            studioEditorInstanceCapacity_ = requiredBytes;
        }
        D3D11_MAPPED_SUBRESOURCE mapped{};
        const HRESULT mapResult = context_->Map(
            studioEditorInstanceBuffer_.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped);
        if (FAILED(mapResult)) {
            ShowFailure(L"Could not update Studio selection data.", mapResult);
            return false;
        }
        auto* destination = static_cast<InstanceData*>(mapped.pData);
        size_t offset = 0;
        for (const std::vector<InstanceData>* group :
            { &instances, &gizmoBlocks, &gizmoCones }) {
            std::copy(group->begin(), group->end(), destination + offset);
            offset += group->size();
        }
        context_->Unmap(studioEditorInstanceBuffer_.Get(), 0);

        SceneConstants constants{};
        XMStoreFloat4x4(&constants.viewProjection, viewProjection);
        XMStoreFloat4x4(&constants.shadowViewProjection, XMLoadFloat4x4(&shadowViewProjection_));
        constants.cameraPosition = {
            camera_.position.x, camera_.position.y, camera_.position.z, 1.0f
        };
        const float cosinePitch = std::cos(camera_.pitch);
        constants.cameraForward = {
            std::sin(camera_.yaw) * cosinePitch, std::sin(camera_.pitch),
            std::cos(camera_.yaw) * cosinePitch, 0.0f
        };
        constants.materialFlags.z = lighting_.exposure;
        constants.materialFlags.w = lighting_.toneMapping ? 1.0f : 0.0f;
        context_->UpdateSubresource(constantBuffer_.Get(), 0, nullptr, &constants, 0, 0);
        ID3D11ShaderResourceView* noResources[7]{};
        context_->PSSetShaderResources(0, static_cast<UINT>(std::size(noResources)), noResources);
        context_->IASetInputLayout(inputLayout_.Get());
        context_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        context_->VSSetShader(vertexShader_.Get(), nullptr, 0);
        context_->PSSetShader(pixelShader_.Get(), nullptr, 0);
        context_->VSSetConstantBuffers(0, 1, constantBuffer_.GetAddressOf());
        context_->PSSetConstantBuffers(0, 1, constantBuffer_.GetAddressOf());
        constexpr UINT strides[] = { sizeof(Vertex), sizeof(InstanceData) };
        constexpr UINT offsets[] = { 0, 0 };
        const auto draw = [&](Shape shape, UINT instanceCount, UINT startInstance) {
            if (instanceCount == 0) return;
            const GeometryBuffer& geometry = geometries_[ShapeIndex(shape)];
            ID3D11Buffer* buffers[] = {
                geometry.vertices.Get(), studioEditorInstanceBuffer_.Get()
            };
            context_->IASetVertexBuffers(
                0, static_cast<UINT>(std::size(buffers)), buffers, strides, offsets);
            context_->IASetIndexBuffer(geometry.indices.Get(), DXGI_FORMAT_R32_UINT, 0);
            context_->DrawIndexedInstanced(
                geometry.indexCount, instanceCount, 0, 0, startInstance);
        };
        const Shape outlineShape = selected->customGeometry || selected->shape == Shape::Terrain
            ? Shape::Block
            : selected->shape;
        context_->OMSetDepthStencilState(depthState_.Get(), 0);
        context_->RSSetState(collisionDebugRasterizerState_.Get());
        draw(outlineShape, 1, 0);
        context_->RSSetState(rasterizerState_.Get());
        context_->OMSetDepthStencilState(studioGizmoDepthState_.Get(), 0);
        draw(Shape::Block, static_cast<UINT>(gizmoBlocks.size()), 1);
        draw(Shape::Cone, static_cast<UINT>(gizmoCones.size()),
            static_cast<UINT>(1 + gizmoBlocks.size()));
        context_->OMSetDepthStencilState(depthState_.Get(), 0);
        return true;
    }

    bool DrawCollisionDebug(FXMMATRIX viewProjection) {
        if (!collisionDebug_) return true;
        const std::vector<gbphysics::Aabb>& staticColliders =
            collisionWorld_.Colliders();
        const bool hasCompoundColliders = std::any_of(
            staticColliders.begin(), staticColliders.end(),
            [](const gbphysics::Aabb& collider) {
                return (collider.entityId & kCompoundColliderMask) != 0;
            });
        if (dynamicBodies_.empty() && !hasCompoundColliders) return true;

        const XMFLOAT4 colliderColor{ 0.1f, 1.0f, 0.15f, 1.0f };
        const XMFLOAT4 contactColor{ 1.0f, 0.12f, 0.08f, 1.0f };
        const XMFLOAT4 centerColor{ 1.0f, 0.82f, 0.05f, 1.0f };
        const XMFLOAT4 normalColor{ 0.1f, 0.4f, 1.0f, 1.0f };
        std::vector<InstanceData> colliderInstances;
        std::vector<InstanceData> wedgeInstances;
        std::vector<InstanceData> sphereInstances;
        std::vector<InstanceData> markerInstances;
        std::vector<InstanceData> normalInstances;
        colliderInstances.reserve(dynamicBodies_.size() + staticColliders.size());
        wedgeInstances.reserve(dynamicBodies_.size());
        sphereInstances.reserve(dynamicBodies_.size());
        markerInstances.reserve(dynamicBodies_.size());

        const auto makeInstance = [](FXMMATRIX world, const XMFLOAT4& color) {
            InstanceData instance{};
            XMVECTOR determinant{};
            const XMMATRIX normal = XMMatrixTranspose(XMMatrixInverse(&determinant, world));
            XMStoreFloat4x4(&instance.world, world);
            XMStoreFloat4x4(&instance.normal, normal);
            instance.tint = color;
            instance.surface = { 1.0f, 0.0f, 0.0f, 0.0f };
            instance.emissive = { color.x, color.y, color.z, 3.0f };
            return instance;
        };
        const auto makeSphere = [&makeInstance](gbphysics::Vec3 position, float radius,
                                                const XMFLOAT4& color) {
            const XMMATRIX world = XMMatrixScaling(radius, radius, radius) *
                XMMatrixTranslation(position.x, position.y, position.z);
            return makeInstance(world, color);
        };

        for (const gbphysics::Aabb& collider : staticColliders) {
            if ((collider.entityId & kCompoundColliderMask) == 0) continue;
            XMMATRIX world{};
            if (collider.shape == gbphysics::ColliderShape::OrientedBox) {
                const gbphysics::Vec3 center = collider.orientedCenter;
                const gbphysics::Vec3 half = collider.orientedHalfExtents;
                const auto& x = collider.orientedAxes[0];
                const auto& y = collider.orientedAxes[1];
                const auto& z = collider.orientedAxes[2];
                world = XMMatrixSet(
                    x.x * half.x, x.y * half.x, x.z * half.x, 0.0f,
                    y.x * half.y, y.y * half.y, y.z * half.y, 0.0f,
                    z.x * half.z, z.y * half.z, z.z * half.z, 0.0f,
                    center.x, center.y, center.z, 1.0f);
            } else {
                const gbphysics::Vec3 center{
                    (collider.minimum.x + collider.maximum.x) * 0.5f,
                    (collider.minimum.y + collider.maximum.y) * 0.5f,
                    (collider.minimum.z + collider.maximum.z) * 0.5f
                };
                const XMFLOAT3 half{
                    (collider.maximum.x - collider.minimum.x) * 0.5f,
                    (collider.maximum.y - collider.minimum.y) * 0.5f,
                    (collider.maximum.z - collider.minimum.z) * 0.5f
                };
                world = XMMatrixScaling(half.x, half.y, half.z) *
                    XMMatrixTranslation(center.x, center.y, center.z);
            }
            colliderInstances.push_back(makeInstance(world, colliderColor));
        }

        for (const DynamicBodyState& state : dynamicBodies_) {
            const gbphysics::Vec3 p = state.body.position;
            const gbphysics::Vec3 h = state.body.halfExtents;
            const gbphysics::Vec3 r = state.body.rotation;
            if (state.body.sphere) {
                sphereInstances.push_back(makeSphere(
                    p, gbphysics::DynamicBodySphereRadius(state.body) + 0.003f,
                    colliderColor));
            } else {
                const XMMATRIX rotation = XMMatrixRotationRollPitchYaw(r.x, r.y, r.z);
                const XMMATRIX colliderWorld =
                    XMMatrixScaling(h.x + 0.003f, h.y + 0.003f, h.z + 0.003f) *
                    rotation * XMMatrixTranslation(p.x, p.y, p.z);
                (state.body.wedge ? wedgeInstances : colliderInstances)
                    .push_back(makeInstance(colliderWorld, colliderColor));
            }
            gbphysics::Vec3 centerOfMass = p;
            if (state.body.wedge) {
                const gbphysics::DynamicBodyRotationBasis basis =
                    gbphysics::GetDynamicBodyRotationBasis(r);
                centerOfMass.x += basis.xAxis.x * (h.x / 3.0f) -
                    basis.yAxis.x * (h.y / 3.0f);
                centerOfMass.y += basis.xAxis.y * (h.x / 3.0f) -
                    basis.yAxis.y * (h.y / 3.0f);
                centerOfMass.z += basis.xAxis.z * (h.x / 3.0f) -
                    basis.yAxis.z * (h.y / 3.0f);
            }
            markerInstances.push_back(makeSphere(centerOfMass, 0.075f, centerColor));
        }

        const std::vector<gbphysics::DynamicContact> contacts =
            dynamicPhysics_.GetDebugContacts();
        const auto addContactDebug = [&](gbphysics::Vec3 point, gbphysics::Vec3 normal,
                                         float arrowLength) {
            markerInstances.push_back(makeSphere(point, 0.055f, contactColor));
            const float normalLength = std::sqrt(
                normal.x * normal.x + normal.y * normal.y + normal.z * normal.z);
            if (!(normalLength > 1e-5f) || !std::isfinite(normalLength)) return;
            const XMVECTOR direction = XMVectorSet(
                normal.x / normalLength,
                normal.y / normalLength,
                normal.z / normalLength, 0.0f);
            const XMVECTOR up = XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f);
            const float alignment = std::clamp(
                XMVectorGetX(XMVector3Dot(up, direction)), -1.0f, 1.0f);
            XMMATRIX rotation = XMMatrixIdentity();
            if (alignment < -0.9999f) {
                rotation = XMMatrixRotationX(XM_PI);
            } else if (alignment < 0.9999f) {
                const XMVECTOR axis = XMVector3Normalize(XMVector3Cross(up, direction));
                rotation = XMMatrixRotationAxis(axis, std::acos(alignment));
            }
            const gbphysics::Vec3 midpoint{
                point.x + normal.x / normalLength * arrowLength * 0.5f,
                point.y + normal.y / normalLength * arrowLength * 0.5f,
                point.z + normal.z / normalLength * arrowLength * 0.5f
            };
            const XMMATRIX normalWorld =
                XMMatrixScaling(0.012f, arrowLength * 0.5f, 0.012f) * rotation *
                XMMatrixTranslation(midpoint.x, midpoint.y, midpoint.z);
            normalInstances.push_back(makeInstance(normalWorld, normalColor));
        };
        normalInstances.reserve(contacts.size() + player_.BodyImpulses().size());
        for (const gbphysics::DynamicContact& contact : contacts) {
            addContactDebug(contact.point, contact.normal, 0.36f);
        }
        for (const gbphysics::BodyImpulse& impulse : player_.BodyImpulses()) {
            const float magnitude = std::sqrt(
                impulse.impulse.x * impulse.impulse.x +
                impulse.impulse.y * impulse.impulse.y +
                impulse.impulse.z * impulse.impulse.z);
            if (!std::isfinite(magnitude) || magnitude <= 1e-5f) continue;
            addContactDebug(
                impulse.contactPoint, impulse.contactNormal,
                std::clamp(0.12f + std::log1p(magnitude) * 0.12f, 0.12f, 0.9f));
        }

        const size_t totalInstances = colliderInstances.size() + wedgeInstances.size() +
            sphereInstances.size() + markerInstances.size() + normalInstances.size();
        if (totalInstances == 0) return true;
        if (totalInstances > std::numeric_limits<UINT>::max() / sizeof(InstanceData)) {
            ShowFailure(L"Collision debug instance data exceeds the Direct3D limit.", E_OUTOFMEMORY);
            return false;
        }
        const UINT requiredBytes = static_cast<UINT>(totalInstances * sizeof(InstanceData));
        if (!collisionDebugInstanceBuffer_ || collisionDebugInstanceCapacity_ < requiredBytes) {
            D3D11_BUFFER_DESC description{};
            description.ByteWidth = requiredBytes;
            description.Usage = D3D11_USAGE_DYNAMIC;
            description.BindFlags = D3D11_BIND_VERTEX_BUFFER;
            description.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
            const HRESULT result = device_->CreateBuffer(
                &description, nullptr, collisionDebugInstanceBuffer_.GetAddressOf());
            if (FAILED(result)) {
                ShowFailure(L"Could not create collision debug instance data.", result);
                return false;
            }
            collisionDebugInstanceCapacity_ = requiredBytes;
        }

        D3D11_MAPPED_SUBRESOURCE mapped{};
        const HRESULT mapResult = context_->Map(
            collisionDebugInstanceBuffer_.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped);
        if (FAILED(mapResult)) {
            ShowFailure(L"Could not update collision debug instances.", mapResult);
            return false;
        }
        auto* destination = static_cast<InstanceData*>(mapped.pData);
        size_t offset = 0;
        for (const std::vector<InstanceData>* group :
            { &colliderInstances, &wedgeInstances, &sphereInstances,
              &markerInstances, &normalInstances }) {
            std::copy(group->begin(), group->end(), destination + offset);
            offset += group->size();
        }
        context_->Unmap(collisionDebugInstanceBuffer_.Get(), 0);

        SceneConstants constants{};
        XMStoreFloat4x4(&constants.viewProjection, viewProjection);
        XMStoreFloat4x4(&constants.shadowViewProjection, XMLoadFloat4x4(&shadowViewProjection_));
        constants.cameraPosition = {
            camera_.position.x, camera_.position.y, camera_.position.z, 1.0f
        };
        const float cosPitch = std::cos(camera_.pitch);
        constants.cameraForward = {
            std::sin(camera_.yaw) * cosPitch, std::sin(camera_.pitch),
            std::cos(camera_.yaw) * cosPitch, 0.0f
        };
        constants.materialFlags.z = lighting_.exposure;
        constants.materialFlags.w = lighting_.toneMapping ? 1.0f : 0.0f;
        context_->UpdateSubresource(constantBuffer_.Get(), 0, nullptr, &constants, 0, 0);
        ID3D11ShaderResourceView* noResources[7]{};
        context_->PSSetShaderResources(0, static_cast<UINT>(std::size(noResources)), noResources);
        context_->IASetInputLayout(inputLayout_.Get());
        context_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        context_->VSSetShader(vertexShader_.Get(), nullptr, 0);
        context_->PSSetShader(pixelShader_.Get(), nullptr, 0);
        context_->VSSetConstantBuffers(0, 1, constantBuffer_.GetAddressOf());
        context_->PSSetConstantBuffers(0, 1, constantBuffer_.GetAddressOf());
        constexpr UINT strides[] = { sizeof(Vertex), sizeof(InstanceData) };
        constexpr UINT offsets[] = { 0, 0 };
        const auto draw = [&](Shape shape, UINT instanceCount, UINT startInstance) {
            if (instanceCount == 0) return;
            const GeometryBuffer& geometry = geometries_[ShapeIndex(shape)];
            ID3D11Buffer* buffers[] = {
                geometry.vertices.Get(), collisionDebugInstanceBuffer_.Get()
            };
            context_->IASetVertexBuffers(
                0, static_cast<UINT>(std::size(buffers)), buffers, strides, offsets);
            context_->IASetIndexBuffer(geometry.indices.Get(), DXGI_FORMAT_R32_UINT, 0);
            context_->DrawIndexedInstanced(
                geometry.indexCount, instanceCount, 0, 0, startInstance);
        };
        context_->RSSetState(collisionDebugRasterizerState_.Get());
        draw(Shape::Block, static_cast<UINT>(colliderInstances.size()), 0);
        draw(Shape::Wedge, static_cast<UINT>(wedgeInstances.size()),
            static_cast<UINT>(colliderInstances.size()));
        draw(Shape::Sphere, static_cast<UINT>(sphereInstances.size()),
            static_cast<UINT>(colliderInstances.size() + wedgeInstances.size()));
        context_->RSSetState(rasterizerState_.Get());
        draw(Shape::Sphere, static_cast<UINT>(markerInstances.size()),
            static_cast<UINT>(
                colliderInstances.size() + wedgeInstances.size() + sphereInstances.size()));
        draw(Shape::Block, static_cast<UINT>(normalInstances.size()),
            static_cast<UINT>(
                colliderInstances.size() + wedgeInstances.size() + sphereInstances.size() +
                markerInstances.size()));
        return true;
    }

    bool UpdatePlayerPhysics(float delta) {
        gbphysics::Input input;
        // Match the web camera basis: forward is +Z at yaw zero; screen-right is -X.
        if (!chatInputActive_ && !menuOpen_) {
            if (controlScheme_ == "arrows") {
                input.moveX =
                    ((GetAsyncKeyState(VK_LEFT) & 0x8000) ? 1.0f : 0.0f) -
                    ((GetAsyncKeyState(VK_RIGHT) & 0x8000) ? 1.0f : 0.0f);
                input.moveZ =
                    ((GetAsyncKeyState(VK_UP) & 0x8000) ? 1.0f : 0.0f) -
                    ((GetAsyncKeyState(VK_DOWN) & 0x8000) ? 1.0f : 0.0f);
            } else {
                input.moveX =
                    ((GetAsyncKeyState('A') & 0x8000) ? 1.0f : 0.0f) -
                    ((GetAsyncKeyState('D') & 0x8000) ? 1.0f : 0.0f);
                input.moveZ =
                    ((GetAsyncKeyState('W') & 0x8000) ? 1.0f : 0.0f) -
                    ((GetAsyncKeyState('S') & 0x8000) ? 1.0f : 0.0f);
            }
        }
        if (!chatInputActive_ && !menuOpen_ &&
            controlScheme_ == "mouse" && mouseMoveTarget_) {
            if (input.moveX != 0.0f || input.moveZ != 0.0f) {
                mouseMoveTarget_.reset();
            } else {
                const float dx = mouseMoveTarget_->x - player_.position.x;
                const float dz = mouseMoveTarget_->z - player_.position.z;
                const float distance = std::hypot(dx, dz);
                if (distance < 1.2f) {
                    mouseMoveTarget_.reset();
                } else {
                    const float sinYaw = std::sin(camera_.yaw);
                    const float cosYaw = std::cos(camera_.yaw);
                    const float worldX = dx / distance;
                    const float worldZ = dz / distance;
                    input.moveX = -worldX * cosYaw + worldZ * sinYaw;
                    input.moveZ = -worldX * sinYaw - worldZ * cosYaw;
                }
            }
        }
        input.cameraYaw = camera_.yaw;
        input.jump = !chatInputActive_ && !menuOpen_ &&
            (GetAsyncKeyState(VK_SPACE) & 0x8000) != 0;
        input.sprint = !chatInputActive_ && !menuOpen_ &&
            (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0;
        input.firstPerson =
            gbphysics::IsFirstPersonCameraRequested(cameraFollowTargetDistance_);
        const bool validSeatedIndex = seatedSeatIndex_ &&
            *seatedSeatIndex_ < seatSurfaces_.size();
        const bool remainSeated = validSeatedIndex && !input.jump;
        if (validSeatedIndex) {
            input.moveX = 0.0f;
            input.moveZ = 0.0f;
            input.sprint = false;
            if (input.jump) seatedSeatIndex_.reset();
        } else {
            seatedSeatIndex_.reset();
        }
        player_.Update(
            delta, input, collisionWorld_, WaterSurfaceAtPlayer(),
            &dynamicBodyCollisionWorld_);
        bool touchedDynamicBody = false;
        for (const gbphysics::BodyImpulse& impulse : player_.BodyImpulses()) {
            const auto found = dynamicBodyIndicesById_.find(impulse.bodyEntityId);
            if (found == dynamicBodyIndicesById_.end() ||
                found->second >= dynamicBodies_.size() ||
                !dynamicPhysics_.ApplyImpulse(
                    dynamicBodies_[found->second].body, impulse.impulse) ||
                !dynamicPhysics_.ApplyAngularImpulse(
                    dynamicBodies_[found->second].body, impulse.angularImpulse) ||
                !dynamicBodyCollisionWorld_.SetDynamicBodyVelocity(
                    impulse.bodyEntityId, dynamicBodies_[found->second].body.velocity)) {
                ShowFailure(L"Player contact references an invalid dynamic rigid body.", E_UNEXPECTED);
                PostQuitMessage(1);
                return false;
            }
            touchedDynamicBody = true;
            const bool intentionalContact =
                input.moveX != 0.0f || input.moveZ != 0.0f || input.jump;
            if (intentionalContact && !physicsOwnershipClaimSentDuringContact_ &&
                networkSessionConnected_) {
                if (dynamicPhysicsOwnerUserId_ != localPhysicsUserId_) {
                    physicsOwnershipClaimRequested_ = true;
                }
                physicsOwnershipClaimSentDuringContact_ = true;
            }
        }
        if (!touchedDynamicBody) physicsOwnershipClaimSentDuringContact_ = false;
        if (remainSeated && seatedSeatIndex_ &&
            *seatedSeatIndex_ < seatSurfaces_.size()) {
            const gbavatar::SeatSurface& seat = seatSurfaces_[*seatedSeatIndex_];
            player_.position = gbavatar::SeatRootPosition(seat);
            player_.velocity = {};
            player_.facing = seat.facing;
            player_.grounded = true;
        } else {
            seatedSeatIndex_.reset();
            if (!input.jump && player_.grounded) {
                for (size_t index = 0; index < seatSurfaces_.size(); ++index) {
                    if (!gbavatar::IsSeatContact(
                            player_.position, player_.grounded, seatSurfaces_[index])) {
                        continue;
                    }
                    seatedSeatIndex_ = index;
                    player_.position = gbavatar::SeatRootPosition(seatSurfaces_[index]);
                    player_.velocity = {};
                    player_.facing = seatSurfaces_[index].facing;
                    break;
                }
            }
        }
        player_.SetSitting(seatedSeatIndex_.has_value());
        if (player_.position.y < voidLevel_) RespawnAtCheckpoint(true);
        ProcessGameplayTriggers();
        player_.UpdateAvatarAnimation(delta);
        return true;
    }

    void UpdateCamera(float delta) {
        SynchronizeFirstPersonMouseLock();
        if (playerMode_) {
            camera_.pitch = std::clamp(camera_.pitch, -1.35f, 1.35f);
            camera_.pitchTarget = std::clamp(camera_.pitchTarget, -1.35f, 1.35f);
            const XMFLOAT3 pivot{
                player_.position.x,
                player_.position.y + 0.44f -
                    (player_.IsSitting() ? gbavatar::kSittingRenderOffsetY : 0.0f),
                player_.position.z
            };
            const float cosinePitch = std::cos(camera_.pitch);
            const XMFLOAT3 backward{
                -std::sin(camera_.yaw) * cosinePitch,
                -std::sin(camera_.pitch),
                -std::cos(camera_.yaw) * cosinePitch
            };
            float targetDistance = cameraFollowTargetDistance_;
            if (targetDistance > gbphysics::kFirstPersonCameraDistance &&
                cameraMode_ == "classic") {
                for (const gbphysics::Aabb& bounds : collisionWorld_.Colliders()) {
                    if (!gbphysics::CameraObstructionAllowed(bounds)) continue;
                    const auto obstruction = gbphysics::CameraObstructionDistance(
                        { pivot.x, pivot.y, pivot.z },
                        { backward.x, backward.y, backward.z },
                        bounds,
                        targetDistance,
                        0.22f);
                    if (obstruction) {
                        targetDistance = gbphysics::CameraDistanceAfterObstruction(
                            targetDistance, *obstruction);
                    }
                }
                for (const gbphysics::Aabb& bounds : dynamicBodyCollisionWorld_.Colliders()) {
                    if (!gbphysics::CameraObstructionAllowed(bounds)) continue;
                    const auto obstruction = gbphysics::CameraObstructionDistance(
                        { pivot.x, pivot.y, pivot.z },
                        { backward.x, backward.y, backward.z },
                        bounds,
                        targetDistance,
                        0.22f);
                    if (obstruction) {
                        targetDistance = gbphysics::CameraDistanceAfterObstruction(
                            targetDistance, *obstruction);
                    }
                }
            }
            const bool retractingCamera = targetDistance < cameraFollowCurrentDistance_;
            if (retractingCamera) {
                cameraFollowCurrentDistance_ = targetDistance;
            } else {
                const float zoomBlend = 1.0f - std::pow(0.0001f, delta / 0.08f);
                cameraFollowCurrentDistance_ +=
                    (targetDistance - cameraFollowCurrentDistance_) * zoomBlend;
            }
            const XMFLOAT3 desiredPosition{
                pivot.x + backward.x * cameraFollowCurrentDistance_,
                pivot.y + backward.y * cameraFollowCurrentDistance_,
                pivot.z + backward.z * cameraFollowCurrentDistance_
            };
            if (!cameraFollowInitialized_ || retractingCamera) {
                camera_.position = desiredPosition;
                cameraFollowInitialized_ = true;
            } else {
                const float followTime = cameraMode_ == "free" ? 0.05f : 0.075f;
                const float positionBlend = 1.0f - std::pow(0.0001f, delta / followTime);
                camera_.position.x += (desiredPosition.x - camera_.position.x) * positionBlend;
                camera_.position.y += (desiredPosition.y - camera_.position.y) * positionBlend;
                camera_.position.z += (desiredPosition.z - camera_.position.z) * positionBlend;
            }
            return;
        }
        if (studioEditorMode_) return;

        const float speed = (GetAsyncKeyState(VK_SHIFT) & 0x8000) ? 12.0f : 5.0f;
        const float step = speed * delta;
        const float forwardX = std::sin(camera_.yaw);
        const float forwardZ = std::cos(camera_.yaw);
        const float rightX = -std::cos(camera_.yaw);
        const float rightZ = std::sin(camera_.yaw);
        if (GetAsyncKeyState('W') & 0x8000) { camera_.position.x += forwardX * step; camera_.position.z += forwardZ * step; }
        if (GetAsyncKeyState('S') & 0x8000) { camera_.position.x -= forwardX * step; camera_.position.z -= forwardZ * step; }
        if (GetAsyncKeyState('D') & 0x8000) { camera_.position.x += rightX * step; camera_.position.z += rightZ * step; }
        if (GetAsyncKeyState('A') & 0x8000) { camera_.position.x -= rightX * step; camera_.position.z -= rightZ * step; }
        if (GetAsyncKeyState('E') & 0x8000) camera_.position.y += step;
        if (GetAsyncKeyState('Q') & 0x8000) camera_.position.y -= step;
    }

    std::optional<float> WaterSurfaceAtPlayer() const {
        const gbphysics::Vec3& position = player_.position;
        const float halfWidth = gbphysics::PlayerController::HalfWidth();
        const float halfHeight = gbphysics::PlayerController::HalfHeight();
        const float feetY = position.y - halfHeight;
        std::optional<float> surface;
        if (waterLevel_ > -50.0f && feetY < waterLevel_) surface = waterLevel_;

        for (const gbphysics::Aabb& bounds : waterVolumes_) {
            if (position.x + halfWidth <= bounds.minimum.x ||
                position.x - halfWidth >= bounds.maximum.x ||
                position.z + halfWidth <= bounds.minimum.z ||
                position.z - halfWidth >= bounds.maximum.z ||
                position.y + halfHeight <= bounds.minimum.y ||
                feetY >= bounds.maximum.y) {
                continue;
            }
            surface = std::max(surface.value_or(
                -std::numeric_limits<float>::infinity()), bounds.maximum.y);
        }
        return surface;
    }

    void ProcessGameplayTriggers() {
        const gbphysics::Vec3& position = player_.position;
        constexpr float triggerMargin = 0.3f;
        const gbphysics::Aabb playerBounds{
            { position.x - gbphysics::PlayerController::HalfWidth() - triggerMargin,
              position.y - gbphysics::PlayerController::HalfHeight() - triggerMargin,
              position.z - gbphysics::PlayerController::HalfWidth() - triggerMargin },
            { position.x + gbphysics::PlayerController::HalfWidth() + triggerMargin,
              position.y + gbphysics::PlayerController::HalfHeight() + triggerMargin,
              position.z + gbphysics::PlayerController::HalfWidth() + triggerMargin }
        };
        bool rebuildBatches = false;
        bool stateChanged = false;
        for (GameplayTrigger& trigger : gameplayTriggers_) {
            if (trigger.consumed) continue;
            if (!gbphysics::AabbIntersects(playerBounds, trigger.bounds)) continue;

            switch (trigger.kind) {
            case GameplayTriggerKind::Coin:
                ++coins_;
                trigger.consumed = true;
                parts_[trigger.partIndex].visible = false;
                rebuildBatches = true;
                stateChanged = true;
                break;
            case GameplayTriggerKind::Kill:
                RespawnAtCheckpoint(true);
                stateChanged = true;
                break;
            case GameplayTriggerKind::Checkpoint:
                if (trigger.stage > stage_) {
                    stage_ = trigger.stage;
                    checkpointSpawn_ = trigger.respawn;
                    trigger.consumed = true;
                    stateChanged = true;
                }
                break;
            case GameplayTriggerKind::Win:
                if (!won_) {
                    won_ = true;
                    trigger.consumed = true;
                    stateChanged = true;
                }
                break;
            }
            if (trigger.kind == GameplayTriggerKind::Kill) break;
        }
        if (rebuildBatches && !RebuildSceneBatches()) {
            PostQuitMessage(1);
            return;
        }
        if (stateChanged) UpdateWindowTitle(0);
    }

    void RespawnAtCheckpoint(bool countDeath) {
        if (countDeath) ++deaths_;
        player_.Reset(checkpointSpawn_);
        seatedSeatIndex_.reset();
        cameraFollowInitialized_ = false;
        if (countDeath) UpdateWindowTitle(0);
    }

    bool RebuildSceneBatches() {
        std::vector<DrawBatch> newBatches;
        std::vector<TransparentPart> newTransparentParts;
        ComPtr<ID3D11Buffer> newTransparentBuffer;
        if (!BuildBatches(
                parts_, newBatches, newTransparentParts, newTransparentBuffer,
                worldWater_ ? &*worldWater_ : nullptr)) return false;
        batches_ = std::move(newBatches);
        transparentParts_ = std::move(newTransparentParts);
        transparentInstanceBuffer_ = std::move(newTransparentBuffer);
        shadowDirty_ = true;
        return true;
    }

    void TogglePlayerMode() {
        if (studioEditorMode_) return;
        playerMode_ = !playerMode_;
        menuOpen_ = false;
        chatOverlayOpen_ = false;
        chatInputActive_ = false;
        menuPage_ = 0;
        if (playerMode_) {
            player_.Reset(checkpointSpawn_);
            mouseMoveTarget_.reset();
            seatedSeatIndex_.reset();
            cameraFollowCurrentDistance_ = cameraFollowTargetDistance_;
            cameraFollowInitialized_ = false;
        }
        SynchronizeFirstPersonMouseLock();
        UpdateWindowTitle(0);
    }

    void UpdateFps(Clock::time_point now) {
        ++fpsFrames_;
        const float seconds = std::chrono::duration<float>(now - fpsWindowStart_).count();
        if (seconds < 1.0f) return;
        const int fps = static_cast<int>(std::lround(static_cast<float>(fpsFrames_) / seconds));
        UpdateWindowTitle(fps);
        fpsFrames_ = 0;
        fpsWindowStart_ = now;
    }

    void RecordProfileStage(
        ProfileStage stage, Clock::time_point start, Clock::time_point end) {
        const size_t index = static_cast<size_t>(stage);
        const double sampleMs = std::chrono::duration<double, std::milli>(end - start).count();
        if (index >= profileEmaMs_.size() || !std::isfinite(sampleMs) || sampleMs < 0.0) return;
        if (!profileEmaInitialized_[index]) {
            profileEmaMs_[index] = sampleMs;
            profileEmaInitialized_[index] = true;
        } else {
            profileEmaMs_[index] = profileEmaMs_[index] * 0.9 + sampleMs * 0.1;
        }
    }

    bool CreateGpuProfileQueries() {
        for (GpuProfileFrame& frame : gpuProfileFrames_) {
            const auto createQuery = [&](D3D11_QUERY queryType, ComPtr<ID3D11Query>& query) {
                D3D11_QUERY_DESC description{};
                description.Query = queryType;
                const HRESULT result = device_->CreateQuery(&description, query.GetAddressOf());
                if (FAILED(result)) {
                    ShowFailure(L"Could not create Direct3D GPU profiling queries.", result);
                    return false;
                }
                return true;
            };
            if (!createQuery(D3D11_QUERY_TIMESTAMP_DISJOINT, frame.disjoint) ||
                !createQuery(D3D11_QUERY_TIMESTAMP, frame.start)) {
                return false;
            }
            for (ComPtr<ID3D11Query>& query : frame.stageEnds) {
                if (!createQuery(D3D11_QUERY_TIMESTAMP, query)) return false;
            }
        }
        return true;
    }

    bool PollGpuProfileQueries() {
        for (GpuProfileFrame& frame : gpuProfileFrames_) {
            if (!frame.pending) continue;
            if (frame.width != width_ || frame.height != height_) {
                frame.pending = false;
                continue;
            }

            D3D11_QUERY_DATA_TIMESTAMP_DISJOINT disjoint{};
            HRESULT result = context_->GetData(
                frame.disjoint.Get(), &disjoint, sizeof(disjoint),
                D3D11_ASYNC_GETDATA_DONOTFLUSH);
            if (result == S_FALSE) continue;
            if (FAILED(result)) {
                ShowFailure(L"Could not read Direct3D GPU profiling results.", result);
                return false;
            }
            if (disjoint.Disjoint || disjoint.Frequency == 0) {
                frame.pending = false;
                continue;
            }

            std::array<UINT64, static_cast<size_t>(GpuProfileStage::Total) + 1> timestamps{};
            std::array<ID3D11Query*, static_cast<size_t>(GpuProfileStage::Total) + 1>
                timestampQueries{};
            timestampQueries[0] = frame.start.Get();
            for (size_t index = 0; index < frame.stageEnds.size(); ++index) {
                timestampQueries[index + 1] = frame.stageEnds[index].Get();
            }
            bool ready = true;
            for (size_t index = 0; index < timestampQueries.size(); ++index) {
                result = context_->GetData(
                    timestampQueries[index], &timestamps[index], sizeof(timestamps[index]),
                    D3D11_ASYNC_GETDATA_DONOTFLUSH);
                if (result == S_FALSE) {
                    ready = false;
                    continue;
                }
                if (FAILED(result)) {
                    ShowFailure(L"Could not read Direct3D GPU profiling results.", result);
                    return false;
                }
            }
            if (!ready) continue;

            const double ticksToMilliseconds = 1000.0 / static_cast<double>(disjoint.Frequency);
            bool timestampsValid = true;
            for (size_t index = 1; index < timestamps.size(); ++index) {
                if (timestamps[index] < timestamps[index - 1]) {
                    timestampsValid = false;
                    break;
                }
            }
            if (timestampsValid) {
                for (size_t index = 0; index < frame.stageEnds.size(); ++index) {
                    RecordGpuProfileStage(
                        static_cast<GpuProfileStage>(index),
                        static_cast<double>(timestamps[index + 1] - timestamps[index]) *
                            ticksToMilliseconds);
                }
                RecordGpuProfileStage(
                    GpuProfileStage::Total,
                    static_cast<double>(timestamps.back() - timestamps.front()) *
                        ticksToMilliseconds);
            }
            frame.pending = false;
        }
        return true;
    }

    void RecordGpuProfileStage(GpuProfileStage stage, double sampleMs) {
        const size_t index = static_cast<size_t>(stage);
        if (index >= gpuProfileEmaMs_.size() || !std::isfinite(sampleMs) || sampleMs < 0.0) return;
        if (!gpuProfileEmaInitialized_[index]) {
            gpuProfileEmaMs_[index] = sampleMs;
            gpuProfileEmaInitialized_[index] = true;
        } else {
            gpuProfileEmaMs_[index] = gpuProfileEmaMs_[index] * 0.9 + sampleMs * 0.1;
        }
    }

    void ShowFailure(const wchar_t* message, HRESULT result) {
        wchar_t text[256]{};
        swprintf_s(text, L"%s\nHRESULT: 0x%08X", message, static_cast<unsigned int>(result));
        WriteNativeErrorLog(text);
        MessageBoxW(window_, text, L"GreenBlox Native Engine", MB_OK | MB_ICONERROR);
    }

    void ShowShaderFailure(const wchar_t* message, ID3DBlob* errors) {
        std::wstring text = message;
        if (errors && errors->GetBufferPointer()) {
            text += L"\n";
            const char* details = static_cast<const char*>(errors->GetBufferPointer());
            const int count = MultiByteToWideChar(CP_UTF8, 0, details, -1, nullptr, 0);
            if (count > 1) {
                std::wstring wide(static_cast<size_t>(count), L'\0');
                MultiByteToWideChar(CP_UTF8, 0, details, -1, wide.data(), count);
                text.append(wide.data());
            }
        }
        WriteNativeErrorLog(text);
        MessageBoxW(window_, text.c_str(), L"GreenBlox Native Engine", MB_OK | MB_ICONERROR);
    }

    HWND window_ = nullptr;
    UINT width_ = 1;
    UINT height_ = 1;
    DWORD windowedStyle_ = 0;
    RECT windowedRect_{};
    bool fullscreen_ = false;
    Camera camera_;
    bool studioEditorMode_ = false;
    bool worldLoaded_ = false;
    std::string lastLoadError_;
    std::string selectedEntityId_;
    std::string studioToolMode_ = "select";
    ComPtr<ID3D11Buffer> studioEditorInstanceBuffer_;
    UINT studioEditorInstanceCapacity_ = 0;
    SceneLighting lighting_;
    gbphysics::CollisionWorld collisionWorld_;
    gbphysics::CollisionWorld nameOcclusionWorld_;
    gbphysics::CollisionWorld dynamicBodyCollisionWorld_;
    gbphysics::DynamicBodyWorld dynamicPhysics_;
    gbavatar::AvatarController player_;
    gbnet::NativeSessionClient nativeSession_;
    std::unordered_map<uint64_t, gbavatar::RemoteAvatarAnimator> remoteAvatarAnimations_;
    uint64_t lastRemotePlayerUpdateSequence_ = 0;
    std::string nativeSessionError_;
    std::string nativeSettingsError_;
    std::string lastHudBridgeState_;
    bool nativeHudDrawReported_ = false;
    Clock::time_point lastHudBridgeStateAt_{};
    std::wstring chatDraft_;
    std::string localChatBubbleText_;
    int64_t localChatBubbleCreatedAt_ = 0;
    bool chatInputActive_ = false;
    bool chatOverlayOpen_ = false;
    bool menuOpen_ = false;
    bool showFps_ = false;
    int menuPage_ = 0;
    int selectedMenuItem_ = 0;
    bool leaderboardCollapsed_ = false;
    gblua::RuntimeSession luaSession_;
    std::vector<DynamicBodyState> dynamicBodies_;
    std::unordered_map<uint64_t, size_t> dynamicBodyIndicesById_;
    std::unordered_map<std::string, size_t> dynamicBodyIndicesByNetworkId_;
    uint64_t dynamicPhysicsOwnerUserId_ = 0;
    uint64_t localPhysicsUserId_ = 0;
    uint64_t lastRemotePhysicsUpdateSequence_ = 0;
    bool networkSessionConnected_ = false;
    bool remotePhysicsAuthority_ = false;
    bool physicsOwnershipClaimRequested_ = false;
    bool physicsOwnershipClaimSentDuringContact_ = false;
    std::unordered_map<const GeometryData*, CachedGlbGpuAsset> glbGpuCache_;
    std::vector<gbphysics::Aabb> collisionBounds_;
    std::vector<size_t> collisionPartIndices_;
    std::vector<gbphysics::TerrainSurface> terrainSurfaces_;
    std::vector<gbavatar::SeatSurface> seatSurfaces_;
    std::optional<size_t> seatedSeatIndex_;
    std::optional<gbphysics::Vec3> mouseMoveTarget_;
    std::vector<std::pair<uint64_t, size_t>> luaPartIndices_;
    gbphysics::Vec3 playerSpawn_{ 0.0f, 4.0f, 0.0f };
    gbphysics::Vec3 checkpointSpawn_{ 0.0f, 4.0f, 0.0f };
    bool playerMode_ = false;
    bool applicationActive_ = true;
    bool collisionDebug_ = false;
    bool firstPersonMouseLocked_ = false;
    HCURSOR previousCursor_ = nullptr;
    int cursorDisplayShowCalls_ = 0;
    float cameraFollowTargetDistance_ = 10.0f;
    float cameraDistanceBeforeFirstPerson_ = 10.0f;
    float cameraFollowCurrentDistance_ = 10.0f;
    std::string cameraMode_ = "classic";
    std::string controlScheme_ = "keyboard";
    bool shadowsPreferenceEnabled_ = true;
    bool cloudsEnabled_ = true;
    bool particleEffectsPreference_ = true;
    bool cameraFollowInitialized_ = false;
    float voidLevel_ = -30.0f;
    float waterLevel_ = -100.0f;
    std::optional<ScenePart> worldWater_;
    uint32_t coins_ = 0;
    uint32_t deaths_ = 0;
    uint32_t stage_ = 0;
    bool won_ = false;
    std::vector<GameplayTrigger> gameplayTriggers_;
    size_t parentedEntityCount_ = 0;
    size_t customModelCount_ = 0;
    size_t texturedModelGroupCount_ = 0;
    size_t terrainColliderCount_ = 0;
    size_t modelColliderBoxCount_ = 0;
    size_t luaScriptExecutedCount_ = 0;
    size_t luaScriptFailedCount_ = 0;
    size_t luaScriptSkippedCount_ = 0;
    size_t luaCreatedPartCount_ = 0;
    size_t luaHeartbeatCallbacksRun_ = 0;
    size_t luaHeartbeatFailedCount_ = 0;
    size_t textureWarningCount_ = 0;
    size_t transparentPbrPartCount_ = 0;
    size_t avatarEquipmentMaterialSectionCount_ = 0;
    size_t visibleStaticInstanceCount_ = 0;
    size_t totalCullableInstanceCount_ = 0;
    std::unordered_map<std::string, ComPtr<ID3D11ShaderResourceView>> textureCache_;
    std::unordered_set<std::string> failedTextureCache_;
    std::unordered_map<std::string, std::vector<uint8_t>> embeddedTextureImages_;
    ComPtr<ID3D11ShaderResourceView> skyboxTexture_;
    std::vector<ScenePart> parts_;
    std::vector<AvatarEquipmentRenderItem> avatarEquipmentRenderItems_;
    std::vector<std::string> avatarEquipmentWarnings_;
    std::vector<ParticleEmitterState> particleEmitters_;
    std::vector<ParticleInstance> particleInstances_;
    std::vector<DrawBatch> batches_;
    std::vector<TransparentPart> transparentParts_;
    std::vector<gbphysics::Aabb> waterVolumes_;
    ComPtr<ID3D11Buffer> transparentInstanceBuffer_;
    ComPtr<ID3D11Buffer> collisionDebugInstanceBuffer_;
    UINT collisionDebugInstanceCapacity_ = 0;
    std::wstring currentWorldTitle_ = L"Native renderer test scene";
    std::array<GeometryBuffer, kShapeCount> geometries_;
    ComPtr<ID3D11Device> device_;
    ComPtr<ID3D11DeviceContext> context_;
    ComPtr<IDXGISwapChain> swapChain_;
    ComPtr<ID2D1Factory> d2dFactory_;
    ComPtr<IDWriteFactory> writeFactory_;
    std::array<ComPtr<IDWriteTextFormat>, 7> hudTextFormats_{};
    std::array<ComPtr<IDWriteTextFormat>, 7> hudNameTextFormats_{};
    ComPtr<ID2D1RenderTarget> hudRenderTarget_;
    ComPtr<ID2D1SolidColorBrush> hudDimBrush_;
    ComPtr<ID2D1SolidColorBrush> hudPanelBrush_;
    ComPtr<ID2D1SolidColorBrush> hudButtonBrush_;
    ComPtr<ID2D1SolidColorBrush> hudBorderBrush_;
    ComPtr<ID2D1SolidColorBrush> hudTextBrush_;
    ComPtr<ID2D1SolidColorBrush> hudNameOutlineBrush_;
    ComPtr<ID2D1SolidColorBrush> hudBubbleBrush_;
    ComPtr<ID2D1SolidColorBrush> hudBubbleTextBrush_;
    ComPtr<ID2D1SolidColorBrush> hudAccentBrush_;
    ComPtr<ID2D1SolidColorBrush> hudWarningBrush_;
    ComPtr<ID3D11Texture2D> backBuffer_;
    ComPtr<ID3D11Texture2D> renderTargetTexture_;
    ComPtr<ID3D11Texture2D> sceneTexture_;
    ComPtr<ID3D11Texture2D> linearDepthMsaaTexture_;
    ComPtr<ID3D11Texture2D> linearDepthTexture_;
    ComPtr<ID3D11Texture2D> bloomTextureA_;
    ComPtr<ID3D11Texture2D> bloomTextureB_;
    ComPtr<ID3D11RenderTargetView> backBufferRenderTarget_;
    ComPtr<ID3D11RenderTargetView> renderTarget_;
    ComPtr<ID3D11RenderTargetView> linearDepthRenderTarget_;
    ComPtr<ID3D11RenderTargetView> linearDepthResolveRenderTarget_;
    ComPtr<ID3D11RenderTargetView> bloomRenderTargetA_;
    ComPtr<ID3D11RenderTargetView> bloomRenderTargetB_;
    ComPtr<ID3D11ShaderResourceView> sceneShaderView_;
    ComPtr<ID3D11ShaderResourceView> linearDepthMsaaShaderView_;
    ComPtr<ID3D11ShaderResourceView> linearDepthShaderView_;
    ComPtr<ID3D11ShaderResourceView> bloomShaderViewA_;
    ComPtr<ID3D11ShaderResourceView> bloomShaderViewB_;
    ComPtr<ID3D11Texture2D> depthTexture_;
    ComPtr<ID3D11DepthStencilView> depthView_;
    ComPtr<ID3D11DepthStencilState> depthState_;
    ComPtr<ID3D11DepthStencilState> studioGizmoDepthState_;
    ComPtr<ID3D11DepthStencilState> transparentDepthState_;
    ComPtr<ID3D11BlendState> blendState_;
    ComPtr<ID3D11BlendState> additiveBlendState_;
    ComPtr<ID3D11RasterizerState> rasterizerState_;
    ComPtr<ID3D11RasterizerState> shadowRasterizerState_;
    ComPtr<ID3D11RasterizerState> collisionDebugRasterizerState_;
    ComPtr<ID3D11Texture2D> shadowTexture_;
    ComPtr<ID3D11DepthStencilView> shadowDepthView_;
    ComPtr<ID3D11ShaderResourceView> shadowShaderView_;
    ComPtr<ID3D11Texture2D> localShadowTexture_;
    std::array<ComPtr<ID3D11DepthStencilView>, kLocalShadowArraySize>
        localShadowDepthViews_{};
    ComPtr<ID3D11ShaderResourceView> localShadowShaderView_;
    ComPtr<ID3D11VertexShader> vertexShader_;
    ComPtr<ID3D11VertexShader> shadowVertexShader_;
    ComPtr<ID3D11VertexShader> postVertexShader_;
    ComPtr<ID3D11VertexShader> particleVertexShader_;
    ComPtr<ID3D11PixelShader> pixelShader_;
    ComPtr<ID3D11PixelShader> depthResolveShader_;
    ComPtr<ID3D11PixelShader> bloomExtractShader_;
    ComPtr<ID3D11PixelShader> bloomBlurShader_;
    ComPtr<ID3D11PixelShader> compositeShader_;
    ComPtr<ID3D11PixelShader> particlePixelShader_;
    ComPtr<ID3D11InputLayout> inputLayout_;
    ComPtr<ID3D11InputLayout> particleInputLayout_;
    ComPtr<ID3D11Buffer> constantBuffer_;
    ComPtr<ID3D11Buffer> postProcessConstantBuffer_;
    ComPtr<ID3D11Buffer> particleConstantBuffer_;
    ComPtr<ID3D11Buffer> particleQuadBuffer_;
    ComPtr<ID3D11Buffer> particleInstanceBuffer_;
    ComPtr<ID3D11Buffer> playerInstanceBuffer_;
    ComPtr<ID3D11Buffer> avatarEquipmentInstanceBuffer_;
    ComPtr<ID3D11Buffer> skyboxInstanceBuffer_;
    bool avatarEquipmentBufferWarningIssued_ = false;
    GeometryBuffer skyboxGeometry_;
    ComPtr<ID3D11SamplerState> sampler_;
    ComPtr<ID3D11SamplerState> postSampler_;
    ComPtr<ID3D11SamplerState> environmentSampler_;
    ComPtr<ID3D11SamplerState> shadowSampler_;
    XMFLOAT4X4 shadowViewProjection_{};
    std::array<XMFLOAT4X4, kLocalShadowArraySize> localShadowViewProjections_{};
    XMFLOAT3 shadowTarget_{
        std::numeric_limits<float>::quiet_NaN(),
        std::numeric_limits<float>::quiet_NaN(),
        std::numeric_limits<float>::quiet_NaN()
    };
    bool shadowDirty_ = true;
    Clock::time_point previousFrame_{};
    Clock::time_point fpsWindowStart_{};
    gbphysics::FixedStepAccumulator physicsAccumulator_;
    std::array<double, static_cast<size_t>(ProfileStage::Count)> profileEmaMs_{};
    std::array<bool, static_cast<size_t>(ProfileStage::Count)> profileEmaInitialized_{};
    std::array<GpuProfileFrame, 4> gpuProfileFrames_{};
    size_t nextGpuProfileSlot_ = 0;
    std::array<double, static_cast<size_t>(GpuProfileStage::Count)> gpuProfileEmaMs_{};
    std::array<bool, static_cast<size_t>(GpuProfileStage::Count)> gpuProfileEmaInitialized_{};
    float gameplayElapsed_ = 0.0f;
    float fieldOfViewDegrees_ = 65.0f;
    float nativeSensitivity_ = 0.0018f;
    int graphicsQuality_ = 6;
    UINT maximumFps_ = 0;
    Clock::time_point nextFrameDeadline_{};
    UINT fpsFrames_ = 0;
    UINT sampleCount_ = 1;
    UINT sampleQuality_ = 0;
    UINT playerInstanceCount_ = 0;
    bool vsyncEnabled_ = true;
    int lastMeasuredFps_ = 0;
    Clock::time_point sessionCodeCopiedUntil_{};
    bool antiAliasingEnabled_ = true;
    bool particleEffectsEnabled_ = true;
    bool multisampledDepthResolveSupported_ = false;
};

Engine g_engine;
bool g_looking = false;
bool g_showLoadingScreen = false;
bool g_studioEditorMode = false;
bool g_embeddedWindow = false;
bool g_externalHudEnabled = false;
DWORD g_embeddedHostProcessId = 0;
std::wstring g_loadingMessage;
HWND g_nativeLoadingWindow = nullptr;
int g_loadingProgress = 0;
constexpr UINT kEmbeddedBoundsMessage = WM_APP + 1;
constexpr UINT kEmbeddedCommandMessage = WM_APP + 2;
constexpr UINT_PTR kNativeHudStateTimer = 0x5E10;

void SetNativeLoadingProgress(int progress, std::wstring_view message) {
    if (!g_showLoadingScreen) return;
    g_loadingProgress = std::clamp(progress, 0, 100);
    g_loadingMessage.assign(message);
    if (!g_nativeLoadingWindow || !IsWindow(g_nativeLoadingWindow)) return;
    InvalidateRect(g_nativeLoadingWindow, nullptr, FALSE);
    UpdateWindow(g_nativeLoadingWindow);
}

struct EmbeddedWindowBounds {
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;
    bool visible = false;
};

std::mutex g_embeddedBoundsMutex;
EmbeddedWindowBounds g_embeddedWindowBounds;

bool IsEmbeddedHostProcessForeground() {
    if (g_embeddedHostProcessId == 0) return false;
    const HWND foregroundWindow = GetForegroundWindow();
    if (!foregroundWindow) return false;
    DWORD foregroundProcessId = 0;
    if (GetWindowThreadProcessId(foregroundWindow, &foregroundProcessId) == 0) return false;
    return foregroundProcessId == g_embeddedHostProcessId;
}

bool IsNativeEngineProcessForeground() {
    const HWND foregroundWindow = GetForegroundWindow();
    if (!foregroundWindow) return false;
    DWORD foregroundProcessId = 0;
    if (GetWindowThreadProcessId(foregroundWindow, &foregroundProcessId) == 0) return false;
    return foregroundProcessId == GetCurrentProcessId();
}

struct EmbeddedCommand {
    enum class Kind { LoadProject, Camera, Selection, Tool } kind = Kind::LoadProject;
    uint64_t sequence = 0;
    std::string projectPath;
    std::string value;
    std::array<float, 5> camera{};
};

std::mutex g_embeddedCommandsMutex;
std::vector<EmbeddedCommand> g_embeddedCommands;

struct NativeHudCommand {
    enum class Kind { Respawn, Teleport, Avatar, Menu, Settings } kind = Kind::Respawn;
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float sensitivity = 0.0018f;
    int quality = 6;
    bool menuOpen = false;
    bool shadows = true;
    bool showFps = false;
    bool fullscreen = false;
    bool clouds = true;
    std::string cameraMode;
    std::string controlScheme;
    std::array<std::string, 7> avatarColors;
};

constexpr UINT kNativeHudCommandMessage = WM_APP + 3;
std::mutex g_nativeHudCommandsMutex;
std::vector<NativeHudCommand> g_nativeHudCommands;

void WriteEmbeddedOutputLine(const std::string& line) {
    HANDLE output = GetStdHandle(STD_OUTPUT_HANDLE);
    if (!output || output == INVALID_HANDLE_VALUE || line.empty()) return;
    DWORD written = 0;
    WriteFile(output, line.data(), static_cast<DWORD>(line.size()), &written, nullptr);
}

void WriteNativeHudBounds(HWND window) {
    if (!g_externalHudEnabled) return;
    RECT client{};
    if (!GetClientRect(window, &client)) return;
    POINT origin{ client.left, client.top };
    if (!ClientToScreen(window, &origin)) return;

    const bool visible = IsWindowVisible(window) && g_engine.ShouldRender();
    std::ostringstream line;
    line << "GBX_HUD_BOUNDS " << origin.x << ' ' << origin.y << ' '
         << std::max(0L, client.right - client.left) << ' '
         << std::max(0L, client.bottom - client.top) << ' '
         << (visible ? 1 : 0) << '\n';
    WriteEmbeddedOutputLine(line.str());
}

std::string HexEncode(std::string_view value) {
    constexpr char digits[] = "0123456789abcdef";
    std::string encoded;
    encoded.reserve(value.size() * 2);
    for (unsigned char byte : value) {
        encoded.push_back(digits[byte >> 4]);
        encoded.push_back(digits[byte & 0x0f]);
    }
    return encoded;
}

std::optional<std::string> HexDecode(std::string_view value) {
    if (value.size() % 2 != 0 || value.size() > 8192) return std::nullopt;
    const auto nibble = [](char character) -> int {
        if (character >= '0' && character <= '9') return character - '0';
        if (character >= 'a' && character <= 'f') return character - 'a' + 10;
        if (character >= 'A' && character <= 'F') return character - 'A' + 10;
        return -1;
    };
    std::string decoded;
    decoded.reserve(value.size() / 2);
    for (size_t index = 0; index < value.size(); index += 2) {
        const int high = nibble(value[index]);
        const int low = nibble(value[index + 1]);
        if (high < 0 || low < 0) return std::nullopt;
        decoded.push_back(static_cast<char>((high << 4) | low));
    }
    return decoded;
}

std::filesystem::path EmbeddedPathFromUtf8(std::string_view value) {
    if (value.empty() || value.size() > 32768 ||
        value.size() > static_cast<size_t>(std::numeric_limits<int>::max())) {
        throw std::runtime_error("The embedded project path is invalid.");
    }
    const int characterCount = MultiByteToWideChar(
        CP_UTF8, MB_ERR_INVALID_CHARS, value.data(), static_cast<int>(value.size()), nullptr, 0);
    if (characterCount <= 0) throw std::runtime_error("The embedded project path is not valid UTF-8.");
    std::wstring wide(static_cast<size_t>(characterCount), L'\0');
    if (MultiByteToWideChar(
            CP_UTF8, MB_ERR_INVALID_CHARS, value.data(), static_cast<int>(value.size()),
            wide.data(), characterCount) != characterCount) {
        throw std::runtime_error("Could not decode the embedded project path.");
    }
    return std::filesystem::path(std::move(wide));
}

void WriteEmbeddedMouseEvent(
    std::string_view type,
    int x,
    int y,
    std::string_view button = {},
    int wheelDelta = 0,
    WPARAM keyState = 0) {
    if (!g_embeddedWindow || !g_studioEditorMode) return;
    EmbeddedWindowBounds bounds;
    {
        std::lock_guard lock(g_embeddedBoundsMutex);
        bounds = g_embeddedWindowBounds;
    }
    std::ostringstream line;
    line << "GB_INPUT " << type << ' ' << (bounds.x + x) << ' ' << (bounds.y + y)
         << ' ' << (button.empty() ? "-" : std::string(button)) << ' '
         << ((keyState & MK_LBUTTON ? 1 : 0) |
             (keyState & MK_MBUTTON ? 2 : 0) |
             (keyState & MK_RBUTTON ? 4 : 0)) << ' '
         << wheelDelta << ' '
         << ((keyState & MK_SHIFT) || (GetKeyState(VK_SHIFT) & 0x8000) ? 1 : 0) << ' '
         << ((keyState & MK_CONTROL) || (GetKeyState(VK_CONTROL) & 0x8000) ? 1 : 0) << ' '
         << ((GetKeyState(VK_MENU) & 0x8000) ? 1 : 0) << '\n';
    WriteEmbeddedOutputLine(line.str());
}

void WriteEmbeddedKeyEvent(bool keyDown, WPARAM virtualKey, LPARAM keyFlags) {
    if (!g_embeddedWindow || !g_studioEditorMode) return;
    std::string key;
    if ((virtualKey >= '0' && virtualKey <= '9') ||
        (virtualKey >= 'A' && virtualKey <= 'Z')) {
        key.push_back(static_cast<char>(virtualKey));
    } else if (virtualKey >= VK_F1 && virtualKey <= VK_F12) {
        key = "F" + std::to_string(virtualKey - VK_F1 + 1);
    } else {
        switch (virtualKey) {
        case VK_BACK: key = "Backspace"; break;
        case VK_TAB: key = "Tab"; break;
        case VK_RETURN: key = "Enter"; break;
        case VK_SHIFT: key = "Shift"; break;
        case VK_CONTROL: key = "Control"; break;
        case VK_MENU: key = "Alt"; break;
        case VK_ESCAPE: key = "Escape"; break;
        case VK_SPACE: key = "Space"; break;
        case VK_PRIOR: key = "PageUp"; break;
        case VK_NEXT: key = "PageDown"; break;
        case VK_END: key = "End"; break;
        case VK_HOME: key = "Home"; break;
        case VK_LEFT: key = "Left"; break;
        case VK_UP: key = "Up"; break;
        case VK_RIGHT: key = "Right"; break;
        case VK_DOWN: key = "Down"; break;
        case VK_INSERT: key = "Insert"; break;
        case VK_DELETE: key = "Delete"; break;
        default: break;
        }
    }
    if (key.empty()) return;

    std::ostringstream line;
    line << "GB_KEY " << (keyDown ? "rawKeyDown" : "keyUp") << ' ' << key << ' '
         << ((GetKeyState(VK_SHIFT) & 0x8000) ||
             (keyDown && virtualKey == VK_SHIFT) ? 1 : 0) << ' '
         << ((GetKeyState(VK_CONTROL) & 0x8000) ||
             (keyDown && virtualKey == VK_CONTROL) ? 1 : 0) << ' '
         << ((GetKeyState(VK_MENU) & 0x8000) ||
             (keyDown && virtualKey == VK_MENU) ? 1 : 0) << ' '
         << ((keyFlags & (1LL << 24)) != 0 ? 1 : 0) << '\n';
    WriteEmbeddedOutputLine(line.str());
}

void HandleEmbeddedCommand(HWND window, const std::string& command) {
    if (command == "Q") {
        PostMessageW(window, WM_CLOSE, 0, 0);
        return;
    }

    if (command.starts_with("L ")) {
        unsigned long long sequence = 0;
        int pathOffset = 0;
        if (std::sscanf(command.c_str(), "L %llu %n", &sequence, &pathOffset) == 1 &&
            sequence > 0 && pathOffset > 0 &&
            static_cast<size_t>(pathOffset) < command.size()) {
            EmbeddedCommand load;
            load.kind = EmbeddedCommand::Kind::LoadProject;
            load.sequence = static_cast<uint64_t>(sequence);
            load.projectPath = command.substr(static_cast<size_t>(pathOffset));
            {
                std::lock_guard lock(g_embeddedCommandsMutex);
                g_embeddedCommands.push_back(std::move(load));
            }
            PostMessageW(window, kEmbeddedCommandMessage, 0, 0);
        }
        return;
    }

    if (command.starts_with("C ")) {
        EmbeddedCommand camera;
        camera.kind = EmbeddedCommand::Kind::Camera;
        if (std::sscanf(
                command.c_str(), "C %f %f %f %f %f",
                &camera.camera[0], &camera.camera[1], &camera.camera[2],
                &camera.camera[3], &camera.camera[4]) == 5) {
            std::lock_guard lock(g_embeddedCommandsMutex);
            g_embeddedCommands.push_back(std::move(camera));
            PostMessageW(window, kEmbeddedCommandMessage, 0, 0);
        }
        return;
    }

    if (command.starts_with("S ")) {
        const std::string_view encoded(command.data() + 2, command.size() - 2);
        EmbeddedCommand selection;
        selection.kind = EmbeddedCommand::Kind::Selection;
        if (encoded == "-") {
            selection.value.clear();
        } else {
            const std::optional<std::string> decoded = HexDecode(encoded);
            if (!decoded) return;
            selection.value = *decoded;
        }
        std::lock_guard lock(g_embeddedCommandsMutex);
        g_embeddedCommands.push_back(std::move(selection));
        PostMessageW(window, kEmbeddedCommandMessage, 0, 0);
        return;
    }

    if (command.starts_with("G ")) {
        EmbeddedCommand tool;
        tool.kind = EmbeddedCommand::Kind::Tool;
        tool.value = command.substr(2);
        if (tool.value != "select" && tool.value != "move" &&
            tool.value != "rotate" && tool.value != "scale" &&
            tool.value != "terrain" && tool.value != "paint_material" &&
            tool.value != "ui_draw") {
            return;
        }
        std::lock_guard lock(g_embeddedCommandsMutex);
        g_embeddedCommands.push_back(std::move(tool));
        PostMessageW(window, kEmbeddedCommandMessage, 0, 0);
        return;
    }

    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;
    int visible = 0;
    if (std::sscanf(
            command.c_str(), "B %d %d %d %d %d",
            &x, &y, &width, &height, &visible) != 5 ||
        x < -32768 || y < -32768 || width < 0 || height < 0 ||
        x > 32768 || y > 32768 || width > 16384 || height > 16384) {
        return;
    }
    {
        std::lock_guard lock(g_embeddedBoundsMutex);
        g_embeddedWindowBounds = {
            x, y, width, height, visible != 0 && width > 0 && height > 0
        };
    }
    PostMessageW(window, kEmbeddedBoundsMessage, 0, 0);
}

void HandleNativeHudCommand(HWND window, const std::string& command);

void EmbeddedCommandThread(HWND window) {
    HANDLE input = GetStdHandle(STD_INPUT_HANDLE);
    if (!input || input == INVALID_HANDLE_VALUE) {
        PostMessageW(window, WM_CLOSE, 0, 0);
        return;
    }

    std::array<char, 256> bytes{};
    std::string command;
    bool commandTooLong = false;
    for (;;) {
        DWORD bytesRead = 0;
        if (!ReadFile(input, bytes.data(), static_cast<DWORD>(bytes.size()), &bytesRead, nullptr) ||
            bytesRead == 0) {
            break;
        }
        for (DWORD index = 0; index < bytesRead; ++index) {
            const char character = bytes[index];
            if (character == '\r') continue;
            if (character == '\n') {
                if (!commandTooLong && !command.empty()) {
                    if (g_studioEditorMode || command.starts_with("B ")) {
                        HandleEmbeddedCommand(window, command);
                    } else {
                        HandleNativeHudCommand(window, command);
                    }
                }
                command.clear();
                commandTooLong = false;
            } else if (command.size() < 32768) {
                command.push_back(character);
            } else {
                command.clear();
                commandTooLong = true;
            }
        }
    }
    PostMessageW(window, WM_CLOSE, 0, 0);
}

void HandleNativeHudCommand(HWND window, const std::string& command) {
    if (!g_externalHudEnabled || !IsWindow(window)) return;
    if (command == "Q") {
        PostMessageW(window, WM_CLOSE, 0, 0);
        return;
    }

    NativeHudCommand parsed;
    if (command == "R") {
        parsed.kind = NativeHudCommand::Kind::Respawn;
    } else if (command == "M 0" || command == "M 1") {
        parsed.kind = NativeHudCommand::Kind::Menu;
        parsed.menuOpen = command == "M 1";
    } else if (command.starts_with("S ")) {
        int shadows = 0;
        int showFps = 0;
        int fullscreen = 0;
        int clouds = 0;
        std::istringstream values(command.substr(2));
        if (!(values >> shadows >> showFps >> parsed.sensitivity >>
                parsed.cameraMode >> parsed.controlScheme >> fullscreen >>
                parsed.quality >> clouds) ||
            (shadows != 0 && shadows != 1) ||
            (showFps != 0 && showFps != 1) ||
            (fullscreen != 0 && fullscreen != 1) ||
            parsed.quality < 1 || parsed.quality > 10 ||
            (clouds != 0 && clouds != 1) ||
            !std::isfinite(parsed.sensitivity) ||
            parsed.sensitivity < 0.0006f || parsed.sensitivity > 0.0042f ||
            (parsed.cameraMode != "classic" && parsed.cameraMode != "free" &&
                parsed.cameraMode != "first") ||
            (parsed.controlScheme != "keyboard" && parsed.controlScheme != "arrows" &&
                parsed.controlScheme != "mouse")) {
            return;
        }
        std::string extra;
        if (values >> extra) return;
        parsed.kind = NativeHudCommand::Kind::Settings;
        parsed.shadows = shadows != 0;
        parsed.showFps = showFps != 0;
        parsed.fullscreen = fullscreen != 0;
        parsed.clouds = clouds != 0;
    } else if (command.starts_with("T ")) {
        std::istringstream values(command.substr(2));
        if (!(values >> parsed.x >> parsed.y >> parsed.z) ||
            !std::isfinite(parsed.x) || !std::isfinite(parsed.y) ||
            !std::isfinite(parsed.z) ||
            std::abs(parsed.x) > 1000000.0f ||
            std::abs(parsed.y) > 1000000.0f ||
            std::abs(parsed.z) > 1000000.0f) {
            return;
        }
        std::string extra;
        if (values >> extra) return;
        parsed.kind = NativeHudCommand::Kind::Teleport;
    } else if (command.starts_with("A ")) {
        std::istringstream values(command.substr(2));
        for (std::string& color : parsed.avatarColors) {
            if (!(values >> color) || color.size() != 7 || color.front() != '#' ||
                !std::all_of(color.begin() + 1, color.end(), [](unsigned char digit) {
                    return std::isxdigit(digit) != 0;
                })) {
                return;
            }
        }
        std::string extra;
        if (values >> extra) return;
        parsed.kind = NativeHudCommand::Kind::Avatar;
    } else {
        return;
    }

    {
        std::lock_guard lock(g_nativeHudCommandsMutex);
        g_nativeHudCommands.push_back(std::move(parsed));
    }
    PostMessageW(window, kNativeHudCommandMessage, 0, 0);
}

void NativeHudCommandThread(HWND window) {
    HANDLE input = GetStdHandle(STD_INPUT_HANDLE);
    if (!input || input == INVALID_HANDLE_VALUE) return;

    std::array<char, 256> bytes{};
    std::string command;
    bool commandTooLong = false;
    for (;;) {
        DWORD bytesRead = 0;
        if (!ReadFile(input, bytes.data(), static_cast<DWORD>(bytes.size()), &bytesRead, nullptr) ||
            bytesRead == 0) {
            return;
        }
        for (DWORD index = 0; index < bytesRead; ++index) {
            const char character = bytes[index];
            if (character == '\r') continue;
            if (character == '\n') {
                if (!commandTooLong && !command.empty()) {
                    HandleNativeHudCommand(window, command);
                }
                command.clear();
                commandTooLong = false;
            } else if (command.size() < 512) {
                command.push_back(character);
            } else {
                command.clear();
                commandTooLong = true;
            }
        }
    }
}

LRESULT CALLBACK WindowProcedure(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {
    case kNativeHudCommandMessage: {
        std::vector<NativeHudCommand> commands;
        {
            std::lock_guard lock(g_nativeHudCommandsMutex);
            commands.swap(g_nativeHudCommands);
        }
        for (const NativeHudCommand& command : commands) {
            switch (command.kind) {
            case NativeHudCommand::Kind::Respawn:
                g_engine.RespawnPlayer();
                break;
            case NativeHudCommand::Kind::Teleport:
                g_engine.TeleportPlayer(command.x, command.y, command.z);
                break;
            case NativeHudCommand::Kind::Avatar:
                g_engine.SetPlayerAvatarColors(command.avatarColors);
                break;
            case NativeHudCommand::Kind::Menu:
                g_engine.SetExternalMenuOpen(command.menuOpen);
                break;
            case NativeHudCommand::Kind::Settings:
                g_engine.SetExternalMenuSettings(
                    command.shadows, command.showFps, command.sensitivity,
                    command.cameraMode, command.controlScheme, command.fullscreen,
                    command.quality, command.clouds);
                break;
            }
        }
        return 0;
    }
    case kEmbeddedCommandMessage: {
        std::vector<EmbeddedCommand> commands;
        {
            std::lock_guard lock(g_embeddedCommandsMutex);
            commands.swap(g_embeddedCommands);
        }
        for (const EmbeddedCommand& command : commands) {
            if (command.kind == EmbeddedCommand::Kind::Camera) {
                g_engine.SetStudioCameraPose(
                    command.camera[0], command.camera[1], command.camera[2],
                    command.camera[3], command.camera[4]);
                continue;
            }
            if (command.kind == EmbeddedCommand::Kind::Selection) {
                g_engine.SetStudioSelection(command.value);
                continue;
            }
            if (command.kind == EmbeddedCommand::Kind::Tool) {
                g_engine.SetStudioTool(command.value);
                continue;
            }
            try {
                const bool loaded = g_engine.LoadWorld(
                    EmbeddedPathFromUtf8(command.projectPath), false);
                const std::string result = loaded
                    ? "GB_LOAD_OK " + std::to_string(command.sequence) + "\n"
                    : "GB_LOAD_ERROR " + std::to_string(command.sequence) + " " +
                        HexEncode(g_engine.LastLoadError()) + "\n";
                WriteEmbeddedOutputLine(result);
            } catch (const std::exception& error) {
                WriteEmbeddedOutputLine(
                    "GB_LOAD_ERROR " + std::to_string(command.sequence) + " " +
                    HexEncode(error.what()) + "\n");
            }
        }
        return 0;
    }
    case kEmbeddedBoundsMessage: {
        EmbeddedWindowBounds bounds;
        {
            std::lock_guard lock(g_embeddedBoundsMutex);
            bounds = g_embeddedWindowBounds;
        }
        if (!bounds.visible) {
            ShowWindow(window, SW_HIDE);
            return 0;
        }
        SetWindowPos(
            window,
            HWND_TOP,
            bounds.x,
            bounds.y,
            bounds.width,
            bounds.height,
            SWP_NOACTIVATE | SWP_SHOWWINDOW);
        return 0;
    }
    case WM_PAINT: {
        PAINTSTRUCT paint{};
        HDC deviceContext = BeginPaint(window, &paint);
        if (g_showLoadingScreen) {
            RECT client{};
            GetClientRect(window, &client);
            HBRUSH background = CreateSolidBrush(RGB(12, 16, 24));
            if (background) {
                FillRect(deviceContext, &client, background);
                DeleteObject(background);
            }
            SetBkMode(deviceContext, TRANSPARENT);
            SetTextColor(deviceContext, RGB(235, 240, 248));
            const LONG clientWidth = client.right - client.left;
            const LONG clientHeight = client.bottom - client.top;
            RECT messageBounds{
                client.left,
                client.top + clientHeight * 44 / 100,
                client.right,
                client.top + clientHeight * 44 / 100 + 36
            };
            DrawTextW(
                deviceContext,
                g_loadingMessage.c_str(),
                -1,
                &messageBounds,
                DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            const LONG barWidth = std::min<LONG>(420, std::max<LONG>(0, clientWidth - 80));
            const LONG barLeft = client.left + (clientWidth - barWidth) / 2;
            const LONG barTop = messageBounds.bottom + 24;
            RECT progressTrack{ barLeft, barTop, barLeft + barWidth, barTop + 8 };
            HBRUSH trackBrush = CreateSolidBrush(RGB(42, 49, 61));
            if (trackBrush) {
                FillRect(deviceContext, &progressTrack, trackBrush);
                DeleteObject(trackBrush);
            }
            RECT progressFill = progressTrack;
            progressFill.right = barLeft + barWidth * g_loadingProgress / 100;
            HBRUSH fillBrush = CreateSolidBrush(RGB(91, 205, 151));
            if (fillBrush && g_loadingProgress > 0) {
                FillRect(deviceContext, &progressFill, fillBrush);
            }
            if (fillBrush) DeleteObject(fillBrush);
            const std::wstring progressText = std::to_wstring(g_loadingProgress) + L"%";
            RECT progressLabel{
                client.left,
                progressTrack.bottom + 12,
                client.right,
                progressTrack.bottom + 36
            };
            SetTextColor(deviceContext, RGB(161, 174, 192));
            DrawTextW(
                deviceContext,
                progressText.c_str(),
                -1,
                &progressLabel,
                DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }
        EndPaint(window, &paint);
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_SIZE:
        if (wParam != SIZE_MINIMIZED) {
            g_engine.Resize(LOWORD(lParam), HIWORD(lParam));
        }
        WriteNativeHudBounds(window);
        return 0;
    case WM_MOVE:
        WriteNativeHudBounds(window);
        break;
    case WM_SHOWWINDOW:
        WriteNativeHudBounds(window);
        break;
    case WM_TIMER:
        if (wParam == kNativeHudStateTimer) {
            if (g_externalHudEnabled || g_embeddedWindow) {
                g_engine.SetApplicationActive(
                    IsNativeEngineProcessForeground() || IsEmbeddedHostProcessForeground());
                if (g_externalHudEnabled) WriteNativeHudBounds(window);
            }
            g_engine.PublishHudState();
            return 0;
        }
        break;
    case WM_SETCURSOR:
        if (g_engine.FirstPersonMouseLocked() && LOWORD(lParam) == HTCLIENT) {
            SetCursor(nullptr);
            return TRUE;
        }
        break;
    case WM_MOUSEMOVE:
        if (g_embeddedWindow && g_studioEditorMode) {
            WriteEmbeddedMouseEvent(
                "mouseMove", GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam), {}, 0, wParam);
            return 0;
        }
        break;
    case WM_LBUTTONDOWN:
    case WM_MBUTTONDOWN:
    case WM_RBUTTONDOWN:
        if (g_embeddedWindow && g_studioEditorMode) {
            const char* button = message == WM_LBUTTONDOWN ? "left"
                : message == WM_MBUTTONDOWN ? "middle" : "right";
            WriteEmbeddedMouseEvent(
                "mouseDown", GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam), button, 0, wParam);
            SetCapture(window);
            return 0;
        }
        if (message == WM_LBUTTONDOWN &&
            g_engine.HandleMenuClick(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam))) {
            return 0;
        }
        if (g_engine.MenuOpen()) {
            return 0;
        }
        if (message == WM_LBUTTONDOWN &&
            g_engine.SetMouseMoveTarget(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam))) {
            return 0;
        }
        if (message != WM_RBUTTONDOWN) break;
        g_looking = true;
        SetCapture(window);
        return 0;
    case WM_LBUTTONUP:
    case WM_MBUTTONUP:
    case WM_RBUTTONUP:
        if (g_embeddedWindow && g_studioEditorMode) {
            const char* button = message == WM_LBUTTONUP ? "left"
                : message == WM_MBUTTONUP ? "middle" : "right";
            WriteEmbeddedMouseEvent(
                "mouseUp", GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam), button, 0, wParam);
            if (GetCapture() == window) ReleaseCapture();
            return 0;
        }
        if (message != WM_RBUTTONUP) break;
        g_looking = false;
        ReleaseCapture();
        return 0;
    case WM_INPUT:
        if (g_looking || g_engine.FirstPersonMouseLocked()) {
            RAWINPUT input{};
            UINT inputSize = sizeof(input);
            const UINT readSize = GetRawInputData(
                reinterpret_cast<HRAWINPUT>(lParam),
                RID_INPUT,
                &input,
                &inputSize,
                sizeof(RAWINPUTHEADER));
            if (readSize == sizeof(input) && input.header.dwType == RIM_TYPEMOUSE) {
                g_engine.Look(
                    static_cast<float>(input.data.mouse.lLastX),
                    static_cast<float>(input.data.mouse.lLastY));
                if (g_engine.FirstPersonMouseLocked()) {
                    g_engine.CenterFirstPersonMouseCursor();
                }
            }
        }
        return 0;
    case WM_MOUSEWHEEL:
        if (g_embeddedWindow && g_studioEditorMode) {
            POINT cursor{
                GET_X_LPARAM(lParam),
                GET_Y_LPARAM(lParam)
            };
            ScreenToClient(window, &cursor);
            WriteEmbeddedMouseEvent(
                "mouseWheel", cursor.x, cursor.y, {},
                GET_WHEEL_DELTA_WPARAM(wParam), GET_KEYSTATE_WPARAM(wParam));
            return 0;
        }
        g_engine.Zoom(static_cast<float>(GET_WHEEL_DELTA_WPARAM(wParam)));
        return 0;
    case WM_ACTIVATEAPP:
        g_engine.SetApplicationActive(
            wParam != FALSE || IsEmbeddedHostProcessForeground());
        if (wParam == FALSE) {
            g_looking = false;
            if (GetCapture() == window) ReleaseCapture();
        }
        WriteNativeHudBounds(window);
        return 0;
    case WM_KEYDOWN:
    case WM_SYSKEYDOWN:
        if (g_embeddedWindow && g_studioEditorMode) {
            WriteEmbeddedKeyEvent(true, wParam, lParam);
            return 0;
        }
        if (g_externalHudEnabled && wParam == VK_ESCAPE) {
            WriteEmbeddedOutputLine("GBX_HUD_KEY Escape\n");
            return 0;
        }
        if (g_engine.ChatInputActive()) {
            if (wParam == VK_RETURN) g_engine.SubmitChatInput();
            else if (wParam == VK_ESCAPE) g_engine.CancelChatInput();
            else if (wParam == VK_BACK) g_engine.BackspaceChatCharacter();
            return 0;
        }
        if (g_engine.HandleMenuKey(static_cast<UINT>(wParam))) return 0;
        if (wParam == VK_F3 && (lParam & (1LL << 30)) == 0) {
            g_engine.ToggleCollisionDebug();
            return 0;
        }
        if (wParam == 'O' && (GetAsyncKeyState(VK_CONTROL) & 0x8000)) {
            g_engine.OpenWorldDialog();
            return 0;
        }
        if (wParam == 'R' && (lParam & (1LL << 30)) == 0) {
            g_engine.RespawnPlayer();
            return 0;
        }
        if (wParam == 'P' && (lParam & (1LL << 30)) == 0) {
            g_engine.ToggleGameplay();
            return 0;
        }
        break;
    case WM_CHAR:
        if (g_externalHudEnabled && wParam == L'/') {
            WriteEmbeddedOutputLine("GBX_HUD_KEY Slash\n");
            return 0;
        }
        if (g_engine.ChatInputActive()) {
            g_engine.AppendChatCharacter(static_cast<wchar_t>(wParam));
            return 0;
        }
        if (wParam == L'/' && !g_engine.MenuOpen()) {
            g_engine.BeginChatInput();
            return 0;
        }
        break;
    case WM_KEYUP:
    case WM_SYSKEYUP:
        if (g_embeddedWindow && g_studioEditorMode) {
            WriteEmbeddedKeyEvent(false, wParam, lParam);
            return 0;
        }
        break;
    case WM_CAPTURECHANGED:
        g_looking = false;
        return 0;
    case WM_DESTROY:
        g_engine.SetApplicationActive(false);
        PostQuitMessage(0);
        return 0;
    default:
        return DefWindowProcW(window, message, wParam, lParam);
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

} // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int showCommand) {
    try {
        WriteNativeErrorLog("startup: engine process entered wWinMain");
        const HRESULT comResult = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        if (FAILED(comResult)) {
            std::ostringstream details;
            details << "startup_failure: COM initialization failed (HRESULT 0x"
                    << std::hex << std::uppercase << static_cast<unsigned long>(comResult) << ')';
            WriteNativeErrorLog(details.str());
            MessageBoxW(nullptr, L"Could not initialize Windows COM for texture decoding.",
                L"GreenBlox Native Engine", MB_OK | MB_ICONERROR);
            return 1;
        }
        struct ComApartment {
            ~ComApartment() { CoUninitialize(); }
        } comApartment;

        int argumentCount = 0;
        LPWSTR* arguments = CommandLineToArgvW(GetCommandLineW(), &argumentCount);
        if (!arguments) {
            const DWORD error = GetLastError();
            WriteNativeErrorLog("startup_failure: could not parse the engine command line (Win32 error " +
                std::to_string(error) + ')');
            MessageBoxW(nullptr, L"Could not read the engine command line.",
                L"GreenBlox Native Engine", MB_OK | MB_ICONERROR);
            return 1;
        }
        std::filesystem::path projectPath;
        HWND embeddedParent = nullptr;
        bool launchInPlayMode = false;
        bool launchInStudioEditMode = false;
        bool launchInEmbeddedOverlay = false;
        constexpr std::wstring_view embeddedParentPrefix = L"--embedded-parent=";
        for (int index = 1; index < argumentCount; ++index) {
            const std::wstring_view argument(arguments[index]);
            if (argument == L"--play") {
                launchInPlayMode = true;
            } else if (argument == L"--studio-edit") {
                launchInStudioEditMode = true;
            } else if (argument == L"--embedded-overlay") {
                launchInEmbeddedOverlay = true;
            } else if (argument.starts_with(embeddedParentPrefix)) {
                const wchar_t* value = arguments[index] + embeddedParentPrefix.size();
                wchar_t* end = nullptr;
                const unsigned long long parsedHandle = std::wcstoull(value, &end, 10);
                if (!value[0] || !end || *end != L'\0' || parsedHandle == 0 ||
                    parsedHandle > std::numeric_limits<uintptr_t>::max()) {
                    LocalFree(arguments);
                    WriteNativeErrorLog("startup_failure: invalid embedded parent window handle");
                    return 1;
                }
                embeddedParent = reinterpret_cast<HWND>(
                    static_cast<uintptr_t>(parsedHandle));
            } else if (!argument.starts_with(L"--") && projectPath.empty()) {
                projectPath = arguments[index];
            }
        }
        LocalFree(arguments);
        if (embeddedParent && !IsWindow(embeddedParent)) {
            WriteNativeErrorLog("startup_failure: embedded parent window is not valid");
            return 1;
        }
        if (embeddedParent &&
            GetWindowThreadProcessId(embeddedParent, &g_embeddedHostProcessId) == 0) {
            WriteNativeErrorLog("startup_failure: could not resolve embedded host process");
            return 1;
        }
        if (launchInEmbeddedOverlay && (!embeddedParent || launchInStudioEditMode)) {
            WriteNativeErrorLog("startup_failure: invalid embedded overlay mode");
            return 1;
        }
        g_embeddedWindow = embeddedParent != nullptr;
        g_studioEditorMode = g_embeddedWindow && launchInStudioEditMode;
        g_externalHudEnabled =
            ReadEnvironmentVariable(L"GREENBLOX_NATIVE_HUD_OVERLAY") == L"1";

        WNDCLASSEXW windowClass{};
        windowClass.cbSize = sizeof(windowClass);
        windowClass.style = CS_HREDRAW | CS_VREDRAW;
        windowClass.lpfnWndProc = WindowProcedure;
        windowClass.hInstance = instance;
        windowClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        windowClass.lpszClassName = kWindowClass;
        if (!RegisterClassExW(&windowClass)) {
            const DWORD error = GetLastError();
            WriteNativeErrorLog("startup_failure: could not register the engine window (Win32 error " +
                std::to_string(error) + ')');
            MessageBoxW(nullptr, L"Could not register the engine window.", L"GreenBlox Native Engine", MB_OK | MB_ICONERROR);
            return 1;
        }

        const DWORD windowStyle = embeddedParent
            ? (launchInEmbeddedOverlay
                ? WS_POPUP | WS_CLIPSIBLINGS | WS_CLIPCHILDREN
                : WS_CHILD | WS_CLIPSIBLINGS | WS_CLIPCHILDREN)
            : WS_OVERLAPPEDWINDOW;
        HWND window = CreateWindowExW(
            0, kWindowClass, L"GreenBlox Native Engine — Direct3D 11",
            windowStyle,
            embeddedParent ? 0 : CW_USEDEFAULT,
            embeddedParent ? 0 : CW_USEDEFAULT,
            embeddedParent ? 1 : 1280,
            embeddedParent ? 1 : 800,
            embeddedParent, nullptr, instance, nullptr);
        if (!window) {
            const DWORD error = GetLastError();
            WriteNativeErrorLog("startup_failure: could not create the engine window (Win32 error " +
                std::to_string(error) + ')');
            MessageBoxW(nullptr, L"Could not create the engine window.", L"GreenBlox Native Engine", MB_OK | MB_ICONERROR);
            return 1;
        }
        g_nativeLoadingWindow = window;

        WriteNativeErrorLog("startup: Direct3D initialization started");
        if (!g_engine.Initialize(window)) {
            WriteNativeErrorLog("startup_failure: renderer initialization returned false");
            return 1;
        }
        if (!embeddedParent &&
            ReadBooleanEnvironment(L"GREENBLOX_NATIVE_FULLSCREEN", false) &&
            !g_engine.SetFullscreen(true)) {
            WriteNativeErrorLog("startup_failure: could not apply fullscreen display mode");
        }
        g_engine.SetStudioEditorMode(g_studioEditorMode);
        WriteNativeErrorLog("startup: Direct3D initialization completed");

        if (embeddedParent) {
            std::thread(EmbeddedCommandThread, window).detach();
        } else if (g_externalHudEnabled) {
            std::thread(NativeHudCommandThread, window).detach();
        }
        g_loadingMessage = !projectPath.empty()
            ? L"Loading Studio project..."
            : L"Starting Native Engine...";
        g_loadingProgress = 0;
        g_showLoadingScreen = true;
        ShowWindow(window, embeddedParent ? SW_HIDE : showCommand);
        UpdateWindow(window);
        WriteNativeErrorLog("startup: engine loading screen shown");

        if (!projectPath.empty()) {
            WriteNativeErrorLog("startup: Studio project loading started");
            if (!g_engine.LoadWorld(projectPath)) {
                WriteNativeErrorLog("startup_failure: Studio project loading returned false");
                return 1;
            }
            WriteNativeErrorLog("startup: Studio project loaded");
        }
        g_engine.ApplyLaunchGraphicsSettings();
        if (launchInPlayMode) {
            g_engine.StartPlayerMode();
            const std::wstring joinCode = ReadEnvironmentVariable(L"GREENBLOX_JOIN_CODE");
            const bool multiplayerRequested =
                ReadEnvironmentVariable(L"GREENBLOX_MULTIPLAYER") == L"1" ||
                !joinCode.empty();
            if (multiplayerRequested) {
                SetNativeLoadingProgress(96, L"Connecting to GreenBlox...");
                g_engine.StartNativeSession(
                    WideToUtf8(ReadEnvironmentVariable(L"GREENBLOX_STUDIO_URL")),
                    WideToUtf8(ReadEnvironmentVariable(L"GREENBLOX_AUTH_TOKEN")),
                    WideToUtf8(ReadEnvironmentVariable(L"GREENBLOX_PLACE_ID")),
                    WideToUtf8(ReadEnvironmentVariable(L"GREENBLOX_PLACE_REVISION")),
                    WideToUtf8(joinCode));
                g_engine.WaitForNativeSessionReady(std::chrono::seconds(20));
            }
        }

        SetNativeLoadingProgress(100, L"Ready");
        g_showLoadingScreen = false;
        if (g_externalHudEnabled || g_embeddedWindow) {
            g_engine.SetApplicationActive(
                IsNativeEngineProcessForeground() || IsEmbeddedHostProcessForeground());
            if (g_externalHudEnabled) WriteNativeHudBounds(window);
            SetTimer(window, kNativeHudStateTimer, 250, nullptr);
        }
        InvalidateRect(window, nullptr, TRUE);
        std::printf("GB_NATIVE_READY\n");
        std::fflush(stdout);

        MSG message{};
        while (message.message != WM_QUIT) {
            if (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
                TranslateMessage(&message);
                DispatchMessageW(&message);
            } else if (g_engine.ShouldRender()) {
                g_engine.Render();
            } else {
                WaitMessage();
            }
        }
        return static_cast<int>(message.wParam);
    } catch (const std::exception& error) {
        const std::string message = std::string("fatal_exception: ") + error.what();
        WriteNativeErrorLog(message);
        const int count = MultiByteToWideChar(CP_UTF8, 0, error.what(), -1, nullptr, 0);
        std::wstring details = L"An unexpected Native Engine error occurred. See the diagnostic log.";
        if (count > 1) {
            details.resize(static_cast<size_t>(count));
            MultiByteToWideChar(CP_UTF8, 0, error.what(), -1, details.data(), count);
            details.pop_back();
        }
        MessageBoxW(nullptr, details.c_str(), L"GreenBlox Native Engine", MB_OK | MB_ICONERROR);
        return 1;
    }
}
