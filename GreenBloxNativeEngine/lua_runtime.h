#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace gblua {

struct Script {
    std::string name;
    std::string type;
    std::string source;
    std::string path;
};

struct Entity {
    std::string name;
    std::string className;
};

struct CreatedPart {
    std::string name;
    float position[3]{};
    float size[3]{4.0f, 1.0f, 2.0f};
    float color[3]{0.6f, 0.65f, 0.7f};
    float rotationY = 0.0f;
};

struct Result {
    size_t executed = 0;
    size_t failed = 0;
    size_t skipped = 0;
    std::vector<std::string> messages;
    std::vector<std::string> errors;
    std::vector<CreatedPart> createdParts;
    std::vector<uint64_t> createdPartIds;
};

struct SessionOptions {
    size_t maxHeartbeatCallbacks = 64;
    size_t callbackInstructionBudget = 50000;
    unsigned int callbackTimeBudgetMs = 5;
};

struct PartChange {
    enum class Kind {
        Created,
        Updated,
        Removed
    };

    Kind kind = Kind::Created;
    uint64_t id = 0;
    CreatedPart part;
};

struct StepResult {
    size_t callbacksRun = 0;
    size_t callbacksFailed = 0;
    std::vector<std::string> messages;
    std::vector<std::string> errors;
    std::vector<CreatedPart> createdParts;
    std::vector<PartChange> partChanges;
};

class RuntimeSession {
public:
    explicit RuntimeSession(const SessionOptions& options = {});
    ~RuntimeSession();

    RuntimeSession(RuntimeSession&& other) noexcept;
    RuntimeSession& operator=(RuntimeSession&& other) noexcept;
    RuntimeSession(const RuntimeSession&) = delete;
    RuntimeSession& operator=(const RuntimeSession&) = delete;

    Result Start(const std::vector<Script>& scripts, const std::vector<Entity>& entities);
    StepResult Step(double dt);
    void Stop();
    bool IsStarted() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

Result RunScripts(const std::vector<Script>& scripts, const std::vector<Entity>& entities);

} // namespace gblua
