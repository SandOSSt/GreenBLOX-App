#define NOMINMAX
#include "native_session_client.h"

#include "json.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <unordered_set>
#include <utility>

namespace gbnet {
namespace {

class InternetHandle {
public:
    explicit InternetHandle(HINTERNET value = nullptr) : value_(value) {}
    ~InternetHandle() { if (value_) WinHttpCloseHandle(value_); }
    InternetHandle(const InternetHandle&) = delete;
    InternetHandle& operator=(const InternetHandle&) = delete;
    HINTERNET Get() const { return value_; }

private:
    HINTERNET value_ = nullptr;
};

std::wstring Utf8ToWide(std::string_view text) {
    if (text.empty()) return {};
    if (text.size() > static_cast<size_t>(std::numeric_limits<int>::max())) {
        throw std::runtime_error("Network value exceeds the Windows string limit.");
    }
    const int count = MultiByteToWideChar(
        CP_UTF8, MB_ERR_INVALID_CHARS, text.data(),
        static_cast<int>(text.size()), nullptr, 0);
    if (count <= 0) throw std::runtime_error("Network value is not valid UTF-8.");
    std::wstring result(static_cast<size_t>(count), L'\0');
    if (MultiByteToWideChar(
            CP_UTF8, MB_ERR_INVALID_CHARS, text.data(),
            static_cast<int>(text.size()), result.data(), count) != count) {
        throw std::runtime_error("Could not decode a network value.");
    }
    return result;
}

std::string JsonQuote(std::string_view value) {
    constexpr char hex[] = "0123456789abcdef";
    std::string result;
    result.reserve(value.size() + 2);
    result.push_back('"');
    for (const unsigned char character : value) {
        switch (character) {
        case '"': result += "\\\""; break;
        case '\\': result += "\\\\"; break;
        case '\b': result += "\\b"; break;
        case '\f': result += "\\f"; break;
        case '\n': result += "\\n"; break;
        case '\r': result += "\\r"; break;
        case '\t': result += "\\t"; break;
        default:
            if (character < 0x20) {
                result += "\\u00";
                result.push_back(hex[(character >> 4) & 0x0f]);
                result.push_back(hex[character & 0x0f]);
            } else {
                result.push_back(static_cast<char>(character));
            }
        }
    }
    result.push_back('"');
    return result;
}

std::string JsonNumber(double value) {
    if (!std::isfinite(value)) return "0";
    std::ostringstream output;
    output.precision(8);
    output << value;
    return output.str();
}

std::string ReadString(const gbjson::Value* value) {
    return value ? std::string(value->String()) : std::string{};
}

double ReadNumber(const gbjson::Value* value, double fallback = 0.0) {
    return value ? value->Number(fallback) : fallback;
}

bool ReadBool(const gbjson::Value* value, bool fallback = false) {
    if (!value) return fallback;
    const bool* result = std::get_if<bool>(&value->data);
    return result ? *result : fallback;
}

bool ReadVector3(
    const gbjson::Value* value,
    NetworkVec3& result,
    double maximumMagnitude) {
    if (!value || !std::get_if<gbjson::Value::Object>(&value->data)) return false;
    const auto read = [value, maximumMagnitude](const char* key, float& output) {
        const gbjson::Value* component = value->Find(key);
        const double* number = component
            ? std::get_if<double>(&component->data)
            : nullptr;
        if (!number || !std::isfinite(*number) ||
            std::abs(*number) > maximumMagnitude) {
            return false;
        }
        output = static_cast<float>(*number);
        return std::isfinite(output);
    };
    return read("x", result.x) && read("y", result.y) && read("z", result.z);
}

bool IsSafeBodyId(std::string_view id) {
    return !id.empty() && id.size() <= 128 &&
        std::all_of(id.begin(), id.end(), [](unsigned char character) {
            return (character >= 'a' && character <= 'z') ||
                (character >= 'A' && character <= 'Z') ||
                (character >= '0' && character <= '9') ||
                character == '.' || character == '_' ||
                character == ':' || character == '-';
        });
}

bool IsSafeVector(const NetworkVec3& vector, float maximumMagnitude) {
    return std::isfinite(vector.x) && std::isfinite(vector.y) &&
        std::isfinite(vector.z) && std::abs(vector.x) <= maximumMagnitude &&
        std::abs(vector.y) <= maximumMagnitude &&
        std::abs(vector.z) <= maximumMagnitude;
}

std::vector<ReplicatedBodyState> ParseReplicatedBodies(const gbjson::Value* value) {
    std::vector<ReplicatedBodyState> result;
    if (!value) return result;
    const auto* bodies = std::get_if<gbjson::Value::Array>(&value->data);
    if (!bodies || bodies->size() > kMaximumReplicatedBodies) {
        throw std::runtime_error("GreenBlox returned an invalid dynamic-body snapshot.");
    }

    std::unordered_set<std::string> seenIds;
    result.reserve(bodies->size());
    for (const gbjson::Value& source : *bodies) {
        ReplicatedBodyState body;
        body.id = ReadString(source.Find("id"));
        if (!IsSafeBodyId(body.id) ||
            !seenIds.insert(body.id).second ||
            !ReadVector3(source.Find("position"), body.position, 1000000.0) ||
            !ReadVector3(source.Find("rotation"), body.rotation, 1000.0) ||
            !ReadVector3(source.Find("velocity"), body.velocity, 10000.0) ||
            !ReadVector3(source.Find("angularVelocity"), body.angularVelocity, 10000.0)) {
            throw std::runtime_error("GreenBlox returned an invalid dynamic-body state.");
        }
        body.grounded = ReadBool(source.Find("grounded"));
        result.push_back(std::move(body));
    }
    return result;
}

uint64_t ReadId(const gbjson::Value* value) {
    const double id = ReadNumber(value, 0.0);
    if (!std::isfinite(id) || id < 0.0 ||
        id > 9007199254740991.0) {
        return 0;
    }
    return static_cast<uint64_t>(id);
}

std::string ApiError(const std::string& response, DWORD status) {
    std::string message;
    try {
        const gbjson::Value root = gbjson::Parser(response).Parse();
        message = ReadString(root.Find("error"));
    } catch (const std::exception&) {
    }
    if (message.empty()) message = "GreenBlox API returned HTTP " + std::to_string(status) + ".";
    return message;
}

std::vector<PlayerState> ParsePlayers(const gbjson::Value* value) {
    std::vector<PlayerState> result;
    if (!value || !value->IsArray()) return result;
    const auto& players = std::get<gbjson::Value::Array>(value->data);
    result.reserve(std::min<size_t>(players.size(), 32));
    for (const gbjson::Value& source : players) {
        if (result.size() == 32) break;
        PlayerState player;
        player.userId = ReadId(source.Find("userId"));
        player.name = ReadString(source.Find("name"));
        player.avatarColor = ReadString(source.Find("avatarColor"));
        if (const gbjson::Value* colors = source.Find("avatarColors")) {
            constexpr std::array<std::string_view, 7> colorKeys{
                "head", "torso", "leftArm", "rightArm", "leftLeg", "rightLeg", "shirt"
            };
            for (size_t colorIndex = 0; colorIndex < colorKeys.size(); ++colorIndex) {
                player.avatarColors[colorIndex] = ReadString(colors->Find(colorKeys[colorIndex]));
            }
        }
        if (const gbjson::Value* position = source.Find("pos")) {
            player.x = static_cast<float>(ReadNumber(position->Find("x")));
            player.y = static_cast<float>(ReadNumber(position->Find("y")));
            player.z = static_cast<float>(ReadNumber(position->Find("z")));
        }
        player.face = static_cast<float>(ReadNumber(source.Find("face")));
        player.grounded = ReadBool(source.Find("grounded"));
        player.coins = static_cast<int>(std::clamp(ReadNumber(source.Find("coins")), 0.0, 1000000.0));
        player.deaths = static_cast<int>(std::clamp(ReadNumber(source.Find("deaths")), 0.0, 1000000.0));
        player.stage = static_cast<int>(std::clamp(ReadNumber(source.Find("stage")), 0.0, 1000000.0));
        player.won = ReadBool(source.Find("won"));
        player.dynamicBodies = ParseReplicatedBodies(source.Find("dynamicBodies"));
        if (player.userId != 0 && std::isfinite(player.x) &&
            std::isfinite(player.y) && std::isfinite(player.z) &&
            std::isfinite(player.face)) {
            result.push_back(std::move(player));
        }
    }
    return result;
}

std::vector<ChatMessage> ParseMessages(const gbjson::Value* value) {
    std::vector<ChatMessage> result;
    if (!value || !value->IsArray()) return result;
    const auto& messages = std::get<gbjson::Value::Array>(value->data);
    const size_t start = messages.size() > 50 ? messages.size() - 50 : 0;
    result.reserve(messages.size() - start);
    for (size_t index = start; index < messages.size(); ++index) {
        const gbjson::Value& source = messages[index];
        ChatMessage message;
        message.id = ReadString(source.Find("id"));
        message.userId = ReadId(source.Find("userId"));
        message.name = ReadString(source.Find("name"));
        message.avatarColor = ReadString(source.Find("avatarColor"));
        message.text = ReadString(source.Find("text"));
        message.createdAt = static_cast<int64_t>(ReadNumber(source.Find("createdAt")));
        if (!message.id.empty() && message.userId != 0 && !message.text.empty()) {
            result.push_back(std::move(message));
        }
    }
    return result;
}

std::string BuildSessionPath(std::string_view path) {
    std::string result;
    result.reserve(path.size());
    for (const unsigned char character : path) {
        if ((character >= 'a' && character <= 'z') ||
            (character >= 'A' && character <= 'Z') ||
            (character >= '0' && character <= '9') ||
            character == '-' || character == '_' || character == '.' ||
            character == '~' || character == '/') {
            result.push_back(static_cast<char>(character));
        } else {
            constexpr char hex[] = "0123456789ABCDEF";
            result.push_back('%');
            result.push_back(hex[(character >> 4) & 0x0f]);
            result.push_back(hex[character & 0x0f]);
        }
    }
    return result;
}

} // namespace

NativeSessionClient::~NativeSessionClient() {
    Stop();
}

void NativeSessionClient::Start(
    std::string apiOrigin,
    std::string authToken,
    std::string placeId,
    std::string placeTitle,
    std::string placeRevision,
    std::string joinCode) {
    Stop();
    if (authToken.empty()) return;
    apiOrigin_ = std::move(apiOrigin);
    authToken_ = std::move(authToken);
    placeId_ = std::move(placeId);
    placeTitle_ = std::move(placeTitle);
    placeRevision_ = std::move(placeRevision);
    joinCode_ = std::move(joinCode);
    if (authToken_.size() > 512 ||
        !std::all_of(authToken_.begin(), authToken_.end(), [](unsigned char character) {
            return character >= 0x21 && character <= 0x7e;
        })) {
        std::lock_guard lock(mutex_);
        snapshot_ = {};
        snapshot_.error = "The account token contains invalid HTTP header characters.";
        return;
    }
    {
        std::lock_guard lock(mutex_);
        snapshot_ = {};
        snapshot_.connecting = true;
        pendingChat_.Clear();
    }
    running_.store(true);
    worker_ = std::thread(&NativeSessionClient::Run, this);
}

void NativeSessionClient::Stop() {
    running_.store(false);
    wake_.notify_all();
    if (worker_.joinable()) worker_.join();
}

void NativeSessionClient::SetLocalState(LocalState state) {
    std::lock_guard lock(mutex_);
    localState_ = std::move(state);
}

bool NativeSessionClient::SendChat(std::string text) {
    std::lock_guard lock(mutex_);
    if (!pendingChat_.Push(std::move(text))) {
        snapshot_.chatError = "Chat queue is full or the message is too long.";
        return false;
    }
    wake_.notify_all();
    return true;
}

Snapshot NativeSessionClient::GetSnapshot() const {
    std::lock_guard lock(mutex_);
    return snapshot_;
}

NativeSessionClient::ApiResponse NativeSessionClient::Request(
    std::wstring_view method,
    std::wstring_view path,
    std::string_view body) const {
    const std::wstring origin = Utf8ToWide(apiOrigin_);
    URL_COMPONENTS components{};
    components.dwStructSize = sizeof(components);
    components.dwSchemeLength = static_cast<DWORD>(-1);
    components.dwHostNameLength = static_cast<DWORD>(-1);
    components.dwUrlPathLength = static_cast<DWORD>(-1);
    if (!WinHttpCrackUrl(origin.c_str(), static_cast<DWORD>(origin.size()), 0, &components) ||
        (components.nScheme != INTERNET_SCHEME_HTTP &&
         components.nScheme != INTERNET_SCHEME_HTTPS) ||
        components.dwHostNameLength == 0) {
        throw std::runtime_error("Native multiplayer requires a valid HTTP(S) API origin.");
    }
    const std::wstring host(components.lpszHostName, components.dwHostNameLength);
    const DWORD flags = components.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0;
    InternetHandle session{ WinHttpOpen(
        L"GreenBloxNativeEngine/1.0",
        WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
        WINHTTP_NO_PROXY_NAME,
        WINHTTP_NO_PROXY_BYPASS,
        0) };
    if (!session.Get()) throw std::runtime_error("Could not initialize the native network client.");
    WinHttpSetTimeouts(session.Get(), 3000, 3000, 3000, 5000);
    InternetHandle connection{ WinHttpConnect(session.Get(), host.c_str(), components.nPort, 0) };
    if (!connection.Get()) throw std::runtime_error("Could not connect to GreenBlox.");
    InternetHandle request{ WinHttpOpenRequest(
        connection.Get(), std::wstring(method).c_str(), std::wstring(path).c_str(),
        nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags) };
    if (!request.Get()) throw std::runtime_error("Could not create a GreenBlox API request.");

    const std::wstring token = Utf8ToWide(authToken_);
    const std::wstring headers = L"Content-Type: application/json\r\nx-gbtoken: " + token + L"\r\n";
    if (body.size() > 2 * 1024 * 1024) {
        throw std::runtime_error("GreenBlox API request exceeds the native network limit.");
    }
    const void* bodyData = body.empty() ? WINHTTP_NO_REQUEST_DATA : body.data();
    const DWORD bodySize = static_cast<DWORD>(body.size());
    if (!WinHttpSendRequest(
            request.Get(), headers.c_str(), static_cast<DWORD>(headers.size()),
            const_cast<void*>(bodyData), bodySize, bodySize, 0) ||
        !WinHttpReceiveResponse(request.Get(), nullptr)) {
        throw std::runtime_error(
            "GreenBlox network request failed (WinHTTP " +
            std::to_string(GetLastError()) + ").");
    }

    ApiResponse response;
    DWORD statusSize = sizeof(response.status);
    if (!WinHttpQueryHeaders(
            request.Get(),
            WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
            WINHTTP_HEADER_NAME_BY_INDEX,
            &response.status,
            &statusSize,
            WINHTTP_NO_HEADER_INDEX)) {
        throw std::runtime_error("Could not read the GreenBlox API response status.");
    }
    for (;;) {
        DWORD available = 0;
        if (!WinHttpQueryDataAvailable(request.Get(), &available)) {
            throw std::runtime_error("Could not read the GreenBlox API response.");
        }
        if (available == 0) break;
        if (response.body.size() + available > 2 * 1024 * 1024) {
            throw std::runtime_error("GreenBlox API response exceeds the native network limit.");
        }
        const size_t previous = response.body.size();
        response.body.resize(previous + available);
        DWORD received = 0;
        if (!WinHttpReadData(
                request.Get(), response.body.data() + previous, available, &received)) {
            throw std::runtime_error("Could not read the GreenBlox API response.");
        }
        response.body.resize(previous + received);
        if (received == 0) break;
    }
    if (response.status < 200 || response.status >= 300) {
        throw std::runtime_error(ApiError(response.body, response.status));
    }
    return response;
}

void NativeSessionClient::Run() {
    std::string sessionId;
    try {
        const ApiResponse meResponse = Request(L"GET", L"/api/social");
        const gbjson::Value meRoot = gbjson::Parser(meResponse.body).Parse();
        const gbjson::Value* user = meRoot.Find("user");
        const uint64_t userId = user ? ReadId(user->Find("id")) : 0;
        if (userId == 0) throw std::runtime_error("GreenBlox returned an invalid account.");
        {
            std::lock_guard lock(mutex_);
            snapshot_.userId = userId;
        }

        std::string body;
        if (!joinCode_.empty()) {
            body = "{\"code\":" + JsonQuote(joinCode_) + "}";
        } else {
            if (placeId_.empty()) throw std::runtime_error("The game has no place ID for multiplayer.");
            body = "{\"placeId\":" + JsonQuote(placeId_) +
                ",\"placeTitle\":" + JsonQuote(placeTitle_);
            if (!placeRevision_.empty()) {
                body += ",\"placeRevision\":" + JsonQuote(placeRevision_);
            }
            body += "}";
        }
        const ApiResponse startResponse = Request(L"POST", L"/api/sessions", body);
        const gbjson::Value startRoot = gbjson::Parser(startResponse.body).Parse();
        const gbjson::Value* session = startRoot.Find("session");
        if (!session) throw std::runtime_error("GreenBlox did not return a game session.");
        const std::string sessionRevision = ReadString(session->Find("placeRevision"));
        if (!placeRevision_.empty() && !sessionRevision.empty() && sessionRevision != placeRevision_) {
            throw std::runtime_error("The host is using a different map version. Restart the session and try again.");
        }
        sessionId = ReadString(session->Find("id"));
        if (sessionId.empty()) throw std::runtime_error("GreenBlox returned an empty session ID.");
        {
            std::lock_guard lock(mutex_);
            snapshot_.sessionId = sessionId;
            snapshot_.code = ReadString(session->Find("code"));
            snapshot_.players = ParsePlayers(session->Find("players"));
            snapshot_.playerUpdateSequence = ++playerUpdateSequence_;
            snapshot_.connecting = false;
            snapshot_.connected = true;
            snapshot_.error.clear();
        }

        std::string lastColors;
        std::string lastEquipment;
        auto nextChatPoll = std::chrono::steady_clock::now();
        auto nextSyncAttempt = std::chrono::steady_clock::now();
        auto nextChatAttempt = std::chrono::steady_clock::now();
        auto syncRetryDelay = std::chrono::milliseconds(250);
        auto chatRetryDelay = std::chrono::milliseconds(250);
        while (running_.load()) {
            const auto tickStart = std::chrono::steady_clock::now();
            LocalState state;
            std::string outgoingChat;
            bool hasOutgoingChat = false;
            {
                std::lock_guard lock(mutex_);
                state = localState_;
                if (const std::string* queued = pendingChat_.Front()) {
                    outgoingChat = *queued;
                    hasOutgoingChat = true;
                }
            }
            const std::string colors = state.avatarColorsJson;
            const std::string equipment = state.equippedItemsJson;
            const bool sendColors = !colors.empty() && colors != lastColors;
            const bool sendEquipment = !equipment.empty() && equipment != lastEquipment;
            if (state.dynamicBodies.size() > kMaximumReplicatedBodies) {
                throw std::runtime_error(
                    "Native multiplayer supports syncing up to 256 dynamic objects per world.");
            }
            std::unordered_set<std::string> bodyIds;
            for (const ReplicatedBodyState& replicatedBody : state.dynamicBodies) {
                if (!IsSafeBodyId(replicatedBody.id) ||
                    !bodyIds.insert(replicatedBody.id).second ||
                    !IsSafeVector(replicatedBody.position, 1000000.0f) ||
                    !IsSafeVector(replicatedBody.rotation, 1000.0f) ||
                    !IsSafeVector(replicatedBody.velocity, 10000.0f) ||
                    !IsSafeVector(replicatedBody.angularVelocity, 10000.0f)) {
                    throw std::runtime_error("Native multiplayer received an invalid dynamic-body state.");
                }
            }
            std::string syncBody =
                "{\"sessionId\":" + JsonQuote(sessionId) +
                ",\"nativeClient\":true" +
                ",\"x\":" + JsonNumber(state.x) +
                ",\"y\":" + JsonNumber(state.y) +
                ",\"z\":" + JsonNumber(state.z) +
                ",\"face\":" + JsonNumber(state.face) +
                ",\"grounded\":" + (state.grounded ? "true" : "false") +
                ",\"coins\":" + std::to_string(std::clamp(state.coins, 0, 1000000)) +
                ",\"deaths\":" + std::to_string(std::clamp(state.deaths, 0, 1000000)) +
                ",\"stage\":" + std::to_string(std::clamp(state.stage, 0, 1000000)) +
                ",\"won\":" + (state.won ? "true" : "false");
            if (sendColors) {
                syncBody += ",\"avatarColors\":" + colors;
            }
            if (sendEquipment) {
                syncBody += ",\"equippedItems\":" + equipment +
                    ",\"equippedKey\":" + JsonQuote(std::to_string(std::hash<std::string>{}(equipment)));
            }
            syncBody += ",\"dynamicBodies\":[";
            for (size_t index = 0; index < state.dynamicBodies.size(); ++index) {
                const ReplicatedBodyState& replicatedBody = state.dynamicBodies[index];
                if (index != 0) syncBody.push_back(',');
                syncBody += "{\"id\":" + JsonQuote(replicatedBody.id) +
                    ",\"position\":{\"x\":" + JsonNumber(replicatedBody.position.x) +
                    ",\"y\":" + JsonNumber(replicatedBody.position.y) +
                    ",\"z\":" + JsonNumber(replicatedBody.position.z) +
                    "},\"rotation\":{\"x\":" + JsonNumber(replicatedBody.rotation.x) +
                    ",\"y\":" + JsonNumber(replicatedBody.rotation.y) +
                    ",\"z\":" + JsonNumber(replicatedBody.rotation.z) +
                    "},\"velocity\":{\"x\":" + JsonNumber(replicatedBody.velocity.x) +
                    ",\"y\":" + JsonNumber(replicatedBody.velocity.y) +
                    ",\"z\":" + JsonNumber(replicatedBody.velocity.z) +
                    "},\"angularVelocity\":{\"x\":" + JsonNumber(replicatedBody.angularVelocity.x) +
                    ",\"y\":" + JsonNumber(replicatedBody.angularVelocity.y) +
                    ",\"z\":" + JsonNumber(replicatedBody.angularVelocity.z) +
                    "},\"grounded\":" + (replicatedBody.grounded ? "true" : "false") +
                    ",\"claim\":" + (replicatedBody.claim ? "true" : "false") + "}";
            }
            syncBody.push_back(']');
            syncBody.push_back('}');
            if (tickStart >= nextSyncAttempt) {
                try {
                    const ApiResponse syncResponse = Request(L"POST", L"/api/sessions/sync", syncBody);
                    const gbjson::Value syncRoot = gbjson::Parser(syncResponse.body).Parse();
                    std::vector<PlayerState> players = ParsePlayers(syncRoot.Find("players"));
                    bool selfFound = false;
                    uint64_t currentUserId = 0;
                    {
                        std::lock_guard lock(mutex_);
                        currentUserId = snapshot_.userId;
                    }
                    for (const PlayerState& player : players) {
                        if (player.userId == currentUserId) {
                            selfFound = true;
                            break;
                        }
                    }
                    if (!selfFound) {
                        PublishError("The game session was closed by its host.");
                        {
                            std::lock_guard lock(mutex_);
                            snapshot_.connected = false;
                        }
                        running_.store(false);
                        break;
                    }
                    PublishPlayers(std::move(players));
                    {
                        std::lock_guard lock(mutex_);
                        snapshot_.error.clear();
                    }
                    if (sendColors) lastColors = colors;
                    if (sendEquipment) lastEquipment = equipment;
                    syncRetryDelay = std::chrono::milliseconds(250);
                    nextSyncAttempt = tickStart + std::chrono::milliseconds(50);
                } catch (const std::exception& error) {
                    PublishError(error.what());
                    nextSyncAttempt = std::chrono::steady_clock::now() + syncRetryDelay;
                    syncRetryDelay = std::min(syncRetryDelay * 2, std::chrono::milliseconds(5000));
                }
            }

            if (hasOutgoingChat && std::chrono::steady_clock::now() >= nextChatAttempt) {
                try {
                    const std::string chatBody =
                        "{\"sessionId\":" + JsonQuote(sessionId) +
                        ",\"text\":" + JsonQuote(outgoingChat) + "}";
                    Request(L"POST", L"/api/sessions/chat", chatBody);
                    {
                        std::lock_guard lock(mutex_);
                        pendingChat_.PopFront();
                        snapshot_.chatError.clear();
                    }
                    chatRetryDelay = std::chrono::milliseconds(250);
                    nextChatAttempt = std::chrono::steady_clock::now();
                } catch (const std::exception& error) {
                    PublishChatError(error.what());
                    nextChatAttempt = std::chrono::steady_clock::now() + chatRetryDelay;
                    chatRetryDelay = std::min(
                        chatRetryDelay * 2, std::chrono::milliseconds(5000));
                }
            }

            const auto now = std::chrono::steady_clock::now();
            if (now >= nextChatPoll) {
                try {
                    const std::wstring path = L"/api/sessions/chat?sessionId=" +
                        Utf8ToWide(BuildSessionPath(sessionId));
                    const ApiResponse chatResponse = Request(L"GET", path);
                    const gbjson::Value chatRoot = gbjson::Parser(chatResponse.body).Parse();
                    PublishMessages(ParseMessages(chatRoot.Find("messages")));
                } catch (const std::exception& error) {
                    PublishError(error.what());
                }
                nextChatPoll = now + std::chrono::milliseconds(2500);
            }

            const auto nextTick = tickStart + std::chrono::milliseconds(50);
            std::unique_lock lock(mutex_);
            const auto wakeAt = !pendingChat_.Empty()
                ? std::min(nextTick, nextChatAttempt)
                : nextTick;
            wake_.wait_until(lock, wakeAt, [this, nextChatAttempt] {
                return !running_.load() ||
                    (!pendingChat_.Empty() &&
                     std::chrono::steady_clock::now() >= nextChatAttempt);
            });
        }
    } catch (const std::exception& error) {
        PublishError(error.what());
    } catch (...) {
        PublishError("Native multiplayer stopped after an unknown error.");
    }

    if (!sessionId.empty()) {
        try {
            const std::wstring path = L"/api/sessions?id=" +
                Utf8ToWide(BuildSessionPath(sessionId));
            Request(L"DELETE", path);
        } catch (const std::exception& error) {
            PublishError(std::string("Could not leave the GreenBlox session: ") + error.what());
        }
    }
    running_.store(false);
}

void NativeSessionClient::PublishError(std::string error) {
    std::lock_guard lock(mutex_);
    snapshot_.connecting = false;
    snapshot_.error = std::move(error);
}

void NativeSessionClient::PublishChatError(std::string error) {
    std::lock_guard lock(mutex_);
    snapshot_.chatError = std::move(error);
}

void NativeSessionClient::PublishPlayers(std::vector<PlayerState> players) {
    std::lock_guard lock(mutex_);
    snapshot_.players = std::move(players);
    snapshot_.playerUpdateSequence = ++playerUpdateSequence_;
}

void NativeSessionClient::PublishMessages(std::vector<ChatMessage> messages) {
    std::lock_guard lock(mutex_);
    snapshot_.messages = std::move(messages);
}

} // namespace gbnet
