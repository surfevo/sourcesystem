#include "core/config_manager.h"
#include "core/config_types.h"
#include "core/jsonc.h"
#include "core/map_rule_resolver.h"
#include "core/stats_tracker.h"
#include "core/weapon_catalog.h"
#include "features/acquisition_handler.h"
#include "features/antispam_handler.h"
#include "features/combat_handler.h"
#include "features/commands_handler.h"
#include "features/loadout_handler.h"
#include "features/menu_controller.h"
#include "features/parachute_handler.h"
#include "features/player_prefs.h"
#include "features/plugin_context.h"
#include "features/utility_handler.h"
#include "features/vdata_manager.h"
#include "public_api/public_api.h"

#include <ICustomhudManager.h>

#include <source2mod/ISource2ModApi.h>
#include <source2mod/ISource2ModClients.h>
#include <source2mod/ISource2ModCommands.h>
#include <source2mod/ISource2ModConVars.h>
#include <source2mod/ISource2ModCookies.h>
#include <source2mod/ISource2ModEntities.h>
#include <source2mod/ISource2ModEvents.h>
#include <source2mod/ISource2ModGameSystems.h>
#include <source2mod/ISource2ModHooks.h>
#include <source2mod/ISource2ModMaps.h>
#include <source2mod/ISource2ModMenus.h>
#include <source2mod/ISource2ModNatives.h>
#include <source2mod/ISource2ModPaths.h>
#include <source2mod/ISource2ModPermissions.h>
#include <source2mod/ISource2ModPlugin.h>
#include <source2mod/ISource2ModScheduler.h>
#include <source2mod/ISource2ModTranslations.h>
#include <source2mod/sdk/schema/classes/CBasePlayerWeapon.h>
#include <source2mod/sdk/schema/classes/CCSGameRules.h>
#include <source2mod/sdk/schema/classes/CCSPlayerController.h>
#include <source2mod/sdk/schema/classes/CCSPlayerPawn.h>
#include <source2mod/sdk/schema/classes/CCSPlayer_ItemServices.h>
#include <source2mod/sdk/schema/classes/CCSPlayer_WeaponServices.h>

#include <algorithm>
#include <array>
#include <cstring>
#include <string>
#include <vector>

SOURCE2MOD_GLOBALVARS();

namespace sourcesystem
{

class SourceSystemPlugin final
    : public ISource2ModPlugin
    , public ISource2ModListener
    , public IEntityListener
    , public IRuntimeHost
{
public:
    // =========================================================================
    // ISource2ModPlugin
    // =========================================================================
    const char* GetAuthor() override { return "SurfEvo"; }
    const char* GetName() override { return "SourceSystem"; }
    const char* GetDescription() override { return "Map-aware CS2 weapon rules, damage/VData overrides, loadouts, utility, parachute, anti-spam & weapon menu"; }
    const char* GetVersion() override { return "1.0.0"; }

    bool Load(ISource2ModAPI* api, char* pszError, size_t uMaxlen, bool bLate) override
    {
        SOURCE2MOD_SAVEVARS();
        (void)pszError;
        (void)uMaxlen;

        m_unloaded = false;
        m_lastSpawnTimes.fill(-999.0f);

        if (g_pSource2ModPaths && g_pSource2ModPaths->PluginConfigDirectory())
        {
            m_configDir = g_pSource2ModPaths->PluginConfigDirectory();
        }
        else
        {
            m_configDir = "addons/source2mod/configs/sourcesystem";
        }

        LoadDiskConfigs();

        const bool cookiesEnabled = m_configMgr.Config().main.settings.has_value()
            ? m_configMgr.Config().main.settings->enableCookiesPersistence.value_or(true)
            : true;

        m_prefs.Initialize(cookiesEnabled);
        m_combat.Initialize(this);
        m_acquisition.Initialize(this);
        m_utility.Initialize(this);
        m_antiSpam.Initialize(this);
        m_parachute.Initialize(this);
        m_loadout.Initialize(this, &m_combat, &m_antiSpam, &m_parachute, &m_prefs);
        m_menu.Initialize(this, this, &m_prefs, &m_antiSpam);
        m_commands.Initialize(this, &m_menu, &m_antiSpam, &m_prefs);
        m_publicApi.Initialize(this);

        if (g_pSource2ModEntities)
        {
            g_pSource2ModEntities->AddEntityListener(this);
        }

        if (g_pSource2ModGameSystems && g_pSource2ModGameSystems->IsAvailable())
        {
            m_gameSystemId = g_pSource2ModGameSystems->Create("SourceSystem");
            if (m_gameSystemId != 0)
            {
                g_pSource2ModGameSystems->Hook<EventBuildGameSessionManifest_t>(
                    m_gameSystemId,
                    [this](const EventBuildGameSessionManifest_t* msg) {
                        if (!msg || !msg->m_pResourceManifest)
                        {
                            return;
                        }
                        for (const std::string& model : m_parachute.GetModelsToPrecache())
                        {
                            if (!model.empty())
                            {
                                msg->m_pResourceManifest->AddResource(model.c_str());
                            }
                        }
                    });
                g_pSource2ModGameSystems->Register(m_gameSystemId);
            }
        }

        if (g_pSource2ModHooks)
        {
            m_disconnectHook = g_pSource2ModHooks->Hook(
                HookPoint::ClientDisconnect,
                HookTarget::All(),
                [this](ClientDisconnectContext& ctx, bool post) -> HookReturn<void> {
                    if (post && ctx.slot.IsValid())
                    {
                        HandleClientDisconnected(ctx.slot.Get());
                    }
                    return Action::Ignore;
                },
                true);
        }

        if (g_pSource2ModAPI)
        {
            g_pSource2ModAPI->AddListener(this);
        }

        if (g_pSource2ModMaps && g_pSource2ModMaps->GetCurrentMap())
        {
            const char* curMap = g_pSource2ModMaps->GetCurrentMap();
            if (curMap[0] != '\0')
            {
                UpdateMapNames(curMap);
                ReapplyCurrentMapRules("PluginLoad");
            }
        }
        else if (m_activeRules.normalizedMapName.empty())
        {
            ReapplyCurrentMapRules("PluginLoadDefault");
        }

        if (bLate)
        {
            RefreshCustomHudInterface();
            if (CGlobalVars* gv = g_pSource2ModAPI ? g_pSource2ModAPI->GetGlobalVars() : nullptr)
            {
                for (int i = 0; i < gv->maxClients; ++i)
                {
                    CCSPlayerController* pc = CBasePlayerController::FromSlot(i);
                    if (pc && pc->IsConnected() && !pc->IsBot())
                    {
                        m_prefs.LoadForSlot(CPlayerSlot(i));
                    }
                }
            }
        }

        SOURCE2MOD_LOG("SourceSystem %s loaded (config dir: %s)", GetVersion(), m_configDir.c_str());
        return true;
    }

    bool Unload(char* pszError, size_t uMaxlen) override
    {
        (void)pszError;
        (void)uMaxlen;
        m_unloaded = true;

        if (g_pSource2ModHooks && m_disconnectHook != 0)
        {
            g_pSource2ModHooks->Unhook(m_disconnectHook);
            m_disconnectHook = 0;
        }

        if (g_pSource2ModEntities)
        {
            g_pSource2ModEntities->RemoveEntityListener(this);
        }

        if (g_pSource2ModGameSystems && m_gameSystemId != 0)
        {
            g_pSource2ModGameSystems->Destroy(m_gameSystemId);
            m_gameSystemId = 0;
        }

        m_publicApi.Shutdown();
        m_commands.Shutdown();
        m_menu.Shutdown();
        m_loadout.Shutdown();
        m_parachute.Shutdown();
        m_antiSpam.Shutdown();
        m_utility.Shutdown();
        m_acquisition.Shutdown();
        m_combat.Shutdown();
        m_prefs.Shutdown();
        m_vdata.RestoreAllOriginal();
        m_pCustomHud = nullptr;

        return true;
    }

    // =========================================================================
    // ISource2ModListener
    // =========================================================================
    void OnAllSource2ModPluginsLoaded() override
    {
        RefreshCustomHudInterface();
    }

    void OnPluginLoad(PluginId iId, const char* pszName) override
    {
        if (iId == g_iPluginId)
        {
            return;
        }
        if (!m_pCustomHud && pszName && ToLowerAscii(pszName).find("customhud") != std::string::npos)
        {
            RefreshCustomHudInterface();
        }
    }

    void OnPluginUnload(PluginId iId, const char* pszName) override
    {
        if (iId == g_iPluginId)
        {
            return;
        }
        if (m_pCustomHud && pszName && ToLowerAscii(pszName).find("customhud") != std::string::npos)
        {
            m_pCustomHud = nullptr;
        }
    }

    void OnLevelInit(
        const char* pszMapName,
        const char* pszMapEntities,
        const char* pszOldLevel,
        const char* pszLandmarkName,
        bool bLoadGame,
        bool bBackground) override
    {
        (void)pszMapEntities;
        (void)pszOldLevel;
        (void)pszLandmarkName;
        (void)bLoadGame;
        (void)bBackground;

        ++m_mapEpoch;
        m_runtimePreset.clear();
        m_lastSpawnTimes.fill(-999.0f);
        m_vdata.RestoreAllOriginal();
        m_vdata.ClearTracking();
        m_combat.ClearKillStreaks();

        UpdateMapNames(pszMapName ? pszMapName : "");
        ReapplyCurrentMapRules("LevelInit");
    }

    void OnLevelShutdown() override
    {
        ++m_mapEpoch;
        m_parachute.OnMapShutdown();
        m_vdata.RestoreAllOriginal();
    }

    void OnClientAuthorized(CPlayerSlot slot, uint64 uSteamId) override
    {
        (void)uSteamId;
        if (slot.IsValid())
        {
            m_prefs.LoadForSlot(slot);
        }
    }

    void* OnSource2ModQuery(const char* pszIface, int* pRet) override
    {
        if (pszIface && std::strcmp(pszIface, SOURCESYSTEM_INTERFACE_VERSION) == 0)
        {
            if (pRet)
            {
                *pRet = SOURCE2MOD_IFACE_OK;
            }
            return static_cast<ISourceSystemAPI*>(&m_publicApi);
        }

        if (pRet)
        {
            *pRet = SOURCE2MOD_IFACE_FAILED;
        }
        return nullptr;
    }

    // =========================================================================
    // IEntityListener
    // =========================================================================
    void OnEntitySpawned(CEntityInstance* pEntity) override
    {
        if (!pEntity || m_unloaded)
        {
            return;
        }
        m_combat.OnEntitySpawned(pEntity);
        m_utility.OnEntitySpawned(pEntity);
    }

    // =========================================================================
    // IRuntimeHost
    // =========================================================================
    ConfigManager& ConfigMgr() override { return m_configMgr; }
    const ResolvedMapConfig& ActiveRules() const override { return m_activeRules; }
    ResolvedMapConfig& ActiveRulesMut() override { return m_activeRules; }
    StatsTracker& Stats() override { return m_stats; }
    const std::string& CurrentMapName() const override { return m_currentMap; }
    const std::string& CurrentWorkshopId() const override { return m_currentWorkshopId; }
    const std::string& ConfigDirectory() const override { return m_configDir; }
    const std::string& RuntimePreset() const override { return m_runtimePreset; }
    uint64_t MapEpoch() const override { return m_mapEpoch; }
    bool IsUnloaded() const override { return m_unloaded; }

    MatchContext GetMatchContext() const override
    {
        MatchContext ctx;
        CCSGameRules* pRules = g_pSource2ModEntities ? g_pSource2ModEntities->GetGameRules() : nullptr;
        if (pRules)
        {
            ctx.isWarmup = pRules->m_bWarmupPeriod();
            ctx.roundNumber = std::max(1, static_cast<int>(pRules->m_totalRoundsPlayed()) + 1);
            ctx.isPistolRound = !ctx.isWarmup && (ctx.roundNumber == 1 || ctx.roundNumber == 13);
        }
        return ctx;
    }

    std::string GetPrefix() const override
    {
        if (m_activeRules.settings.prefix.has_value())
        {
            return *m_activeRules.settings.prefix;
        }
        return "[lime][SourceSystem][default] ";
    }

    std::string GetPlayerLang(CCSPlayerController* pPlayer) const override
    {
        if (pPlayer && pPlayer->IsConnected() && !pPlayer->IsBot() && g_pSource2ModTranslations)
        {
            const int langIdx = g_pSource2ModTranslations->GetPlayerLanguage(pPlayer->GetPlayerSlot());
            const char* code = nullptr;
            const char* name = nullptr;
            if (langIdx >= 0 && g_pSource2ModTranslations->GetLanguageInfo(langIdx, &code, &name) && code && code[0] != '\0')
            {
                return std::string(code);
            }
        }
        if (m_activeRules.settings.defaultLanguage.has_value() && !m_activeRules.settings.defaultLanguage->empty())
        {
            return *m_activeRules.settings.defaultLanguage;
        }
        return "tr";
    }

    std::string TranslateFor(CCSPlayerController* pPlayer, std::string_view key, const std::vector<std::string>& args = {}) const override
    {
        std::string lang = GetPlayerLang(pPlayer);
        return m_configMgr.Translate(lang, key, args);
    }

    void SendChatFormatted(CCSPlayerController* pPlayer, std::string_view rawWithTags) const override
    {
        if (!pPlayer || !pPlayer->IsConnected() || pPlayer->IsBot() || !g_pSource2ModClients)
        {
            return;
        }
        std::string prefixed = GetPrefix() + std::string(rawWithTags);
        std::string formatted = ConfigManager::FormatChatColors(prefixed);
        g_pSource2ModClients->PrintToChat(pPlayer->GetPlayerSlot(), formatted.c_str());
    }

    bool PlayerHasAnyFlag(CCSPlayerController* pPlayer, const std::vector<std::string>& flags) const override
    {
        if (!pPlayer || !pPlayer->IsConnected() || !g_pSource2ModPermissions)
        {
            return false;
        }
        CPlayerSlot slot = pPlayer->GetPlayerSlot();
        for (const std::string& flag : flags)
        {
            if (!flag.empty() && g_pSource2ModPermissions->PlayerHasPermission(slot, flag.c_str()))
            {
                return true;
            }
        }
        return false;
    }

    bool IsPlayerAdmin(CCSPlayerController* pPlayer, std::string_view requiredPermission) const override
    {
        if (!pPlayer || !pPlayer->IsConnected() || pPlayer->IsBot() || !g_pSource2ModPermissions)
        {
            return false;
        }
        std::string perm(requiredPermission);
        CPlayerSlot slot = pPlayer->GetPlayerSlot();
        if (g_pSource2ModPermissions->PlayerHasPermission(slot, perm.c_str()))
        {
            return true;
        }
        if (perm != "sourcesystem.admin" && g_pSource2ModPermissions->PlayerHasPermission(slot, "sourcesystem.admin"))
        {
            return true;
        }
        return false;
    }

    bool& PluginGivingItemFlag() override { return m_pluginGivingItem; }

    CBasePlayerWeapon* GiveItemWithBypass(CCSPlayer_ItemServices* pItemServices, const char* pszClassname) override
    {
        if (!pItemServices || !pszClassname || pszClassname[0] == '\0')
        {
            return nullptr;
        }
        m_pluginGivingItem = true;
        CBasePlayerWeapon* pWeapon = pItemServices->GiveNamedItem(pszClassname, HookChain::Run);
        m_pluginGivingItem = false;
        return pWeapon;
    }

    std::string ResolveWeaponClassname(CBasePlayerWeapon* pWeapon) const override
    {
        if (!pWeapon)
        {
            return {};
        }

        const char* resolved = pWeapon->GetWeaponClassname();
        if (resolved && resolved[0] != '\0')
        {
            return ToLowerAscii(resolved);
        }

        uint16_t defIndex = pWeapon->m_AttributeManager().m_Item().m_iItemDefinitionIndex();
        std::string byDef = WeaponCatalog::GetClassnameByDefIndex(defIndex);
        if (!byDef.empty())
        {
            return byDef;
        }

        const char* cls = pWeapon->GetClassname();
        return cls ? ToLowerAscii(cls) : std::string();
    }

    void ReloadAllConfigs() override
    {
        m_stats.configReloads++;
        LoadDiskConfigs();

        const MatchContext match = GetMatchContext();
        m_activeRules = MapRuleResolver::ResolveForMap(
            m_configMgr.Config(),
            m_currentMap,
            m_currentWorkshopId,
            match.isWarmup,
            m_runtimePreset);
        ReapplyCurrentMapRules("ConfigReload");
    }

    bool SetRuntimePreset(std::string_view presetName) override
    {
        std::string trimmed = TrimAscii(presetName);
        if (trimmed.empty())
        {
            m_runtimePreset.clear();
            const MatchContext match = GetMatchContext();
            m_activeRules = MapRuleResolver::ResolveForMap(
                m_configMgr.Config(),
                m_currentMap,
                m_currentWorkshopId,
                match.isWarmup,
                m_runtimePreset);
            ReapplyCurrentMapRules("PresetCleared");
            return true;
        }

        std::string matchedKey;
        for (const auto& [k, v] : m_configMgr.Config().presets)
        {
            (void)v;
            if (EqualsIgnoreCase(k, trimmed))
            {
                matchedKey = k;
                break;
            }
        }
        if (matchedKey.empty())
        {
            return false;
        }

        m_runtimePreset = matchedKey;
        const MatchContext match = GetMatchContext();
        m_activeRules = MapRuleResolver::ResolveForMap(
            m_configMgr.Config(),
            m_currentMap,
            m_currentWorkshopId,
            match.isWarmup,
            m_runtimePreset);
        ReapplyCurrentMapRules("PresetActivated");
        return true;
    }

    void ReapplyCurrentMapRules(std::string_view reason) override
    {
        const MatchContext match = GetMatchContext();
        if (reason == "LevelInit" || reason == "PluginLoad" || reason == "PluginLoadDefault")
        {
            m_activeRules = MapRuleResolver::ResolveForMap(
                m_configMgr.Config(),
                m_currentMap,
                m_currentWorkshopId,
                match.isWarmup,
                m_runtimePreset);
        }

        m_vdata.ReconcileAll(m_activeRules);
        m_antiSpam.OnMapRulesApplied();
        m_parachute.OnMapRulesApplied();
        m_publicApi.NotifyMapRulesApplied(m_currentMap);

        SOURCE2MOD_LOG(
            "Applied rules (%s) for map '%s' (layers=%zu, weaponRules=%zu, preset='%s')",
            std::string(reason).c_str(),
            m_currentMap.c_str(),
            m_activeRules.appliedLayers.size(),
            m_activeRules.weaponDatas.size(),
            m_runtimePreset.empty() ? "none" : m_runtimePreset.c_str());
    }

    bool OpenPlayerWeaponMenu(CCSPlayerController* pPlayer, bool forceShow) override
    {
        return m_menu.OpenWeaponMenu(pPlayer, forceShow);
    }

    bool OpenAdminMenu(CCSPlayerController* pPlayer) override
    {
        return m_menu.OpenAdminMenu(pPlayer);
    }

    bool TryGiveMenuWeapon(CCSPlayerController* pPlayer, const std::string& weaponClassname, bool selectImmediately) override
    {
        if (!pPlayer || !pPlayer->IsConnected() || !pPlayer->m_bPawnIsAlive())
        {
            return false;
        }

        CCSPlayerPawn* pPawn = pPlayer->GetPlayerPawn();
        if (!pPawn || !pPawn->IsAlive())
        {
            return false;
        }

        const auto& menu = m_activeRules.weaponMenu;
        if (!menu.has_value() || !menu->enabled.value_or(false))
        {
            return false;
        }

        if (!menu->giveImmediatelyOnSelect.value_or(true))
        {
            return false;
        }

        const float grace = menu->giveImmediatelyGraceSeconds.value_or(0.0f);
        if (grace > 0.0f)
        {
            const int slot = pPlayer->GetPlayerSlot().Get();
            const float now = g_pSource2ModAPI && g_pSource2ModAPI->GetGlobalVars()
                ? g_pSource2ModAPI->GetGlobalVars()->curtime
                : 0.0f;
            const float lastSpawn = GetPlayerLastSpawnTime(slot);
            if (lastSpawn >= 0.0f && (now - lastSpawn) > grace)
            {
                return false;
            }
        }

        if (m_acquisition.IsWeaponBlockedForPlayer(weaponClassname, pPlayer))
        {
            return false;
        }

        CCSPlayer_WeaponServices* ws = static_cast<CCSPlayer_WeaponServices*>(pPawn->m_pWeaponServices());
        CCSPlayer_ItemServices* is = static_cast<CCSPlayer_ItemServices*>(pPawn->m_pItemServices());
        if (!ws || !is)
        {
            return false;
        }

        if (menu->stripBeforeGive.value_or(true))
        {
            m_loadout.GiveWeaponReplacingSlot(ws, is, weaponClassname);
        }
        else
        {
            GiveItemWithBypass(is, weaponClassname.c_str());
        }

        if (selectImmediately)
        {
            m_loadout.SelectWeaponByClassname(ws, weaponClassname);
        }
        return true;
    }

    bool IsPlayerParachutePrefEnabled(CCSPlayerController* pPlayer) const override
    {
        if (!pPlayer)
        {
            return true;
        }
        const auto* pref = m_prefs.Find(pPlayer);
        return pref ? pref->parachuteEnabled : true;
    }

    void TogglePlayerParachutePref(CCSPlayerController* pPlayer) override
    {
        if (!pPlayer)
        {
            return;
        }
        auto& pref = m_prefs.GetOrCreate(pPlayer);
        pref.parachuteEnabled = !pref.parachuteEnabled;
        m_prefs.Save(pPlayer);
    }

    float GetPlayerLastSpawnTime(int slot) const override
    {
        if (slot < 0 || slot >= static_cast<int>(m_lastSpawnTimes.size()))
        {
            return -999.0f;
        }
        return m_lastSpawnTimes[static_cast<size_t>(slot)];
    }

    void RecordPlayerSpawnTime(int slot, float now) override
    {
        if (slot >= 0 && slot < static_cast<int>(m_lastSpawnTimes.size()))
        {
            m_lastSpawnTimes[static_cast<size_t>(slot)] = now;
        }
    }

    ICustomhudManager* CustomHudManager() const override
    {
        return m_pCustomHud;
    }

private:
    void LoadDiskConfigs()
    {
        std::string err;
        if (!m_configMgr.LoadFromDirectory(m_configDir, err))
        {
            SOURCE2MOD_LOG("SourceSystem config warning (%s): %s", m_configDir.c_str(), err.c_str());
        }
        m_configMgr.LoadTranslationsFromDirectory(m_configDir);

        std::vector<ValidationIssue> issues = ConfigManager::ValidateConfig(m_configMgr.Config());
        for (const auto& issue : issues)
        {
            SOURCE2MOD_LOG(
                "SourceSystem config %s [%s]: %s",
                issue.isError ? "ERROR" : "WARN",
                issue.source.c_str(),
                issue.message.c_str());
        }
    }

    void UpdateMapNames(std::string_view rawMap)
    {
        m_currentWorkshopId.clear();
        std::string s(rawMap);
        if (s.rfind("workshop/", 0) == 0 || s.rfind("workshop\\", 0) == 0)
        {
            std::string rest = s.substr(9);
            size_t slash = rest.find_first_of("/\\");
            if (slash != std::string::npos)
            {
                m_currentWorkshopId = rest.substr(0, slash);
            }
        }
        m_currentMap = MapRuleResolver::NormalizeMapName(s);
    }

    void RefreshCustomHudInterface()
    {
        int ret = SOURCE2MOD_IFACE_FAILED;
        m_pCustomHud = nullptr;
        GET_SOURCE2MOD_IFACE(m_pCustomHud, ICustomhudManager, CUSTOMHUD_MANAGER_INTERFACE_VERSION, ret, nullptr);
        if (ret != SOURCE2MOD_IFACE_OK)
        {
            m_pCustomHud = nullptr;
        }
    }

    void HandleClientDisconnected(int slot)
    {
        m_acquisition.CleanupForPlayer(slot);
        m_antiSpam.CleanupForPlayer(slot);
        m_parachute.CleanupForPlayer(slot);
        m_menu.CleanupForPlayer(slot);
        m_prefs.ClearSlot(slot);
        if (slot >= 0 && slot < static_cast<int>(m_lastSpawnTimes.size()))
        {
            m_lastSpawnTimes[static_cast<size_t>(slot)] = -999.0f;
        }
    }

    std::string m_configDir;
    std::string m_currentMap;
    std::string m_currentWorkshopId;
    std::string m_runtimePreset;
    uint64_t m_mapEpoch = 1;
    bool m_unloaded = false;
    bool m_pluginGivingItem = false;

    ConfigManager m_configMgr;
    ResolvedMapConfig m_activeRules;
    StatsTracker m_stats;

    VDataManager m_vdata;
    PlayerPrefsManager m_prefs;
    CombatHandler m_combat;
    AcquisitionHandler m_acquisition;
    UtilityHandler m_utility;
    AntiSpamHandler m_antiSpam;
    ParachuteHandler m_parachute;
    LoadoutHandler m_loadout;
    MenuController m_menu;
    CommandsHandler m_commands;
    PublicApiBridge m_publicApi;

    ICustomhudManager* m_pCustomHud = nullptr;
    Source2ModGameSystemId m_gameSystemId = 0;
    Source2ModHookId m_disconnectHook = 0;
    std::array<float, 65> m_lastSpawnTimes{};
};

SourceSystemPlugin g_Plugin;

} // namespace sourcesystem

SOURCE2MOD_EXPOSE(sourcesystem::g_Plugin);
