#include "../native_settings.h"

#include <cassert>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>

int main() {
    const auto unique = std::chrono::steady_clock::now().time_since_epoch().count();
    const std::filesystem::path path =
        std::filesystem::temp_directory_path() /
        ("GreenBloxNativeSettings-" + std::to_string(unique) + ".cfg");
    std::string error;

    gbsettings::NativeUserSettings original;
    original.shadowsEnabled = false;
    original.showFps = true;
    original.sensitivity = 0.0034f;
    assert(gbsettings::Save(path, original, error));

    gbsettings::NativeUserSettings loaded;
    assert(gbsettings::Load(path, loaded, error));
    assert(!loaded.shadowsEnabled && loaded.showFps);
    assert(std::abs(loaded.sensitivity - original.sensitivity) < 1e-6f);

    gbsettings::NativeLaunchOverrides overrides;
    overrides.shadowsEnabled = true;
    overrides.showFps = false;
    overrides.sensitivity = 0.0022f;
    assert(gbsettings::ApplyLaunchOverrides(loaded, overrides, error));
    assert(loaded.shadowsEnabled && !loaded.showFps);
    assert(std::abs(loaded.sensitivity - 0.0022f) < 1e-6f);

    const gbsettings::NativeUserSettings beforeInvalidOverride = loaded;
    overrides.sensitivity = 0.01f;
    assert(!gbsettings::ApplyLaunchOverrides(loaded, overrides, error));
    assert(!error.empty());
    assert(loaded.shadowsEnabled == beforeInvalidOverride.shadowsEnabled);
    assert(loaded.showFps == beforeInvalidOverride.showFps);
    assert(loaded.sensitivity == beforeInvalidOverride.sensitivity);

    {
        std::ofstream invalid(path, std::ios::trunc);
        invalid << "GBNATIVE_SETTINGS 2\n1 0 0.0018\n";
    }
    assert(!gbsettings::Load(path, loaded, error));
    assert(!error.empty());

    std::error_code removeError;
    std::filesystem::remove(path, removeError);
    assert(!removeError);
    return 0;
}
