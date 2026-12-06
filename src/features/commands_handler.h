#pragma once

#include "features/plugin_context.h"

#include <source2mod/ISource2ModCommands.h>

#include <string>
#include <vector>

namespace sourcesystem
{

class AntiSpamHandler;
class MenuController;
class PlayerPrefsManager;

class CommandsHandler
{
public:
    void Initialize(
        IRuntimeHost* host,
        MenuController* menu,
        AntiSpamHandler* antiSpam,
        PlayerPrefsManager* prefs);
    void Shutdown();

private:
    void ReplyFormatted(const Source2ModCommandContext& ctx, std::string_view taggedMessage) const;
    void ReplyPlain(const Source2ModCommandContext& ctx, std::string_view plainMessage) const;
    CCSPlayerController* ResolveInvoker(const Source2ModCommandContext& ctx) const;

    void HandleGunsCommand(const Source2ModCommandContext& ctx, const Source2ModCommandArgs& args);
    void HandleParachuteCommand(const Source2ModCommandContext& ctx);
    void HandleQuickWeaponAlias(const Source2ModCommandContext& ctx, const std::string& weaponClassname);

    void HandleRootCommand(const Source2ModCommandContext& ctx, const Source2ModCommandArgs& args);
    void HandleReload(const Source2ModCommandContext& ctx);
    void HandleInfo(const Source2ModCommandContext& ctx);
    void HandlePreset(const Source2ModCommandContext& ctx, std::string_view arg);
    void HandleSimulate(const Source2ModCommandContext& ctx, std::string_view mapArg, std::string_view weaponArg);
    void HandleValidate(const Source2ModCommandContext& ctx);
    void HandleStats(const Source2ModCommandContext& ctx);
    void HandleCleanWeapons(const Source2ModCommandContext& ctx);
    void HandleAntiSpam(const Source2ModCommandContext& ctx, std::string_view subArg);

    IRuntimeHost* m_host = nullptr;
    MenuController* m_menu = nullptr;
    AntiSpamHandler* m_antiSpam = nullptr;
    PlayerPrefsManager* m_prefs = nullptr;

    std::vector<Source2ModCommandId> m_cmdIds;
    std::vector<Source2ModChatListenerId> m_chatIds;
};

} // namespace sourcesystem
