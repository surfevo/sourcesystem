#pragma once

#include "core/config_types.h"
#include "core/jsonc.h"

#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace sourcesystem
{

struct NamedFileContent
{
    std::string fileName;
    std::string content;
};

struct ValidationIssue
{
    bool isError = false;
    std::string source;
    std::string message;
};

class ConfigManager
{
public:
    static bool LoadFromFiles(
        std::string_view configText,
        const std::vector<NamedFileContent>& mapFiles,
        const std::vector<NamedFileContent>& presetFiles,
        PluginConfig& outConfig,
        std::string& outError);

    static std::vector<ValidationIssue> ValidateConfig(const PluginConfig& config);

    static std::vector<std::string> SimulateForMap(
        const PluginConfig& config,
        std::string_view mapName,
        std::string_view workshopId,
        std::string_view weaponFilter,
        bool isWarmup,
        std::string_view runtimePresetOverride);

    static std::string FormatWeaponRuleSummary(const WeaponRule& rule, std::string_view currentMap);

    static JsonValue SerializeResolvedMapOverride(const ResolvedMapConfig& resolved);

    // Disk helpers (pure std::filesystem, no engine dependency)
    bool LoadFromDirectory(const std::string& configDir, std::string& outError);
    bool SaveCurrentMapOverride(const std::string& configDir, const std::string& mapName, const ResolvedMapConfig& resolved, std::string& outSavedPath) const;

    // Translations & CS2 color formatting
    void LoadTranslationsFromFiles(const std::vector<NamedFileContent>& translationFiles);
    void LoadTranslationsFromDirectory(const std::string& configDir);
    std::string Translate(std::string_view langCode, std::string_view key, const std::vector<std::string>& args = {}) const;

    static std::string FormatChatColors(std::string_view raw);
    static std::string StripColorTags(std::string_view raw);

    const PluginConfig& Config() const { return m_config; }
    PluginConfig& ConfigMut() { return m_config; }
    const std::string& ActiveConfigPath() const { return m_activeConfigPath; }
    const std::string& MapsDirectory() const { return m_mapsDir; }
    const std::string& PresetsDirectory() const { return m_presetsDir; }

private:
    PluginConfig m_config;
    std::string m_activeConfigPath;
    std::string m_mapsDir;
    std::string m_presetsDir;
    // lang -> (key -> template)
    std::map<std::string, std::map<std::string, std::string>> m_translations;
};

} // namespace sourcesystem
