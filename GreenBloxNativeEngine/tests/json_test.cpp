#include "../json.h"

#include <cassert>
#include <iostream>
#include <stdexcept>

namespace {

bool Rejects(std::string_view input) {
    try {
        static_cast<void>(gbjson::Parser(input).Parse());
        return false;
    } catch (const std::runtime_error&) {
        return true;
    }
}

} // namespace

int main() {
    const gbjson::Value root = gbjson::Parser(
        R"({"sceneData":{"rootEntities":[{"name":"Block","position":{"x":-1.25,"y":2,"z":3},"active":true}]},"label":"\uD83D\uDE80"})"
    ).Parse();

    const gbjson::Value* scene = root.Find("sceneData");
    const gbjson::Value* entities = scene ? scene->Find("rootEntities") : nullptr;
    const gbjson::Value* first = entities ? entities->At(0) : nullptr;
    const gbjson::Value* position = first ? first->Find("position") : nullptr;
    const gbjson::Value* x = position ? position->Find("x") : nullptr;
    const gbjson::Value* label = root.Find("label");
    const gbjson::Value* active = first ? first->Find("active") : nullptr;

    assert(entities && entities->IsArray());
    assert(first && first->Find("name")->String() == "Block");
    assert(x && x->Number() == -1.25);
    assert(active && std::get<bool>(active->data));
    assert(label && label->String() == "\xF0\x9F\x9A\x80");

    assert(Rejects(R"({"duplicate":1,"duplicate":2})"));
    assert(Rejects(R"({"broken":)"));
    assert(Rejects(std::string(R"json({"surrogate":)json") + '\\' + "uD800\"}"));
    assert(Rejects(R"({"trailing":true} false)"));

    std::cout << "Native JSON parser tests passed.\n";
    return 0;
}
