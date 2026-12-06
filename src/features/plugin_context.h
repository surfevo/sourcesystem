#pragma once

#include "core/config_manager.h"
#include "core/config_types.h"
#include "core/stats_tracker.h"

#include <source2mod/ISource2ModPlugin.h>
#include <source2mod/sdk/schema/classes/CCSPlayerController.h>
#include <source2mod/sdk/schema/classes/CCSPlayer_ItemServices.h>
#include <source2mod/sdk/schema/classes/CCSPlayer_WeaponServices.h>

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

class ICustomhudManager;

namespace sourcesystem
{

struct MatchContext
{
    bool isWarmup = false;
    int roundNumber = 1;
    bool isPistolRound = false;
};

class IRuntimeHost
{
public:
    virtual ~IRuntimeHost() = default;

    virtual ConfigManager& ConfigMgr() = 0;
    virtual const ResolvedMapConfig& ActiveRules() const = 0;
    virtual ResolvedMapConfig& ActiveRulesMut() = 0;
    virtual StatsTracker& Stats() = 0;
    virtual const std::string& CurrentMapName() const = 0;
    virtual const std::string& CurrentWorkshopId() const = 0;
    virtual const std::string& ConfigDirectory() const = 0;
    virtual const std::string& RuntimePreset() const = 0;
    virtual uint64_t MapEpoch() const = 0;
    virtual bool IsUnloaded() const = 0;

    virtual MatchContext GetMatchContext() const = 0;
    virtual std::string GetPrefix() const = 0;
    virtual std::string GetPlayerLang(CCSPlayerController* pPlayer) const = 0;
    virtual std::string TranslateFor(CCSPlayerController* pPlayer, std::string_view key, const std::vector<std::string>& args = {}) const = 0;
    virtual void SendChatFormatted(CCSPlayerController* pPlayer, std::string_view rawWithTags) const = 0;

    virtual bool PlayerHasAnyFlag(CCSPlayerController* pPlayer, const std::vector<std::string>& flags) const = 0;
    virtual bool IsPlayerAdmin(CCSPlayerController* pPlayer, std::string_view requiredPermission) const = 0;

    virtual bool& PluginGivingItemFlag() = 0;
    virtual CBasePlayerWeapon* GiveItemWithBypass(CCSPlayer_ItemServices* pItemServices, const char* pszClassname) = 0;
    virtual std::string ResolveWeaponClassname(CBasePlayerWeapon* pWeapon) const = 0;

    virtual void ReloadAllConfigs() = 0;
    virtual bool SetRuntimePreset(std::string_view presetName) = 0;
    virtual void ReapplyCurrentMapRules(std::string_view reason) = 0;
    virtual bool OpenPlayerWeaponMenu(CCSPlayerController* pPlayer, bool forceShow) = 0;
    virtual bool OpenAdminMenu(CCSPlayerController* pPlayer) = 0;
    virtual bool TryGiveMenuWeapon(CCSPlayerController* pPlayer, const std::string& weaponClassname, bool selectImmediately) = 0;

    virtual bool IsPlayerParachutePrefEnabled(CCSPlayerController* pPlayer) const = 0;
    virtual void TogglePlayerParachutePref(CCSPlayerController* pPlayer) = 0;
    virtual float GetPlayerLastSpawnTime(int slot) const = 0;
    virtual void RecordPlayerSpawnTime(int slot, float now) = 0;

    virtual ICustomhudManager* CustomHudManager() const = 0;
};

} // namespace sourcesystem
