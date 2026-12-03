#pragma once

#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <optional>
#include <string>

namespace gbsettings {

struct NativeUserSettings {
    bool shadowsEnabled = true;
    bool showFps = false;
    float sensitivity = 0.0018f;
};

struct NativeLaunchOverrides {
    std::optional<bool> shadowsEnabled;
    std::optional<bool> showFps;
    std::optional<float> sensitivity;
};

inline bool IsValid(const NativeUserSettings& settings) {
    return std::isfinite(settings.sensitivity) &&
        settings.sensitivity >= 0.0006f &&
        settings.sensitivity <= 0.0042f;
}

inline bool ApplyLaunchOverrides(
      NativeUserSettings& settings,
      const NativeLaunchOverrides& overrides,
      std::string& error) {
    NativeUserSettings updated = settings;
    if (overrides.shadowsEnabled) updated.shadowsEnabled = *overrides.shadowsEnabled;
    if (overrides.showFps) updated.showFps = *overrides.showFps;
    if (overrides.sensitivity) updated.sensitivity = *overrides.sensitivity;
    if (!IsValid(updated)) {
      error = "Native Engine launch settings contain an invalid camera sensitivity.";
      return false;
    }
    settings = updated;
    error.clear();
    return true;
}

inline bool Load(
    const std::filesystem::path& path,
    NativeUserSettings& settings,
    std::string& error) {
    std::ifstream input(path);
    if (!input) {
        std::error_code filesystemError;
        const bool exists = std::filesystem::exists(path, filesystemError);
        if (!exists && !filesystemError) return false;
        error = "Could not read the Native Engine settings file.";
        return false;
    }

    std::string signature;
    unsigned int version = 0;
    int shadows = -1;
    int showFps = -1;
    NativeUserSettings loaded;
    std::string extra;
    if (!(input >> signature >> version >> shadows >> showFps >> loaded.sensitivity) ||
        (input >> extra) ||
        signature != "GBNATIVE_SETTINGS" || version != 1 ||
        (shadows != 0 && shadows != 1) ||
        (showFps != 0 && showFps != 1)) {
        error = "The Native Engine settings file is invalid.";
        return false;
    }
    loaded.shadowsEnabled = shadows != 0;
    loaded.showFps = showFps != 0;
    if (!IsValid(loaded)) {
        error = "The Native Engine settings contain an invalid camera sensitivity.";
        return false;
    }
    settings = loaded;
    error.clear();
    return true;
}

inline bool Save(
    const std::filesystem::path& path,
    const NativeUserSettings& settings,
    std::string& error) {
    if (!IsValid(settings)) {
        error = "Refusing to save invalid Native Engine settings.";
        return false;
    }

    std::error_code filesystemError;
    if (!path.parent_path().empty()) {
        std::filesystem::create_directories(path.parent_path(), filesystemError);
        if (filesystemError) {
            error = "Could not create the Native Engine settings directory.";
            return false;
        }
    }
    std::ofstream output(path, std::ios::trunc);
    if (!output) {
        error = "Could not open the Native Engine settings file for writing.";
        return false;
    }
    output << "GBNATIVE_SETTINGS 1\n"
           << (settings.shadowsEnabled ? 1 : 0) << ' '
           << (settings.showFps ? 1 : 0) << ' '
           << std::setprecision(9) << settings.sensitivity << '\n';
    output.close();
    if (!output) {
        error = "Could not finish writing the Native Engine settings file.";
        return false;
    }
    error.clear();
    return true;
}

} // namespace gbsettings
