#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <winhttp.h>

#include <atomic>
#include <array>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace gbnet {

inline constexpr size_t kMaximumReplicatedBodies = 256;

struct NetworkVec3 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

struct ReplicatedBodyState {
    std::string id;
    NetworkVec3 position;
    NetworkVec3 rotation;
    NetworkVec3 velocity;
    NetworkVec3 angularVelocity;
    bool grounded = false;
    bool claim = false;
};

struct PlayerState {
    uint64_t userId = 0;
    std::string name;
    std::string avatarColor;
    std::array<std::string, 7> avatarColors;
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float face = 0.0f;
    bool grounded = false;
    int coins = 0;
    int deaths = 0;
    int stage = 0;
    bool won = false;
    std::vector<ReplicatedBodyState> dynamicBodies;
};

struct ChatMessage {
    std::string id;
    uint64_t userId = 0;
    std::string name;
    std::string avatarColor;
    std::string text;
    int64_t createdAt = 0;
};

struct LocalState {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float face = 0.0f;
    bool grounded = false;
    int coins = 0;
    int deaths = 0;
    int stage = 0;
    bool won = false;
    std::string avatarColorsJson;
    std::string equippedItemsJson;
    std::vector<ReplicatedBodyState> dynamicBodies;
};

struct Snapshot {
    bool connecting = false;
    bool connected = false;
    uint64_t userId = 0;
    std::string sessionId;
    std::string code;
    std::string error;
    std::string chatError;
    uint64_t playerUpdateSequence = 0;
    std::vector<PlayerState> players;
    std::vector<ChatMessage> messages;
};

class PendingChatQueue {
public:
    static constexpr size_t kCapacity = 8;
    static constexpr size_t kMaximumMessageBytes = 500;

    bool Push(std::string text) {
        if (text.empty() || text.size() > kMaximumMessageBytes ||
            messages_.size() >= kCapacity) {
            return false;
        }
        messages_.push_back(std::move(text));
        return true;
    }

    const std::string* Front() const {
        return messages_.empty() ? nullptr : &messages_.front();
    }

    void PopFront() {
        if (!messages_.empty()) messages_.pop_front();
    }

    bool Empty() const {
        return messages_.empty();
    }

    void Clear() {
        messages_.clear();
    }

private:
    std::deque<std::string> messages_;
};

class NativeSessionClient {
public:
    NativeSessionClient() = default;
    ~NativeSessionClient();
    NativeSessionClient(const NativeSessionClient&) = delete;
    NativeSessionClient& operator=(const NativeSessionClient&) = delete;

    void Start(
        std::string apiOrigin,
        std::string authToken,
        std::string placeId,
        std::string placeTitle,
        std::string placeRevision,
        std::string joinCode);
    void Stop();
    void SetLocalState(LocalState state);
    bool SendChat(std::string text);
    Snapshot GetSnapshot() const;

private:
    struct ApiResponse {
        DWORD status = 0;
        std::string body;
    };

    ApiResponse Request(
        std::wstring_view method,
        std::wstring_view path,
        std::string_view body = {}) const;
    void Run();
    void PublishError(std::string error);
    void PublishChatError(std::string error);
    void PublishPlayers(std::vector<PlayerState> players);
    void PublishMessages(std::vector<ChatMessage> messages);

    std::string apiOrigin_;
    std::string authToken_;
    std::string placeId_;
    std::string placeTitle_;
    std::string placeRevision_;
    std::string joinCode_;
    std::atomic<bool> running_{ false };
    uint64_t playerUpdateSequence_ = 0;
    mutable std::mutex mutex_;
    std::condition_variable wake_;
    LocalState localState_;
    Snapshot snapshot_;
    PendingChatQueue pendingChat_;
    std::thread worker_;
};

} // namespace gbnet
