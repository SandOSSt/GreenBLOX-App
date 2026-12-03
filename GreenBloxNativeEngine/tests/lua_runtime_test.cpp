#include "../lua_runtime.h"

#include <cassert>
#include <cmath>
#include <iostream>
#include <string>
#include <utility>
#include <vector>

int main() {
    const std::vector<gblua::Entity> entities = {
        { "Oak Tree", "Part" }
    };
    const gblua::Result result = gblua::RunScripts(
        {
            {
                "startup.lua",
                "Script",
                "local workspace = game:GetService('Workspace')\n"
                "local tree = workspace:FindFirstChild('Oak Tree')\n"
                "assert(tree and tree.Name == 'Oak Tree')\n"
                "assert(workspace:FindFirstChild('Oak Tree') ~= nil)\n"
                "assert(workspace:FindFirstChild('Missing') == nil)\n"
                "assert(os == nil and io == nil and package == nil and type(require) == 'function')\n"
                "assert(dofile == nil and loadfile == nil)\n"
                "local vector = Vector3.new(3, 0, 4)\n"
                "assert(vector.Magnitude == 5 and math.abs(vector.Unit.X - 0.6) < 0.001)\n"
                "local sum = vector + Vector3.new(1, 2, 3)\n"
                "assert(sum.X == 4 and sum.Y == 2 and sum.Z == 7)\n"
                "assert((vector * 2).Z == 8 and (2 * vector).X == 6)\n"
                "assert((vector / 2).X == 1.5)\n"
                "assert(vector:Dot(Vector3.new(1, 0, 0)) == 3)\n"
                "assert(vector:Cross(Vector3.new(0, 1, 0)).Z == 3)\n"
                "assert(vector:Lerp(Vector3.zero, 0.5).Z == 2)\n"
                "assert(Vector3.one.Magnitude > 1.7)\n"
                "local globalWriteOk = pcall(function() unexpectedGlobal = true end)\n"
                "assert(not globalWriteOk)\n"
                "assert(script.Name == 'startup.lua' and script.Parent.ClassName == 'Folder')\n"
                "assert(game:GetService('ServerScriptService').Module == script.Parent.Module)\n"
                "local moduleTreeWriteOk = pcall(function() script.Parent.Module = nil end)\n"
                "assert(not moduleTreeWriteOk)\n"
                "local module = require(script.Parent.Module)\n"
                "assert(module.answer == 42 and module.scriptName() == 'Module')\n"
                "assert(require(script.Parent:FindFirstChild('Module')) == module)\n"
                "local platform = Instance.new('Part')\n"
                "platform.Name = 'Script Platform'\n"
                "platform.Position = Vector3.new(10, 2, 3)\n"
                "platform.Size = Vector3.new(6, 1, 6)\n"
                "platform.RotationY = 30\n"
                "platform.Color = Color3.fromRGB(255, 0, 0)\n"
                "platform.Parent = workspace\n"
                "assert(workspace:FindFirstChild('Script Platform') == platform)\n"
                "print('found', tree.ClassName)\n"
                "local event = game:GetService('RemoteEvent').new('Score')\n"
                "event:FireAllClients('Blue', 10)\n",
                "ServerScriptService"
            },
            {
                "Module",
                "ModuleScript",
                "print('module loaded')\n"
                "assert(script.Name == 'Module' and script.ClassName == 'ModuleScript')\n"
                "return { answer = 42, scriptName = function() return script.Name end }\n",
                "ServerScriptService"
            },
            {
                "second.lua",
                "Script",
                "local module = require(script.Parent.Module)\n"
                "assert(module.answer == 42 and module.scriptName() == 'Module')\n",
                "ServerScriptService"
            },
            { "invalid.lua", "Script", "this is not valid Luau !" },
            { "timeout.lua", "Script", "while true do end" }
        },
        entities);

    if (result.executed != 2) {
        for (const std::string& error : result.errors) std::cerr << error << '\n';
    }
    assert(result.executed == 2);
    assert(result.failed == 2);
    assert(result.skipped == 1);
    assert(result.messages.size() == 3);
    assert(result.messages[0] == "module loaded");
    assert(result.messages[1] == "found\tPart");
    assert(result.messages[2].find("RemoteEvent") != std::string::npos);
    assert(result.errors.size() == 2);
    assert(result.errors[0].find("invalid.lua") != std::string::npos);
    assert(result.errors[1].find("execution limit") != std::string::npos);
    assert(result.createdParts.size() == 1);
    assert(result.createdParts[0].name == "Script Platform");
    assert(result.createdParts[0].position[0] == 10.0f);
    assert(result.createdParts[0].position[1] == 2.0f);
    assert(result.createdParts[0].size[0] == 6.0f);
    assert(result.createdParts[0].rotationY == 30.0f);
    assert(result.createdParts[0].color[0] == 1.0f);

    const gblua::Result cyclicModules = gblua::RunScripts(
        {
            { "Loader", "Script", "require(script.Parent.A)\n", "Shared" },
            { "A", "ModuleScript", "require(script.Parent.B)\nreturn {}\n", "Shared" },
            { "B", "ModuleScript", "require(script.Parent.A)\nreturn {}\n", "Shared" }
        },
        {});
    assert(cyclicModules.executed == 0);
    assert(cyclicModules.failed == 1);
    assert(cyclicModules.skipped == 2);
    assert(cyclicModules.errors.size() == 1);
    assert(cyclicModules.errors[0].find("cyclic ModuleScript dependency") != std::string::npos);

    const gblua::Result invalidModuleReturn = gblua::RunScripts(
        {
            { "Loader", "Script", "require(script.Parent.Bad)\n", "Shared" },
            { "Bad", "ModuleScript", "return 1, 2\n", "Shared" }
        },
        {});
    assert(invalidModuleReturn.failed == 1);
    assert(invalidModuleReturn.errors.size() == 1);
    assert(invalidModuleReturn.errors[0].find("must return exactly one value") != std::string::npos);

    const gblua::Result timedModule = gblua::RunScripts(
        {
            { "Loader", "Script", "require(script.Parent.Loop)\n", "Shared" },
            { "Loop", "ModuleScript", "while true do end\n", "Shared" }
        },
        {});
    assert(timedModule.failed == 1);
    assert(timedModule.errors.size() == 1);
    assert(timedModule.errors[0].find("execution limit") != std::string::npos);

    std::vector<gblua::Script> noisyScripts;
    for (size_t scriptIndex = 0; scriptIndex < 2; ++scriptIndex) {
        std::string source;
        for (size_t messageIndex = 0; messageIndex < 150; ++messageIndex) {
            source += "print('bounded')\n";
        }
        noisyScripts.push_back({
            "noisy-" + std::to_string(scriptIndex) + ".lua",
            "Script",
            std::move(source)
        });
    }
    const gblua::Result boundedLogs = gblua::RunScripts(noisyScripts, {});
    assert(boundedLogs.executed == 2);
    assert(boundedLogs.messages.size() == 256);

    gblua::RuntimeSession session;
    const gblua::Result sessionStart = session.Start(
        {{
            "heartbeat.lua",
            "LocalScript",
            "local total = 0\n"
            "assert(coroutine == nil)\n"
            "local part = Instance.new('Part')\n"
            "part.Name = 'Heartbeat Part'\n"
            "part.Parent = workspace\n"
            "game:GetService('RunService').Heartbeat:Connect(function(dt)\n"
            "  total = total + dt\n"
            "  part.Position = Vector3.new(total, total * 2, 0)\n"
            "  part.RotationY = total * 90\n"
            "  if total > 0.5 then part.Parent = nil end\n"
            "end)\n"
        }},
        {});
    assert(session.IsStarted());
    assert(sessionStart.executed == 1);
    assert(sessionStart.createdParts.size() == 1);
    assert(sessionStart.createdPartIds.size() == 1 && sessionStart.createdPartIds[0] == 1);
    assert(sessionStart.createdParts[0].name == "Heartbeat Part");
    const gblua::StepResult firstFrame = session.Step(0.1);
    assert(firstFrame.callbacksRun == 1);
    assert(firstFrame.callbacksFailed == 0);
    assert(firstFrame.errors.empty());
    assert(firstFrame.createdParts.size() == 1);
    assert(firstFrame.partChanges.size() == 1);
    assert(firstFrame.partChanges[0].kind == gblua::PartChange::Kind::Updated);
    assert(std::abs(firstFrame.createdParts[0].position[0] - 0.1f) < 0.001f);
    assert(std::abs(firstFrame.createdParts[0].rotationY - 9.0f) < 0.001f);
    const gblua::StepResult secondFrame = session.Step(0.25);
    assert(secondFrame.callbacksRun == 1);
    assert(secondFrame.createdParts.size() == 1);
    assert(std::abs(secondFrame.createdParts[0].position[0] - 0.35f) < 0.001f);
    assert(std::abs(secondFrame.createdParts[0].position[1] - 0.7f) < 0.001f);
    assert(std::abs(secondFrame.createdParts[0].rotationY - 31.5f) < 0.001f);
    const gblua::StepResult thirdFrame = session.Step(0.2);
    assert(thirdFrame.callbacksRun == 1);
    assert(thirdFrame.createdParts.empty());
    assert(thirdFrame.partChanges.size() == 1);
    assert(thirdFrame.partChanges[0].kind == gblua::PartChange::Kind::Removed);
    session.Stop();
    assert(!session.IsStarted());
    assert(session.Step(0.1).errors.size() == 1);
    assert(session.Start({}, {}).failed == 1);

    gblua::RuntimeSession isolatedCallbacks;
    const gblua::Result isolatedStart = isolatedCallbacks.Start(
        {{
            "isolated.lua",
            "Script",
            "local calls = 0\n"
            "local heartbeat = game:GetService('RunService').Heartbeat\n"
            "heartbeat:Connect(function() error('callback boom') end)\n"
            "heartbeat:Connect(function(dt) calls = calls + 1; print(calls, dt) end)\n"
        }},
        {});
    assert(isolatedStart.executed == 1);
    const gblua::StepResult isolatedFirst = isolatedCallbacks.Step(0.125);
    assert(isolatedFirst.callbacksRun == 1);
    assert(isolatedFirst.callbacksFailed == 1);
    assert(isolatedFirst.errors.size() == 1);
    assert(isolatedFirst.errors[0].find("callback boom") != std::string::npos);
    assert(isolatedFirst.messages.size() == 1);
    assert(isolatedFirst.messages[0] == "1\t0.125");
    const gblua::StepResult isolatedSecond = isolatedCallbacks.Step(0.25);
    assert(isolatedSecond.callbacksRun == 1);
    assert(isolatedSecond.callbacksFailed == 0);
    assert(isolatedSecond.messages.size() == 1);
    assert(isolatedSecond.messages[0] == "2\t0.25");

    gblua::SessionOptions boundedOptions;
    boundedOptions.callbackInstructionBudget = 8;
    boundedOptions.callbackTimeBudgetMs = 50;
    gblua::RuntimeSession boundedCallbacks(boundedOptions);
    const gblua::Result boundedStart = boundedCallbacks.Start(
        {{
            "budget.lua",
            "Script",
            "local heartbeat = game:GetService('RunService').Heartbeat\n"
            "heartbeat:Connect(function() while true do end end)\n"
            "heartbeat:Connect(function() print('still running') end)\n"
        }},
        {});
    assert(boundedStart.executed == 1);
    const gblua::StepResult budgetFirst = boundedCallbacks.Step(1.0 / 60.0);
    assert(budgetFirst.callbacksFailed == 1);
    assert(budgetFirst.callbacksRun == 1);
    assert(budgetFirst.errors.size() == 1);
    assert(budgetFirst.errors[0].find("instruction budget") != std::string::npos);
    assert(budgetFirst.messages.size() == 1);
    const gblua::StepResult budgetSecond = boundedCallbacks.Step(1.0 / 60.0);
    assert(budgetSecond.callbacksFailed == 0);
    assert(budgetSecond.callbacksRun == 1);

    gblua::SessionOptions timeOptions;
    timeOptions.callbackInstructionBudget = 1000000;
    timeOptions.callbackTimeBudgetMs = 1;
    gblua::RuntimeSession timedCallbacks(timeOptions);
    const gblua::Result timedStart = timedCallbacks.Start(
        {{
            "time-budget.lua",
            "Script",
            "local heartbeat = game:GetService('RunService').Heartbeat\n"
            "heartbeat:Connect(function() while true do end end)\n"
            "heartbeat:Connect(function() print('after timeout') end)\n"
        }},
        {});
    assert(timedStart.executed == 1);
    const gblua::StepResult timedFrame = timedCallbacks.Step(0.01);
    assert(timedFrame.callbacksFailed == 1);
    assert(timedFrame.callbacksRun == 1);
    assert(timedFrame.errors.size() == 1);
    assert(timedFrame.errors[0].find("time budget") != std::string::npos);
    assert(timedFrame.messages.size() == 1);

    gblua::SessionOptions callbackLimitOptions;
    callbackLimitOptions.maxHeartbeatCallbacks = 1;
    gblua::RuntimeSession callbackLimit(callbackLimitOptions);
    const gblua::Result callbackLimitStart = callbackLimit.Start(
        {{
            "callback-limit.lua",
            "Script",
            "local heartbeat = game:GetService('RunService').Heartbeat\n"
            "for index = 1, 100 do\n"
            "  local connection = heartbeat:Connect(function() end)\n"
            "  connection:Disconnect()\n"
            "  connection:Disconnect()\n"
            "end\n"
            "local stale = heartbeat:Connect(function() print('stale') end)\n"
            "stale:Disconnect()\n"
            "heartbeat:Connect(function() print('active') end)\n"
            "stale:Disconnect()\n"
            "heartbeat:Connect(function() end)\n"
        }},
        {});
    assert(callbackLimitStart.failed == 1);
    const gblua::StepResult callbackLimitStep = callbackLimit.Step(0.01);
    assert(callbackLimitStep.callbacksRun == 1);
    assert(callbackLimitStep.messages.size() == 1);
    assert(callbackLimitStep.messages[0] == "active");

    gblua::RuntimeSession destroyedInstances;
    const gblua::Result destroyStart = destroyedInstances.Start(
        {{
            "destroy-instance.lua",
            "Script",
            "local workspace = game:GetService('Workspace')\n"
            "local parent = Instance.new('Part')\n"
            "parent.Name = 'Destroy Parent'\n"
            "parent.Parent = workspace\n"
            "local child = Instance.new('Part')\n"
            "child.Name = 'Destroy Child'\n"
            "child.Parent = parent\n"
            "assert(workspace:FindFirstChild('Destroy Child') == nil)\n"
            "game:GetService('RunService').Heartbeat:Connect(function()\n"
            "  parent:Destroy()\n"
            "  parent:Destroy()\n"
            "  assert(parent.Parent == nil and child.Parent == nil)\n"
            "  assert(workspace:FindFirstChild('Destroy Parent') == nil)\n"
            "  assert(workspace:FindFirstChild('Destroy Child') == nil)\n"
            "  local ok, err = pcall(function() child.Position = Vector3.new(1, 2, 3) end)\n"
            "  print(ok, err)\n"
            "end)\n"
        }},
        {});
    assert(destroyStart.failed == 0);
    assert(destroyStart.createdParts.size() == 1);
    assert(destroyStart.createdPartIds.size() == 1 && destroyStart.createdPartIds[0] == 1);
    const gblua::StepResult destroyStep = destroyedInstances.Step(1.0 / 60.0);
    if (destroyStep.callbacksFailed != 0) {
        for (const std::string& error : destroyStep.errors) std::cerr << error << '\n';
    }
    assert(destroyStep.callbacksFailed == 0);
    assert(destroyStep.partChanges.size() == 1);
    assert(destroyStep.partChanges[0].kind == gblua::PartChange::Kind::Removed);
    assert(destroyStep.partChanges[0].id == 1);
    assert(destroyStep.messages.size() == 1);
    assert(destroyStep.messages[0].find("false") != std::string::npos);
    assert(destroyStep.messages[0].find("Attempt to modify a destroyed Instance") != std::string::npos);

    std::cout << "Luau runtime tests passed.\n";
    return 0;
}
