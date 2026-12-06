#pragma once

#include "features/plugin_context.h"

#include <source2mod/ISource2ModEvents.h>

#include <string>

namespace sourcesystem
{

class AntiSpamHandler;
class CombatHandler;
class ParachuteHandler;
class PlayerPrefsManager;

class LoadoutHandler
{
public:
    void Initialize(
        IRuntimeHost* host,
        CombatHandler* combat,
        AntiSpamHandler* antiSpam,
        ParachuteHandler* parachute,
        PlayerPrefsManager* prefs);
    void Shutdown();

    void StripPlayerWeapons(CCSPlayer_WeaponServices* ws, CCSPlayer_ItemServices* itemServices, bool preserveKnife, bool preserveC4);
    void GiveWeaponReplacingSlot(CCSPlayer_WeaponServices* ws, CCSPlayer_ItemServices* itemServices, const std::string& weaponClassname);
    void SelectBestWeaponForPlayer(CCSPlayer_WeaponServices* ws);
    bool SelectWeaponByClassname(CCSPlayer_WeaponServices* ws, const std::string& weaponClassname);

private:
    Action OnRoundStart(IGameEvent* pEvent, bool post, bool& dontBroadcast);
    Action OnPlayerSpawn(IGameEvent* pEvent, bool post, bool& dontBroadcast);

    void ApplySpawnRules(CHandle<CCSPlayerController> playerHandle, uint64_t epoch);
    void ApplySpawnPlayerStats(CCSPlayerPawn* pPawn, int team);
    void ApplySpawnLoadoutAndMenuWeapons(CCSPlayerController* pPlayer, CCSPlayerPawn* pPawn, int team);
    void GiveConfiguredWeaponList(CCSPlayer_ItemServices* itemServices, const std::vector<std::string>& weapons);
    void GiveMenuWeaponsOnSpawn(CCSPlayerController* pPlayer, CCSPlayer_WeaponServices* ws, CCSPlayer_ItemServices* itemServices, const WeaponMenuRule& menu);
    std::string BuildMapAnnouncementSummary() const;

    IRuntimeHost* m_host = nullptr;
    CombatHandler* m_combat = nullptr;
    AntiSpamHandler* m_antiSpam = nullptr;
    ParachuteHandler* m_parachute = nullptr;
    PlayerPrefsManager* m_prefs = nullptr;

    Source2ModEventHookId m_roundStartHook = 0;
    Source2ModEventHookId m_playerSpawnHook = 0;
};

} // namespace sourcesystem
