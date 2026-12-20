#include "public_api/public_api.h"

#include "core/jsonc.h"
#include "core/map_rule_resolver.h"

#include <source2mod/ISource2ModNatives.h>

SOURCE2MOD_GLOBALVARS();

namespace sourcesystem
{

namespace
{

PublicApiBridge* g_pApiBridge = nullptr;

CCSPlayerController* PlayerFromSpClient(cell_t client)
{
    if (client <= 0 || client > 64)
    {
        return nullptr;
    }
    CCSPlayerController* pCtrl = CBasePlayerController::FromSlot(static_cast<int>(client - 1));
    if (!pCtrl || !pCtrl->IsConnected())
    {
        return nullptr;
    }
    return pCtrl;
}

cell_t Native_GetCurrentMap(SourcePawn::IPluginContext* pCtx, const cell_t* pParams)
{
    if (!g_pApiBridge)
    {
        return 0;
    }
    size_t written = 0;
    pCtx->StringToLocalUTF8(pParams[1], static_cast<size_t>(pParams[2]), g_pApiBridge->GetCurrentMap(), &written);
    return static_cast<cell_t>(written);
}

cell_t Native_IsWeaponBlocked(SourcePawn::IPluginContext* pCtx, const cell_t* pParams)
{
    if (!g_pApiBridge)
    {
        return 0;
    }
    char* pszWeapon = nullptr;
    if (pCtx->LocalToString(pParams[1], &pszWeapon) != SP_ERROR_NONE || !pszWeapon)
    {
        return 0;
    }
    CCSPlayerController* pPlayer = PlayerFromSpClient(pParams[2]);
    return g_pApiBridge->IsWeaponBlocked(pszWeapon, pPlayer) ? 1 : 0;
}

cell_t Native_OpenWeaponMenu(SourcePawn::IPluginContext*, const cell_t* pParams)
{
    if (!g_pApiBridge)
    {
        return 0;
    }
    CCSPlayerController* pPlayer = PlayerFromSpClient(pParams[1]);
    if (!pPlayer)
    {
        return 0;
    }
    return g_pApiBridge->OpenWeaponMenu(pPlayer) ? 1 : 0;
}

cell_t Native_ReloadConfig(SourcePawn::IPluginContext*, const cell_t*)
{
    if (g_pApiBridge)
    {
        g_pApiBridge->ReloadConfiguration();
    }
    return 0;
}

cell_t Native_SetPreset(SourcePawn::IPluginContext* pCtx, const cell_t* pParams)
{
    if (!g_pApiBridge)
    {
        return 0;
    }
    char* pszPreset = nullptr;
    if (pCtx->LocalToString(pParams[1], &pszPreset) != SP_ERROR_NONE)
    {
        return 0;
    }
    return g_pApiBridge->SetActivePreset(pszPreset ? pszPreset : "") ? 1 : 0;
}

cell_t Native_GetActivePreset(SourcePawn::IPluginContext* pCtx, const cell_t* pParams)
{
    if (!g_pApiBridge)
    {
        return 0;
    }
    size_t written = 0;
    pCtx->StringToLocalUTF8(pParams[1], static_cast<size_t>(pParams[2]), g_pApiBridge->GetActivePreset(), &written);
    return static_cast<cell_t>(written);
}

const sp_nativeinfo_t g_SourceSystemNatives[] = {
    {"SourceSystem_GetCurrentMap", Native_GetCurrentMap},
    {"SourceSystem_IsWeaponBlocked", Native_IsWeaponBlocked},
    {"SourceSystem_OpenWeaponMenu", Native_OpenWeaponMenu},
    {"SourceSystem_ReloadConfig", Native_ReloadConfig},
    {"SourceSystem_SetPreset", Native_SetPreset},
    {"SourceSystem_GetActivePreset", Native_GetActivePreset},
    {nullptr, nullptr},
};

} // namespace

void PublicApiBridge::Initialize(IRuntimeHost* host)
{
    m_host = host;
    g_pApiBridge = this;

    if (g_pSource2ModNatives)
    {
        g_pSource2ModNatives->AddNatives(g_SourceSystemNatives);
        g_pSource2ModNatives->RegisterLibrary("sourcesystem");
    }
}

void PublicApiBridge::Shutdown()
{
    m_listeners.clear();
    m_host = nullptr;
    if (g_pApiBridge == this)
    {
        g_pApiBridge = nullptr;
    }
}

void PublicApiBridge::NotifyMapRulesApplied(std::string_view mapName)
{
    if (m_listeners.empty())
    {
        return;
    }
    std::string mapStr(mapName);
    auto snapshot = m_listeners;
    for (const auto& [id, cb] : snapshot)
    {
        (void)id;
        if (cb)
        {
            cb(mapStr.c_str());
        }
    }
}

const char* PublicApiBridge::GetCurrentMap() const
{
    return m_host ? m_host->CurrentMapName().c_str() : "";
}

const char* PublicApiBridge::GetCurrentWorkshopId() const
{
    return m_host ? m_host->CurrentWorkshopId().c_str() : "";
}

int PublicApiBridge::GetActiveLayerCount() const
{
    return m_host ? static_cast<int>(m_host->ActiveRules().appliedLayers.size()) : 0;
}

const char* PublicApiBridge::GetActiveLayer(int index) const
{
    if (!m_host)
    {
        return "";
    }
    const auto& layers = m_host->ActiveRules().appliedLayers;
    if (index < 0 || index >= static_cast<int>(layers.size()))
    {
        return "";
    }
    return layers[static_cast<size_t>(index)].c_str();
}

bool PublicApiBridge::IsWeaponMenuActive() const
{
    if (!m_host)
    {
        return false;
    }
    const auto& wm = m_host->ActiveRules().weaponMenu;
    return wm.has_value() && wm->enabled.value_or(false);
}

const char* PublicApiBridge::GetActivePreset() const
{
    return m_host ? m_host->RuntimePreset().c_str() : "";
}

bool PublicApiBridge::IsWeaponBlocked(const char* pszWeaponName, CCSPlayerController* pPlayer) const
{
    if (!m_host || !pszWeaponName || pszWeaponName[0] == '\0')
    {
        return false;
    }

    const std::string lower = ToLowerAscii(pszWeaponName);
    const ResolvedMapConfig& rules = m_host->ActiveRules();
    const WeaponRule* rule = rules.FindWeaponRule(lower);

    bool hasBypass = false;
    if (pPlayer)
    {
        if (rule && !rule->adminFlagsToIgnoreBlockUsing.empty())
        {
            hasBypass = m_host->PlayerHasAnyFlag(pPlayer, rule->adminFlagsToIgnoreBlockUsing);
        }
        else
        {
            hasBypass = m_host->IsPlayerAdmin(pPlayer, "sourcesystem.bypass");
        }
    }

    if (hasBypass)
    {
        return false;
    }

    if (rule && (rule->blockUsing.value_or(false) || rule->blockBuy.value_or(false)))
    {
        return true;
    }

    if (rules.weaponMenu.has_value() && rules.weaponMenu->enabled.value_or(false) &&
        rules.weaponMenu->restrictOtherWeapons.value_or(false))
    {
        return !MapRuleResolver::IsWeaponAllowedByMenu(&*rules.weaponMenu, rules, lower);
    }

    return false;
}

bool PublicApiBridge::OpenWeaponMenu(CCSPlayerController* pPlayer)
{
    if (!m_host || !pPlayer)
    {
        return false;
    }
    return m_host->OpenPlayerWeaponMenu(pPlayer, true);
}

bool PublicApiBridge::SetActivePreset(const char* pszPresetName)
{
    if (!m_host)
    {
        return false;
    }
    std::string name = pszPresetName ? pszPresetName : "";
    std::string lower = ToLowerAscii(name);
    if (lower == "off" || lower == "none" || lower == "clear")
    {
        name.clear();
    }
    return m_host->SetRuntimePreset(name);
}

void PublicApiBridge::ReloadConfiguration()
{
    if (m_host)
    {
        m_host->ReloadAllConfigs();
    }
}

int PublicApiBridge::AddMapRulesAppliedListener(MapRulesAppliedCallback cb)
{
    if (!cb)
    {
        return 0;
    }
    const int id = m_nextListenerId++;
    m_listeners.emplace(id, std::move(cb));
    return id;
}

void PublicApiBridge::RemoveMapRulesAppliedListener(int listenerId)
{
    m_listeners.erase(listenerId);
}

} // namespace sourcesystem
