#pragma once

#include <QJsonObject>
#include <QString>

#include <string>
#include <vector>

#include "Types.h"

namespace sint {

struct BuiltinSoundFont {
    std::string id;
    std::string file;
    std::string displayName;
};

AppSettings defaultSettings();
QString dataDirectory();
std::vector<BuiltinSoundFont> builtinSoundFonts();
QString builtinSoundFontPath(const std::string& file);
QString libraryPath();
QString logPath();

// Ritorna i default se il file non esiste o è corrotto; error contiene il motivo.
AppSettings loadSettings(std::string* error = nullptr);
bool saveSettings(const AppSettings& settings, std::string* error = nullptr);

void normalizeSettings(AppSettings& settings);
QJsonObject settingsToJson(const AppSettings& settings);
void applySettingsJson(const QJsonObject& root, AppSettings& settings);

void logMessage(const std::string& message);

}  // namespace sint
