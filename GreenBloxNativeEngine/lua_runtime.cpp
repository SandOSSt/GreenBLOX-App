#include "lua_runtime.h"

#include "lua.h"
#include "lualib.h"
#include "luacode.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <initializer_list>
#include <optional>
#include <sstream>
#include <string_view>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace {

constexpr size_t kMaximumScriptCount = 128;
constexpr size_t kMaximumScriptBytes = 1024 * 1024;
constexpr size_t kMaximumMemoryBytes = 32 * 1024 * 1024;
constexpr size_t kMaximumMessages = 256;
constexpr size_t kMaximumCreatedParts = 1000;
constexpr size_t kMaximumHeartbeatCallbacks = 128;
constexpr size_t kMaximumCallbackInstructionBudget = 1000000;
constexpr unsigned int kMaximumCallbackTimeBudgetMs = 50;
constexpr auto kMaximumExecutionTime = std::chrono::milliseconds(500);

struct HeartbeatCallback {
    int functionRef = LUA_NOREF;
    bool connected = true;
    uint32_t generation = 1;
};

struct ModuleScriptRuntime {
    enum class State {
        Unloaded,
        Loading,
        Loaded
    };

    gblua::Script script;
    int instanceRef = LUA_NOREF;
    int resultRef = LUA_NOREF;
    State state = State::Unloaded;
};

struct Runtime {
    const std::vector<gblua::Entity>* entities = nullptr;
    std::chrono::steady_clock::time_point deadline;
    size_t allocatedBytes = 0;
    int workspaceRef = LUA_NOREF;
    int runServiceRef = LUA_NOREF;
    std::vector<int> scriptInstanceRefs;
    std::vector<ModuleScriptRuntime> modules;
    std::unordered_map<const void*, size_t> moduleIndicesByInstance;
    std::unordered_map<std::string, int> scriptFolderRefs;
    std::vector<int> createdPartRefs;
    std::vector<int> createdPartDataRefs;
    std::vector<bool> createdPartDestroyed;
    std::vector<HeartbeatCallback> heartbeatCallbacks;
    std::vector<uint32_t> freeHeartbeatSlots;
    std::vector<std::string> messages;
    size_t activeHeartbeatCallbacks = 0;
    size_t maxHeartbeatCallbacks = 0;
    size_t callbackInstructionBudget = 0;
    size_t callbackInstructionChecks = 0;
    bool heartbeatEnabled = false;
    bool callbackActive = false;
    bool instructionBudgetExceeded = false;
    bool timedOut = false;
};

char* CompileScriptSource(
    const gblua::Script& script,
    lua_CompileOptions& options,
    size_t* bytecodeSize);

void* Allocate(void* userdata, void* pointer, size_t oldSize, size_t newSize) {
    auto& runtime = *static_cast<Runtime*>(userdata);
    const size_t actualOldSize = pointer ? oldSize : 0;
    const size_t retainedBytes = runtime.allocatedBytes >= actualOldSize
        ? runtime.allocatedBytes - actualOldSize
        : 0;

    if (newSize == 0) {
        std::free(pointer);
        runtime.allocatedBytes = retainedBytes;
        return nullptr;
    }
    if (newSize > kMaximumMemoryBytes - retainedBytes) return nullptr;

    void* resized = std::realloc(pointer, newSize);
    if (resized) runtime.allocatedBytes = retainedBytes + newSize;
    return resized;
}

void Interrupt(lua_State* state, int) {
    auto* runtime = static_cast<Runtime*>(lua_callbacks(state)->userdata);
    if (!runtime) return;
    if (runtime->callbackActive &&
        ++runtime->callbackInstructionChecks > runtime->callbackInstructionBudget) {
        runtime->instructionBudgetExceeded = true;
        luaL_errorL(state, "Heartbeat callback exceeded its instruction budget");
    }
    if (std::chrono::steady_clock::now() >= runtime->deadline) {
        runtime->timedOut = true;
        luaL_errorL(state, runtime->callbackActive
            ? "Heartbeat callback exceeded its time budget"
            : "script exceeded the 500 ms execution limit");
    }
}

Runtime* ClosureRuntime(lua_State* state) {
    return static_cast<Runtime*>(lua_touserdata(state, lua_upvalueindex(1)));
}

int Log(lua_State* state) {
    Runtime* runtime = ClosureRuntime(state);
    if (!runtime) return 0;

    std::ostringstream line;
    const int argumentCount = lua_gettop(state);
    for (int index = 1; index <= argumentCount; ++index) {
        if (index > 1) line << '\t';
        size_t length = 0;
        const char* text = luaL_tolstring(state, index, &length);
        if (text) line.write(text, static_cast<std::streamsize>(length));
        lua_pop(state, 1);
    }
    if (runtime->messages.size() < kMaximumMessages) {
        runtime->messages.push_back(line.str());
    }
    return 0;
}

void PushRuntimeClosure(lua_State* state, Runtime* runtime, lua_CFunction function, const char* name) {
    lua_pushlightuserdata(state, runtime);
    lua_pushcclosure(state, function, name, 1);
}

int FindFirstChild(lua_State* state) {
    Runtime* runtime = ClosureRuntime(state);
    const char* childName = luaL_checkstring(state, 2);
    if (!runtime) {
        lua_pushnil(state);
        return 1;
    }

    lua_getfield(state, 1, childName);
    if (lua_istable(state, -1)) return 1;
    lua_pop(state, 1);
    if (!runtime->entities) {
        lua_pushnil(state);
        return 1;
    }

    for (const gblua::Entity& entity : *runtime->entities) {
        if (entity.name != childName) continue;
        lua_newtable(state);
        lua_pushlstring(state, entity.name.data(), entity.name.size());
        lua_setfield(state, -2, "Name");
        lua_pushlstring(state, entity.className.data(), entity.className.size());
        lua_setfield(state, -2, "ClassName");
        return 1;
    }
    for (size_t index = 0; index < runtime->createdPartRefs.size(); ++index) {
        if (index < runtime->createdPartDestroyed.size() &&
            runtime->createdPartDestroyed[index]) continue;
        lua_getref(state, runtime->createdPartRefs[index]);
        const int instanceIndex = lua_gettop(state);
        lua_getfield(state, instanceIndex, "Parent");
        lua_getref(state, runtime->workspaceRef);
        const bool directWorkspaceChild = lua_rawequal(state, -1, -2) != 0;
        lua_pop(state, 2);
        if (!directWorkspaceChild) {
            lua_pop(state, 1);
            continue;
        }
        lua_getfield(state, instanceIndex, "Name");
        const char* name = lua_tostring(state, -1);
        const bool matches = name && childName == std::string_view(name);
        lua_pop(state, 1);
        if (matches) return 1;
        lua_pop(state, 1);
    }

    lua_pushnil(state);
    return 1;
}

constexpr char kVector3MetatableKey[] = "GreenBlox.Vector3";

struct Vector3Components {
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
};

void PushVector3(lua_State* state, double x, double y, double z);

Vector3Components ReadVector3(lua_State* state, int index) {
    luaL_checktype(state, index, LUA_TTABLE);
    lua_getfield(state, index, "X");
    const double x = luaL_checknumber(state, -1);
    lua_pop(state, 1);
    lua_getfield(state, index, "Y");
    const double y = luaL_checknumber(state, -1);
    lua_pop(state, 1);
    lua_getfield(state, index, "Z");
    const double z = luaL_checknumber(state, -1);
    lua_pop(state, 1);
    return { x, y, z };
}

int Vector3Dot(lua_State* state) {
    const Vector3Components left = ReadVector3(state, 1);
    const Vector3Components right = ReadVector3(state, 2);
    lua_pushnumber(
        state,
        left.x * right.x + left.y * right.y + left.z * right.z);
    return 1;
}

int Vector3Cross(lua_State* state) {
    const Vector3Components left = ReadVector3(state, 1);
    const Vector3Components right = ReadVector3(state, 2);
    PushVector3(
        state,
        left.y * right.z - left.z * right.y,
        left.z * right.x - left.x * right.z,
        left.x * right.y - left.y * right.x);
    return 1;
}

int Vector3Lerp(lua_State* state) {
    const Vector3Components start = ReadVector3(state, 1);
    const Vector3Components target = ReadVector3(state, 2);
    const double alpha = luaL_checknumber(state, 3);
    PushVector3(
        state,
        start.x + (target.x - start.x) * alpha,
        start.y + (target.y - start.y) * alpha,
        start.z + (target.z - start.z) * alpha);
    return 1;
}

int Vector3Index(lua_State* state) {
    const Vector3Components vector = ReadVector3(state, 1);
    const char* key = luaL_checkstring(state, 2);
    if (std::string_view(key) == "Magnitude") {
        lua_pushnumber(
            state,
            std::sqrt(vector.x * vector.x + vector.y * vector.y + vector.z * vector.z));
    } else if (std::string_view(key) == "Unit") {
        const double magnitude =
            std::sqrt(vector.x * vector.x + vector.y * vector.y + vector.z * vector.z);
        if (magnitude > 1e-12) {
            PushVector3(
                state, vector.x / magnitude, vector.y / magnitude, vector.z / magnitude);
        } else {
            PushVector3(state, 0.0, 0.0, 0.0);
        }
    } else if (std::string_view(key) == "Dot") {
        lua_pushcclosure(state, Vector3Dot, "Vector3.Dot", 0);
    } else if (std::string_view(key) == "Cross") {
        lua_pushcclosure(state, Vector3Cross, "Vector3.Cross", 0);
    } else if (std::string_view(key) == "Lerp") {
        lua_pushcclosure(state, Vector3Lerp, "Vector3.Lerp", 0);
    } else {
        lua_pushnil(state);
    }
    return 1;
}

int Vector3Add(lua_State* state) {
    const Vector3Components left = ReadVector3(state, 1);
    const Vector3Components right = ReadVector3(state, 2);
    PushVector3(state, left.x + right.x, left.y + right.y, left.z + right.z);
    return 1;
}

int Vector3Subtract(lua_State* state) {
    const Vector3Components left = ReadVector3(state, 1);
    const Vector3Components right = ReadVector3(state, 2);
    PushVector3(state, left.x - right.x, left.y - right.y, left.z - right.z);
    return 1;
}

int Vector3Negate(lua_State* state) {
    const Vector3Components value = ReadVector3(state, 1);
    PushVector3(state, -value.x, -value.y, -value.z);
    return 1;
}

int Vector3Multiply(lua_State* state) {
    Vector3Components value;
    double scalar = 0.0;
    if (lua_istable(state, 1)) {
        value = ReadVector3(state, 1);
        scalar = luaL_checknumber(state, 2);
    } else {
        scalar = luaL_checknumber(state, 1);
        value = ReadVector3(state, 2);
    }
    PushVector3(state, value.x * scalar, value.y * scalar, value.z * scalar);
    return 1;
}

int Vector3Divide(lua_State* state) {
    const Vector3Components value = ReadVector3(state, 1);
    const double scalar = luaL_checknumber(state, 2);
    if (scalar == 0.0) {
        luaL_argerror(state, 2, "divisor must not be zero");
        return 0;
    }
    PushVector3(state, value.x / scalar, value.y / scalar, value.z / scalar);
    return 1;
}

void PushVector3Metatable(lua_State* state) {
    lua_getfield(state, LUA_REGISTRYINDEX, kVector3MetatableKey);
    if (lua_istable(state, -1)) return;
    lua_pop(state, 1);

    lua_newtable(state);
    for (const auto& [key, function, name] : {
             std::tuple{"__index", Vector3Index, "Vector3.__index"},
             std::tuple{"__add", Vector3Add, "Vector3.__add"},
             std::tuple{"__sub", Vector3Subtract, "Vector3.__sub"},
             std::tuple{"__unm", Vector3Negate, "Vector3.__unm"},
             std::tuple{"__mul", Vector3Multiply, "Vector3.__mul"},
             std::tuple{"__div", Vector3Divide, "Vector3.__div"}}) {
        lua_pushcclosure(state, function, name, 0);
        lua_setfield(state, -2, key);
    }
    lua_pushliteral(state, "Vector3");
    lua_setfield(state, -2, "__metatable");
    lua_setreadonly(state, -1, true);
    lua_pushvalue(state, -1);
    lua_setfield(state, LUA_REGISTRYINDEX, kVector3MetatableKey);
}

void PushVector3(lua_State* state, double x, double y, double z) {
    lua_newtable(state);
    for (const auto& [key, value] : {
             std::pair{"X", x}, std::pair{"Y", y}, std::pair{"Z", z}}) {
        lua_pushnumber(state, value);
        lua_setfield(state, -2, key);
    }
    PushVector3Metatable(state);
    lua_setmetatable(state, -2);
}

void PushWorkspace(lua_State* state, Runtime* runtime) {
    if (runtime->workspaceRef != LUA_NOREF) {
        lua_getref(state, runtime->workspaceRef);
        return;
    }
    lua_newtable(state);
    lua_pushliteral(state, "Workspace");
    lua_setfield(state, -2, "Name");
    PushRuntimeClosure(state, runtime, FindFirstChild, "Workspace.FindFirstChild");
    lua_setfield(state, -2, "FindFirstChild");
    runtime->workspaceRef = lua_ref(state, -1);
}

int Vector3New(lua_State* state) {
    PushVector3(
        state,
        luaL_checknumber(state, 1),
        luaL_checknumber(state, 2),
        luaL_checknumber(state, 3));
    return 1;
}

int Color3New(lua_State* state) {
    lua_newtable(state);
    for (const auto& [key, index] : {
             std::pair{"R", 1}, std::pair{"G", 2}, std::pair{"B", 3}}) {
        lua_pushnumber(state, luaL_checknumber(state, index));
        lua_setfield(state, -2, key);
    }
    return 1;
}

void PushColor3(lua_State* state, double red, double green, double blue) {
    lua_newtable(state);
    for (const auto& [key, value] : {
             std::pair{"R", red}, std::pair{"G", green}, std::pair{"B", blue}}) {
        lua_pushnumber(state, value);
        lua_setfield(state, -2, key);
    }
}

int Color3FromRGB(lua_State* state) {
    lua_newtable(state);
    for (const auto& [key, index] : {
             std::pair{"R", 1}, std::pair{"G", 2}, std::pair{"B", 3}}) {
        const float channel = std::clamp(
            static_cast<float>(luaL_checknumber(state, index)), 0.0f, 255.0f) / 255.0f;
        const float linear = channel <= 0.04045f
            ? channel / 12.92f
            : std::pow((channel + 0.055f) / 1.055f, 2.4f);
        lua_pushnumber(state, linear);
        lua_setfield(state, -2, key);
    }
    return 1;
}

void DestroyInstanceAt(lua_State* state, Runtime& runtime, size_t instanceIndex) {
    if (instanceIndex >= runtime.createdPartRefs.size() ||
        instanceIndex >= runtime.createdPartDestroyed.size() ||
        runtime.createdPartDestroyed[instanceIndex]) return;

    runtime.createdPartDestroyed[instanceIndex] = true;
    lua_getref(state, runtime.createdPartRefs[instanceIndex]);
    const int instanceTable = lua_gettop(state);
    for (size_t childIndex = 0; childIndex < runtime.createdPartRefs.size(); ++childIndex) {
        if (childIndex == instanceIndex || runtime.createdPartDestroyed[childIndex]) continue;
        lua_getref(state, runtime.createdPartDataRefs[childIndex]);
        lua_pushliteral(state, "Parent");
        lua_rawget(state, -2);
        const bool isChild = lua_rawequal(state, instanceTable, -1) != 0;
        lua_pop(state, 2);
        if (isChild) DestroyInstanceAt(state, runtime, childIndex);
    }
    lua_pop(state, 1);

    lua_getref(state, runtime.createdPartDataRefs[instanceIndex]);
    lua_pushliteral(state, "Parent");
    lua_pushnil(state);
    lua_rawset(state, -3);
    lua_pop(state, 1);
}

int DestroyInstance(lua_State* state) {
    Runtime* runtime = ClosureRuntime(state);
    const lua_Integer instanceIndex = lua_tointeger(state, lua_upvalueindex(2));
    if (runtime && instanceIndex >= 0) {
        DestroyInstanceAt(state, *runtime, static_cast<size_t>(instanceIndex));
    }
    return 0;
}

int InstanceIndex(lua_State* state) {
    Runtime* runtime = ClosureRuntime(state);
    const lua_Integer instanceIndex = lua_tointeger(state, lua_upvalueindex(2));
    if (!runtime || instanceIndex < 0 ||
        static_cast<size_t>(instanceIndex) >= runtime->createdPartDataRefs.size()) {
        lua_pushnil(state);
        return 1;
    }
    const char* key = lua_tostring(state, 2);
    if (key && std::string_view(key) == "Destroy") {
        lua_pushlightuserdata(state, runtime);
        lua_pushinteger(state, instanceIndex);
        lua_pushcclosure(state, DestroyInstance, "Instance.Destroy", 2);
        return 1;
    }
    lua_getref(state, runtime->createdPartDataRefs[static_cast<size_t>(instanceIndex)]);
    lua_pushvalue(state, 2);
    lua_rawget(state, -2);
    return 1;
}

int InstanceNewIndex(lua_State* state) {
    Runtime* runtime = ClosureRuntime(state);
    const lua_Integer instanceIndex = lua_tointeger(state, lua_upvalueindex(2));
    if (!runtime || instanceIndex < 0 ||
        static_cast<size_t>(instanceIndex) >= runtime->createdPartDataRefs.size()) {
        luaL_error(state, "Attempt to modify an invalid Instance");
        return 0;
    }
    const size_t index = static_cast<size_t>(instanceIndex);
    if (index >= runtime->createdPartDestroyed.size() ||
        runtime->createdPartDestroyed[index]) {
        luaL_error(state, "Attempt to modify a destroyed Instance");
        return 0;
    }
    lua_getref(state, runtime->createdPartDataRefs[index]);
    lua_pushvalue(state, 2);
    lua_pushvalue(state, 3);
    lua_rawset(state, -3);
    return 0;
}

int InstanceNew(lua_State* state) {
    Runtime* runtime = ClosureRuntime(state);
    const char* className = luaL_checkstring(state, 1);
    if (std::string_view(className) != "Part") {
        luaL_error(state, "native Instance.new currently supports Part only");
        return 0;
    }
    if (!runtime || runtime->createdPartRefs.size() >= kMaximumCreatedParts) {
        luaL_error(state, "native scripts exceeded the 1000 created-Part limit");
        return 0;
    }

    const size_t instanceIndex = runtime->createdPartRefs.size();
    lua_newtable(state);
    lua_pushstring(state, className);
    lua_setfield(state, -2, "ClassName");
    lua_pushstring(state, className);
    lua_setfield(state, -2, "Name");
    PushVector3(state, 0.0, 0.0, 0.0);
    lua_setfield(state, -2, "Position");
    PushVector3(state, 4.0, 1.0, 2.0);
    lua_setfield(state, -2, "Size");
    lua_pushnumber(state, 0.0);
    lua_setfield(state, -2, "RotationY");
    PushColor3(state, 0.6, 0.65, 0.7);
    lua_setfield(state, -2, "Color");
    runtime->createdPartDataRefs.push_back(lua_ref(state, -1));
    lua_pop(state, 1);

    lua_newtable(state);
    runtime->createdPartRefs.push_back(lua_ref(state, -1));
    runtime->createdPartDestroyed.push_back(false);
    lua_newtable(state);
    lua_pushlightuserdata(state, runtime);
    lua_pushinteger(state, static_cast<lua_Integer>(instanceIndex));
    lua_pushcclosure(state, InstanceIndex, "Instance.__index", 2);
    lua_setfield(state, -2, "__index");
    lua_pushlightuserdata(state, runtime);
    lua_pushinteger(state, static_cast<lua_Integer>(instanceIndex));
    lua_pushcclosure(state, InstanceNewIndex, "Instance.__newindex", 2);
    lua_setfield(state, -2, "__newindex");
    lua_setmetatable(state, -2);
    return 1;
}

double ReadFieldNumber(lua_State* state, int tableIndex, const char* key, double fallback) {
    lua_getfield(state, tableIndex, key);
    const double value = lua_isnumber(state, -1) ? lua_tonumber(state, -1) : fallback;
    lua_pop(state, 1);
    return value;
}

double ReadRawFieldNumber(lua_State* state, int tableIndex, const char* key, double fallback) {
    lua_rawgetfield(state, tableIndex, key);
    const double value = lua_isnumber(state, -1) ? lua_tonumber(state, -1) : fallback;
    lua_pop(state, 1);
    return value;
}

bool ReadRawPartVector(lua_State* state, int partIndex, const char* key, float* values) {
    lua_getfield(state, partIndex, key);
    if (!lua_istable(state, -1)) {
        lua_pop(state, 1);
        return false;
    }
    const int vectorIndex = lua_gettop(state);
    lua_rawgetfield(state, vectorIndex, "X");
    const bool valid = lua_isnumber(state, -1);
    const double x = valid ? lua_tonumber(state, -1) : 0.0;
    lua_pop(state, 1);
    lua_rawgetfield(state, vectorIndex, "Y");
    const bool validY = lua_isnumber(state, -1);
    const double y = validY ? lua_tonumber(state, -1) : 0.0;
    lua_pop(state, 1);
    lua_rawgetfield(state, vectorIndex, "Z");
    const bool validZ = lua_isnumber(state, -1);
    const double z = validZ ? lua_tonumber(state, -1) : 0.0;
    lua_pop(state, 2);
    constexpr double kMaximumCoordinate = 1000000.0;
    if (!valid || !validY || !validZ ||
        !std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z) ||
        std::abs(x) > kMaximumCoordinate || std::abs(y) > kMaximumCoordinate ||
        std::abs(z) > kMaximumCoordinate) return false;
    values[0] = static_cast<float>(x);
    values[1] = static_cast<float>(y);
    values[2] = static_cast<float>(z);
    return true;
}

bool ReadCreatedPart(lua_State* state, Runtime& runtime, int ref, gblua::CreatedPart& part) {
    lua_getref(state, ref);
    const int partIndex = lua_gettop(state);
    lua_getfield(state, partIndex, "Parent");
    lua_getref(state, runtime.workspaceRef);
    const bool inWorkspace = lua_rawequal(state, -1, -2) != 0;
    lua_pop(state, 2);
    if (!inWorkspace) {
        lua_pop(state, 1);
        return false;
    }

    lua_getfield(state, partIndex, "Name");
    const char* name = lua_tostring(state, -1);
    if (name) part.name = name;
    lua_pop(state, 1);
    if (part.name.empty() ||
        !ReadRawPartVector(state, partIndex, "Position", part.position) ||
        !ReadRawPartVector(state, partIndex, "Size", part.size) ||
        part.size[0] <= 0.0f || part.size[1] <= 0.0f || part.size[2] <= 0.0f ||
        part.size[0] > 100000.0f || part.size[1] > 100000.0f ||
        part.size[2] > 100000.0f) {
        lua_pop(state, 1);
        return false;
    }
    const double rotationY = ReadFieldNumber(state, partIndex, "RotationY", 0.0);
    if (!std::isfinite(rotationY)) {
        lua_pop(state, 1);
        return false;
    }
    part.rotationY = static_cast<float>(std::remainder(rotationY, 360.0));
    lua_getfield(state, partIndex, "Color");
    if (lua_istable(state, -1)) {
        const int colorIndex = lua_gettop(state);
        for (const auto& [key, index] : {
                 std::pair{"R", 0}, std::pair{"G", 1}, std::pair{"B", 2}}) {
            const double channel = ReadRawFieldNumber(state, colorIndex, key, part.color[index]);
            if (std::isfinite(channel)) {
                part.color[index] = static_cast<float>(std::clamp(channel, 0.0, 1.0));
            }
        }
    }
    lua_pop(state, 2);
    return true;
}

bool SamePart(const gblua::CreatedPart& left, const gblua::CreatedPart& right) {
    if (left.name != right.name || left.rotationY != right.rotationY) return false;
    for (size_t index = 0; index < 3; ++index) {
        if (left.position[index] != right.position[index] ||
            left.size[index] != right.size[index] ||
            left.color[index] != right.color[index]) return false;
    }
    return true;
}

std::vector<std::optional<gblua::CreatedPart>> SnapshotCreatedParts(
    lua_State* state,
    Runtime& runtime) {
    std::vector<std::optional<gblua::CreatedPart>> snapshot;
    snapshot.reserve(runtime.createdPartRefs.size());
    for (size_t index = 0; index < runtime.createdPartRefs.size(); ++index) {
        if (index < runtime.createdPartDestroyed.size() &&
            runtime.createdPartDestroyed[index]) {
            snapshot.emplace_back(std::nullopt);
            continue;
        }
        gblua::CreatedPart part;
        if (ReadCreatedPart(state, runtime, runtime.createdPartRefs[index], part)) {
            snapshot.emplace_back(std::move(part));
        }
        else snapshot.emplace_back(std::nullopt);
    }
    return snapshot;
}

void AppendPartChanges(
    const std::vector<std::optional<gblua::CreatedPart>>& current,
    std::vector<std::optional<gblua::CreatedPart>>& previous,
    std::vector<gblua::PartChange>& changes,
    std::vector<gblua::CreatedPart>& parts) {
    parts.clear();
    parts.reserve(current.size());
    if (previous.size() < current.size()) previous.resize(current.size());
    for (size_t index = 0; index < current.size(); ++index) {
        const auto& now = current[index];
        auto& before = previous[index];
        if (now) {
            parts.push_back(*now);
            if (!before) {
                changes.push_back({ gblua::PartChange::Kind::Created, index + 1, *now });
            } else if (!SamePart(*before, *now)) {
                changes.push_back({ gblua::PartChange::Kind::Updated, index + 1, *now });
            }
        } else if (before) {
            changes.push_back({ gblua::PartChange::Kind::Removed, index + 1, *before });
        }
        before = now;
    }
}

int FireRemoteEvent(lua_State* state) {
    Runtime* runtime = ClosureRuntime(state);
    if (runtime && runtime->messages.size() < kMaximumMessages) {
        runtime->messages.emplace_back("[RemoteEvent] FireAllClients called; multiplayer delivery is unavailable.");
    }
    return 0;
}

int CreateRemoteEvent(lua_State* state) {
    const char* eventName = luaL_checkstring(state, 1);
    lua_newtable(state);
    lua_pushstring(state, eventName);
    lua_setfield(state, -2, "Name");
    Runtime* runtime = ClosureRuntime(state);
    PushRuntimeClosure(state, runtime, FireRemoteEvent, "RemoteEvent.FireAllClients");
    lua_setfield(state, -2, "FireAllClients");
    return 1;
}

int DisconnectHeartbeat(lua_State* state) {
    Runtime* runtime = ClosureRuntime(state);
    const lua_Integer slotIndex = lua_tointeger(state, lua_upvalueindex(2));
    const lua_Integer generation = lua_tointeger(state, lua_upvalueindex(3));
    if (runtime && slotIndex >= 0 &&
        static_cast<size_t>(slotIndex) < runtime->heartbeatCallbacks.size()) {
        HeartbeatCallback& callback = runtime->heartbeatCallbacks[static_cast<size_t>(slotIndex)];
        if (callback.connected && callback.generation == static_cast<uint32_t>(generation)) {
            callback.connected = false;
            lua_unref(state, callback.functionRef);
            callback.functionRef = LUA_NOREF;
            runtime->freeHeartbeatSlots.push_back(static_cast<uint32_t>(slotIndex));
            --runtime->activeHeartbeatCallbacks;
        }
    }
    return 0;
}

int HeartbeatConnect(lua_State* state) {
    Runtime* runtime = ClosureRuntime(state);
    luaL_checktype(state, 2, LUA_TFUNCTION);
    if (!runtime || runtime->activeHeartbeatCallbacks >= runtime->maxHeartbeatCallbacks) {
        luaL_error(state, "native session exceeded its Heartbeat callback limit");
        return 0;
    }

    const int functionRef = lua_ref(state, 2);
    uint32_t callbackSlot = 0;
    if (!runtime->freeHeartbeatSlots.empty()) {
        callbackSlot = runtime->freeHeartbeatSlots.back();
        runtime->freeHeartbeatSlots.pop_back();
        HeartbeatCallback& callback = runtime->heartbeatCallbacks[callbackSlot];
        ++callback.generation;
        if (callback.generation == 0) ++callback.generation;
        callback.functionRef = functionRef;
        callback.connected = true;
    } else {
        if (runtime->heartbeatCallbacks.size() >= kMaximumHeartbeatCallbacks) {
            lua_unref(state, functionRef);
            luaL_error(state, "native session exceeded its Heartbeat callback slot limit");
            return 0;
        }
        callbackSlot = static_cast<uint32_t>(runtime->heartbeatCallbacks.size());
        runtime->heartbeatCallbacks.push_back({ functionRef, true, 1 });
    }
    ++runtime->activeHeartbeatCallbacks;

    lua_newtable(state);
    lua_pushlightuserdata(state, runtime);
    lua_pushinteger(state, static_cast<lua_Integer>(callbackSlot));
    lua_pushinteger(
        state,
        static_cast<lua_Integer>(runtime->heartbeatCallbacks[callbackSlot].generation));
    lua_pushcclosure(state, DisconnectHeartbeat, "HeartbeatConnection.Disconnect", 3);
    lua_setfield(state, -2, "Disconnect");
    return 1;
}

void PushRunService(lua_State* state, Runtime* runtime) {
    if (runtime->runServiceRef != LUA_NOREF) {
        lua_getref(state, runtime->runServiceRef);
        return;
    }

    lua_newtable(state);
    lua_pushliteral(state, "RunService");
    lua_setfield(state, -2, "Name");
    lua_newtable(state);
    lua_pushliteral(state, "Heartbeat");
    lua_setfield(state, -2, "Name");
    PushRuntimeClosure(state, runtime, HeartbeatConnect, "Heartbeat.Connect");
    lua_setfield(state, -2, "Connect");
    lua_setfield(state, -2, "Heartbeat");
    runtime->runServiceRef = lua_ref(state, -1);
}

int GetService(lua_State* state) {
    Runtime* runtime = ClosureRuntime(state);
    const char* serviceName = luaL_checkstring(state, 2);
    if (std::string_view(serviceName) == "Workspace") {
        PushWorkspace(state, runtime);
        return 1;
    }
    if (runtime && runtime->heartbeatEnabled &&
        std::string_view(serviceName) == "RunService") {
        PushRunService(state, runtime);
        return 1;
    }
    if (runtime) {
        const auto scriptService = runtime->scriptFolderRefs.find(serviceName);
        if (scriptService != runtime->scriptFolderRefs.end()) {
            lua_getref(state, scriptService->second);
            return 1;
        }
    }

    lua_newtable(state);
    lua_pushstring(state, serviceName);
    lua_setfield(state, -2, "Name");
    if (std::string_view(serviceName) == "RemoteEvent") {
        PushRuntimeClosure(state, runtime, CreateRemoteEvent, "RemoteEvent.new");
        lua_setfield(state, -2, "new");
    }
    return 1;
}

void RestoreScriptGlobal(lua_State* state, int previousScriptRef) {
    lua_setreadonly(state, LUA_GLOBALSINDEX, false);
    lua_getref(state, previousScriptRef);
    lua_setglobal(state, "script");
    lua_setreadonly(state, LUA_GLOBALSINDEX, true);
    lua_unref(state, previousScriptRef);
}

void SetScriptGlobal(lua_State* state, int scriptRef) {
    lua_setreadonly(state, LUA_GLOBALSINDEX, false);
    lua_getref(state, scriptRef);
    lua_setglobal(state, "script");
    lua_setreadonly(state, LUA_GLOBALSINDEX, true);
}

void ClearScriptGlobal(lua_State* state) {
    lua_setreadonly(state, LUA_GLOBALSINDEX, false);
    lua_pushnil(state);
    lua_setglobal(state, "script");
    lua_setreadonly(state, LUA_GLOBALSINDEX, true);
}

int RequireModule(lua_State* state) {
    Runtime* runtime = ClosureRuntime(state);
    luaL_checktype(state, 1, LUA_TTABLE);
    if (!runtime) {
        luaL_error(state, "require is unavailable outside a runtime session");
        return 0;
    }

    const void* instance = lua_topointer(state, 1);
    const auto found = runtime->moduleIndicesByInstance.find(instance);
    if (found == runtime->moduleIndicesByInstance.end()) {
        luaL_error(state, "require expects a ModuleScript instance");
        return 0;
    }

    ModuleScriptRuntime& module = runtime->modules[found->second];
    if (module.state == ModuleScriptRuntime::State::Loading) {
        luaL_error(state, "cyclic ModuleScript dependency: %s", module.script.name.c_str());
        return 0;
    }
    if (module.state == ModuleScriptRuntime::State::Loaded) {
        lua_getref(state, module.resultRef);
        return 1;
    }
    if (module.script.source.size() > kMaximumScriptBytes) {
        luaL_error(state, "ModuleScript '%s' exceeds the 1 MiB source limit",
            module.script.name.c_str());
        return 0;
    }

    module.state = ModuleScriptRuntime::State::Loading;
    const int base = lua_gettop(state);
    lua_getglobal(state, "script");
    const int previousScriptRef = lua_ref(state, -1);
    lua_pop(state, 1);
    SetScriptGlobal(state, module.instanceRef);

    lua_CompileOptions options{};
    options.optimizationLevel = 1;
    options.debugLevel = 1;
    size_t bytecodeSize = 0;
    char* bytecode = CompileScriptSource(module.script, options, &bytecodeSize);
    if (!bytecode) {
        RestoreScriptGlobal(state, previousScriptRef);
        module.state = ModuleScriptRuntime::State::Unloaded;
        lua_settop(state, base);
        luaL_error(state, "Luau compiler could not allocate ModuleScript bytecode");
        return 0;
    }

    int status = luau_load(
        state, module.script.name.c_str(), bytecode, bytecodeSize, 0);
    std::free(bytecode);
    if (status == 0) status = lua_pcall(state, 0, LUA_MULTRET, 0);
    RestoreScriptGlobal(state, previousScriptRef);
    if (status != 0) {
        const char* error = lua_tostring(state, -1);
        module.state = ModuleScriptRuntime::State::Unloaded;
        lua_pushfstring(
            state, "ModuleScript '%s' failed: %s",
            module.script.name.c_str(), error ? error : "unknown ModuleScript error");
        lua_replace(state, base + 1);
        lua_error(state);
        return 0;
    }

    if (lua_gettop(state) != base + 1) {
        module.state = ModuleScriptRuntime::State::Unloaded;
        lua_settop(state, base);
        luaL_error(
            state, "ModuleScript '%s' must return exactly one value",
            module.script.name.c_str());
        return 0;
    }

    module.resultRef = lua_ref(state, -1);
    module.state = ModuleScriptRuntime::State::Loaded;
    lua_settop(state, base);
    lua_getref(state, module.resultRef);
    return 1;
}

void InitializeEnvironment(lua_State* state, Runtime& runtime) {
    lua_callbacks(state)->userdata = &runtime;
    lua_callbacks(state)->interrupt = Interrupt;
    luaL_openlibs(state);
    for (const char* global : {
             "os", "io", "debug", "package", "dofile", "loadfile",
             "load", "loadstring", "getfenv", "setfenv" }) {
        lua_pushnil(state);
        lua_setglobal(state, global);
    }
    PushRuntimeClosure(state, &runtime, RequireModule, "require");
    lua_setglobal(state, "require");
    if (runtime.heartbeatEnabled) {
        lua_pushnil(state);
        lua_setglobal(state, "coroutine");
    }

    PushRuntimeClosure(state, &runtime, Log, "print");
    lua_setglobal(state, "print");
    PushRuntimeClosure(state, &runtime, Log, "warn");
    lua_setglobal(state, "warn");
    lua_newtable(state);
    PushRuntimeClosure(state, &runtime, GetService, "game.GetService");
    lua_setfield(state, -2, "GetService");
    PushWorkspace(state, &runtime);
    lua_setglobal(state, "workspace");
    lua_setglobal(state, "game");

    lua_newtable(state);
    PushRuntimeClosure(state, &runtime, InstanceNew, "Instance.new");
    lua_setfield(state, -2, "new");
    lua_setglobal(state, "Instance");
    lua_newtable(state);
    PushRuntimeClosure(state, &runtime, Vector3New, "Vector3.new");
    lua_setfield(state, -2, "new");
    PushVector3(state, 0.0, 0.0, 0.0);
    lua_setfield(state, -2, "zero");
    PushVector3(state, 1.0, 1.0, 1.0);
    lua_setfield(state, -2, "one");
    lua_setglobal(state, "Vector3");
    lua_newtable(state);
    PushRuntimeClosure(state, &runtime, Color3New, "Color3.new");
    lua_setfield(state, -2, "new");
    PushRuntimeClosure(state, &runtime, Color3FromRGB, "Color3.fromRGB");
    lua_setfield(state, -2, "fromRGB");
    lua_setglobal(state, "Color3");
    luaL_sandbox(state);
}

std::string LuaError(lua_State* state) {
    size_t length = 0;
    const char* message = lua_tolstring(state, -1, &length);
    return message ? std::string(message, length) : "Unknown Luau error";
}

void AppendError(gblua::Result& result, const std::string& scriptName, const std::string& error) {
    result.errors.push_back(scriptName + ": " + error);
}

bool IsValidScriptPath(std::string_view path) {
    if (path.size() > 1024) return false;
    if (path.empty()) return true;
    size_t start = 0;
    while (start < path.size()) {
        const size_t end = path.find('/', start);
        const std::string_view segment = path.substr(
            start, end == std::string_view::npos ? path.size() - start : end - start);
        if (segment.empty() || segment == "." || segment == ".." || segment.size() > 128) {
            return false;
        }
        if (end == std::string_view::npos) return true;
        start = end + 1;
    }
    return false;
}

char* CompileScriptSource(
    const gblua::Script& script,
    lua_CompileOptions& options,
    size_t* bytecodeSize) {
    std::string source = "local script = script\n";
    source += script.source;
    return luau_compile(source.data(), source.size(), &options, bytecodeSize);
}

int CreateScriptNode(
    lua_State* state,
    Runtime& runtime,
    std::string_view name,
    std::string_view className,
    int parentRef) {
    lua_newtable(state);
    const int nodeIndex = lua_gettop(state);
    lua_pushlstring(state, name.data(), name.size());
    lua_setfield(state, nodeIndex, "Name");
    lua_pushlstring(state, className.data(), className.size());
    lua_setfield(state, nodeIndex, "ClassName");
    PushRuntimeClosure(state, &runtime, FindFirstChild, "Instance.FindFirstChild");
    lua_setfield(state, nodeIndex, "FindFirstChild");
    lua_getref(state, parentRef);
    lua_setfield(state, nodeIndex, "Parent");
    const int nodeRef = lua_ref(state, nodeIndex);
    lua_pop(state, 1);
    return nodeRef;
}

void AddNodeToParent(
    lua_State* state,
    int parentRef,
    std::string_view name,
    int nodeRef) {
    lua_getref(state, parentRef);
    lua_pushlstring(state, name.data(), name.size());
    lua_getref(state, nodeRef);
    lua_rawset(state, -3);
    lua_pop(state, 1);
}

void BuildScriptInstances(
    lua_State* state,
    Runtime& runtime,
    const std::vector<gblua::Script>& scripts,
    gblua::Result& result) {
    lua_newtable(state);
    lua_pushliteral(state, "Root");
    lua_setfield(state, -2, "Name");
    lua_pushliteral(state, "Folder");
    lua_setfield(state, -2, "ClassName");
    PushRuntimeClosure(state, &runtime, FindFirstChild, "Instance.FindFirstChild");
    lua_setfield(state, -2, "FindFirstChild");
    const int rootRef = lua_ref(state, -1);
    lua_pop(state, 1);
    runtime.scriptFolderRefs.emplace("", rootRef);

    std::unordered_map<std::string, bool> nodePaths;
    nodePaths.emplace("", false);
    runtime.scriptInstanceRefs.assign(scripts.size(), LUA_NOREF);
    size_t moduleCount = 0;
    for (size_t index = 0; index < scripts.size(); ++index) {
        const gblua::Script& script = scripts[index];
        if (script.name.empty() || script.name.size() > 128 ||
            script.name.find('/') != std::string::npos ||
            !IsValidScriptPath(script.path)) {
            AppendError(result, script.name, "invalid Script name or path");
            ++result.failed;
            continue;
        }

        int parentRef = rootRef;
        std::string parentPath;
        size_t start = 0;
        bool pathValid = true;
        while (start < script.path.size()) {
            const size_t end = script.path.find('/', start);
            const std::string segment = script.path.substr(
                start, end == std::string::npos ? script.path.size() - start : end - start);
            const std::string folderPath = parentPath.empty()
                ? segment
                : parentPath + "/" + segment;
            const auto existingNode = nodePaths.find(folderPath);
            if (existingNode != nodePaths.end() && existingNode->second) {
                pathValid = false;
                break;
            }

            auto folder = runtime.scriptFolderRefs.find(folderPath);
            if (folder == runtime.scriptFolderRefs.end()) {
                const int folderRef = CreateScriptNode(
                    state, runtime, segment, "Folder", parentRef);
                AddNodeToParent(state, parentRef, segment, folderRef);
                runtime.scriptFolderRefs.emplace(folderPath, folderRef);
                nodePaths[folderPath] = false;
                parentRef = folderRef;
            } else {
                parentRef = folder->second;
            }
            parentPath = folderPath;
            if (end == std::string::npos) break;
            start = end + 1;
        }

        const std::string nodePath = parentPath.empty()
            ? script.name
            : parentPath + "/" + script.name;
        if (!pathValid || nodePaths.find(nodePath) != nodePaths.end()) {
            AppendError(result, script.name, "duplicate or conflicting Script path");
            ++result.failed;
            continue;
        }

        const int nodeRef = CreateScriptNode(
            state, runtime, script.name, script.type, parentRef);
        AddNodeToParent(state, parentRef, script.name, nodeRef);
        nodePaths.emplace(nodePath, true);
        runtime.scriptInstanceRefs[index] = nodeRef;
        if (script.type == "ModuleScript") {
            if (++moduleCount > kMaximumScriptCount) {
                AppendError(result, script.name, "project exceeds the 128 ModuleScript limit");
                ++result.failed;
                continue;
            }
            runtime.modules.push_back({ script, nodeRef });
            lua_getref(state, nodeRef);
            runtime.moduleIndicesByInstance.emplace(
                lua_topointer(state, -1), runtime.modules.size() - 1);
            lua_pop(state, 1);
        }
    }
    for (const auto& [path, folderRef] : runtime.scriptFolderRefs) {
        static_cast<void>(path);
        lua_getref(state, folderRef);
        lua_setreadonly(state, -1, true);
        lua_pop(state, 1);
    }
    for (int scriptRef : runtime.scriptInstanceRefs) {
        if (scriptRef == LUA_NOREF) continue;
        lua_getref(state, scriptRef);
        lua_setreadonly(state, -1, true);
        lua_pop(state, 1);
    }
}

void AppendMessages(gblua::Result& result, const Runtime& runtime) {
    const size_t remaining = kMaximumMessages - std::min(result.messages.size(), kMaximumMessages);
    const size_t count = std::min(runtime.messages.size(), remaining);
    result.messages.insert(result.messages.end(), runtime.messages.begin(), runtime.messages.begin() + count);
}

} // namespace

namespace gblua {

Result RunScripts(const std::vector<Script>& scripts, const std::vector<Entity>& entities) {
    RuntimeSession session;
    return session.Start(scripts, entities);
}

struct RuntimeSession::Impl {
    explicit Impl(const SessionOptions& requestedOptions)
        : options(requestedOptions) {
        options.maxHeartbeatCallbacks =
            std::min(options.maxHeartbeatCallbacks, kMaximumHeartbeatCallbacks);
        options.callbackInstructionBudget =
            std::clamp(options.callbackInstructionBudget, size_t(1), kMaximumCallbackInstructionBudget);
        options.callbackTimeBudgetMs =
            std::clamp(options.callbackTimeBudgetMs, 1u, kMaximumCallbackTimeBudgetMs);
    }

    ~Impl() {
        Close();
    }

    void Close() {
        if (state) {
            lua_close(state);
            state = nullptr;
        }
    }

    SessionOptions options;
    Runtime runtime;
    lua_State* state = nullptr;
    bool attemptedStart = false;
    std::vector<Entity> entities;
    std::vector<CreatedPart> parts;
    std::vector<std::optional<CreatedPart>> previousParts;
};

RuntimeSession::RuntimeSession(const SessionOptions& options)
    : impl_(std::make_unique<Impl>(options)) {
}

RuntimeSession::~RuntimeSession() = default;

RuntimeSession::RuntimeSession(RuntimeSession&& other) noexcept = default;

RuntimeSession& RuntimeSession::operator=(RuntimeSession&& other) noexcept = default;

Result RuntimeSession::Start(
    const std::vector<Script>& scripts,
    const std::vector<Entity>& entities) {
    Result result;
    if (!impl_ || impl_->attemptedStart) {
        result.failed = 1;
        result.errors.emplace_back("runtime session can only be started once");
        return result;
    }
    impl_->attemptedStart = true;
    impl_->entities = entities;
    impl_->runtime.entities = &impl_->entities;
    impl_->runtime.heartbeatEnabled = true;
    impl_->runtime.maxHeartbeatCallbacks = impl_->options.maxHeartbeatCallbacks;
    impl_->runtime.callbackInstructionBudget = impl_->options.callbackInstructionBudget;
    impl_->state = lua_newstate(Allocate, &impl_->runtime);
    if (!impl_->state) {
        result.failed = 1;
        result.errors.emplace_back("runtime session: could not allocate the Luau VM");
        return result;
    }
    InitializeEnvironment(impl_->state, impl_->runtime);
    luaL_sandboxthread(impl_->state);
    BuildScriptInstances(impl_->state, impl_->runtime, scripts, result);

    lua_CompileOptions compileOptions{};
    compileOptions.optimizationLevel = 1;
    compileOptions.debugLevel = 1;
    for (size_t scriptIndex = 0; scriptIndex < scripts.size(); ++scriptIndex) {
        const Script& script = scripts[scriptIndex];
        if (script.type == "ModuleScript" ||
            (script.type != "Script" && script.type != "LocalScript")) {
            ++result.skipped;
            continue;
        }
        if (impl_->runtime.scriptInstanceRefs[scriptIndex] == LUA_NOREF) continue;
        if (result.executed + result.failed >= kMaximumScriptCount) {
            AppendError(result, script.name, "project exceeds the 128 executable script limit");
            ++result.failed;
            continue;
        }
        if (script.source.size() > kMaximumScriptBytes) {
            AppendError(result, script.name, "script exceeds the 1 MiB source limit");
            ++result.failed;
            continue;
        }

        size_t bytecodeSize = 0;
        char* bytecode = CompileScriptSource(script, compileOptions, &bytecodeSize);
        if (!bytecode) {
            AppendError(result, script.name, "Luau compiler could not allocate bytecode");
            ++result.failed;
            continue;
        }

        impl_->runtime.timedOut = false;
        impl_->runtime.deadline = std::chrono::steady_clock::now() + kMaximumExecutionTime;
        int status = luau_load(
            impl_->state, script.name.c_str(), bytecode, bytecodeSize, 0);
        std::free(bytecode);
        SetScriptGlobal(impl_->state, impl_->runtime.scriptInstanceRefs[scriptIndex]);
        if (status == 0) status = lua_pcall(impl_->state, 0, 0, 0);
        ClearScriptGlobal(impl_->state);
        if (status != 0) {
            std::string error = LuaError(impl_->state);
            if (impl_->runtime.timedOut) error = "script exceeded the 500 ms execution limit";
            AppendError(result, script.name, error);
            ++result.failed;
            lua_settop(impl_->state, 0);
            continue;
        }

        ++result.executed;
        lua_settop(impl_->state, 0);
    }

    std::vector<std::optional<CreatedPart>> initialSnapshot =
        SnapshotCreatedParts(impl_->state, impl_->runtime);
    std::vector<PartChange> initialChanges;
    AppendPartChanges(initialSnapshot, impl_->previousParts, initialChanges, impl_->parts);
    for (size_t index = 0; index < initialSnapshot.size(); ++index) {
        if (initialSnapshot[index]) result.createdPartIds.push_back(index + 1);
    }
    result.createdParts = impl_->parts;
    AppendMessages(result, impl_->runtime);
    impl_->runtime.messages.clear();
    return result;
}

StepResult RuntimeSession::Step(double dt) {
    StepResult result;
    if (!impl_ || !impl_->state) {
        result.errors.emplace_back("runtime session is not running");
        return result;
    }
    if (!std::isfinite(dt) || dt < 0.0) {
        result.errors.emplace_back("Heartbeat dt must be a finite non-negative number");
        return result;
    }

    Runtime& runtime = impl_->runtime;
    lua_State* state = impl_->state;
    const size_t callbacksThisStep = runtime.heartbeatCallbacks.size();
    std::vector<uint32_t> generationsThisStep;
    generationsThisStep.reserve(callbacksThisStep);
    for (size_t index = 0; index < callbacksThisStep; ++index) {
        generationsThisStep.push_back(runtime.heartbeatCallbacks[index].generation);
    }
    for (size_t index = 0; index < callbacksThisStep; ++index) {
        const HeartbeatCallback& callback = runtime.heartbeatCallbacks[index];
        const int functionRef = callback.functionRef;
        if (!callback.connected || functionRef == LUA_NOREF ||
            callback.generation != generationsThisStep[index]) continue;

        runtime.callbackActive = true;
        runtime.callbackInstructionChecks = 0;
        runtime.instructionBudgetExceeded = false;
        runtime.timedOut = false;
        runtime.deadline = std::chrono::steady_clock::now() +
            std::chrono::milliseconds(impl_->options.callbackTimeBudgetMs);
        lua_getref(state, functionRef);
        lua_pushnumber(state, dt);
        const int status = lua_pcall(state, 1, 0, 0);
        runtime.callbackActive = false;
        if (status != 0) {
            std::string error = LuaError(state);
            if (runtime.instructionBudgetExceeded) {
                error = "Heartbeat callback exceeded its instruction budget";
            } else if (runtime.timedOut) {
                error = "Heartbeat callback exceeded its time budget";
            }
            result.errors.push_back(
                "Heartbeat callback #" + std::to_string(index + 1) + ": " + error);
            ++result.callbacksFailed;
            HeartbeatCallback& failedCallback = runtime.heartbeatCallbacks[index];
            if (failedCallback.connected &&
                failedCallback.generation == generationsThisStep[index]) {
                failedCallback.connected = false;
                if (failedCallback.functionRef != LUA_NOREF) {
                    lua_unref(state, failedCallback.functionRef);
                    failedCallback.functionRef = LUA_NOREF;
                }
                runtime.freeHeartbeatSlots.push_back(static_cast<uint32_t>(index));
                --runtime.activeHeartbeatCallbacks;
            } else if (failedCallback.functionRef == functionRef) {
                lua_unref(state, failedCallback.functionRef);
                failedCallback.functionRef = LUA_NOREF;
            }
            lua_pop(state, 1);
        } else {
            ++result.callbacksRun;
        }
    }

    const size_t messageCount = std::min(runtime.messages.size(), kMaximumMessages);
    result.messages.insert(
        result.messages.end(), runtime.messages.begin(), runtime.messages.begin() + messageCount);
    runtime.messages.clear();
    const std::vector<std::optional<CreatedPart>> snapshot =
        SnapshotCreatedParts(state, runtime);
    AppendPartChanges(snapshot, impl_->previousParts, result.partChanges, impl_->parts);
    result.createdParts = impl_->parts;
    return result;
}

void RuntimeSession::Stop() {
    if (impl_) impl_->Close();
}

bool RuntimeSession::IsStarted() const {
    return impl_ && impl_->state;
}

} // namespace gblua
