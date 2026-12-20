#include "features/acquisition_handler.h"
#include "core/jsonc.h"
#include "core/map_rule_resolver.h"
#include "core/weapon_catalog.h"
#include "ICustomhudManager.h"

#include <source2mod/ISource2ModApi.h>
#include <source2mod/ISource2ModPlugin.h>
#include <source2mod/ISource2ModScheduler.h>
#include <source2mod/sdk/schema/classes/CBasePlayerWeapon.h>
#include <source2mod/sdk/schema/classes/CCSPlayerController.h>
#include <source2mod/sdk/schema/classes/CCSPlayerPawn.h>
#include <source2mod/sdk/schema/classes/CCSPlayer_ItemServices.h>
#include <source2mod/sdk/schema/classes/CCSPlayer_WeaponServices.h>
#include <source2mod/sdk/schema/classes/CEconItemView.h>

#include <algorithm>
#include <set>

SOURCE2MOD_GLOBALVARS();

namespace sourcesystem
{

void AcquisitionHandler::Initialize(IRuntimeHost* host)
{
    m_host = host;
    if (!g_pSource2ModHooks)
        return;

    m_canAcquireHook = g_pSource2ModHooks->Hook(
        HookPoint::CanAcquire,
        HookTarget::All(),
        [this](CanAcquireContext& ctx, bool post) { return OnCanAcquirePre(ctx, post); },
        false);

    m_dropPreHook = g_pSource2ModHooks->Hook(
        HookPoint::DropWeapon,
        HookTarget::All(),
        [this](DropWeaponContext& ctx, bool post) { return OnDropWeaponPre(ctx, post); },
        false);

    m_dropPostHook = g_pSource2ModHooks->Hook(
        HookPoint::DropWeapon,
        HookTarget::All(),
        [this](DropWeaponContext& ctx, bool post) { return OnDropWeaponPost(ctx, post); },
        true);
}

void AcquisitionHandler::Shutdown()
{
    if (g_pSource2ModHooks)
    {
        if (m_canAcquireHook != 0) { g_pSource2ModHooks->Unhook(m_canAcquireHook); m_canAcquireHook = 0; }
        if (m_dropPreHook != 0) { g_pSource2ModHooks->Unhook(m_dropPreHook); m_dropPreHook = 0; }
        if (m_dropPostHook != 0) { g_pSource2ModHooks->Unhook(m_dropPostHook); m_dropPostHook = 0; }
    }
    m_alertCooldowns.clear();
    m_host = nullptr;
}

void AcquisitionHandler::CleanupForPlayer(int slot)
{
    for (auto it = m_alertCooldowns.begin(); it != m_alertCooldowns.end();)
    {
        if (it->first.first == slot)
            it = m_alertCooldowns.erase(it);
        else
            ++it;
    }
}

bool AcquisitionHandler::ShouldSendRestrictedAlert(int slot, const std::string& weaponName, bool isPickUp)
{
    if (!isPickUp)
        return true;

    auto now = std::chrono::steady_clock::now();
    auto key = std::make_pair(slot, ToLowerAscii(weaponName));
    auto it = m_alertCooldowns.find(key);
    if (it != m_alertCooldowns.end())
    {
        double elapsed = std::chrono::duration<double>(now - it->second).count();
        if (elapsed < 1.0)
            return false;
    }
    m_alertCooldowns[key] = now;
    return true;
}

bool AcquisitionHandler::IsWeaponBlockedForPlayer(const std::string& weaponName, CCSPlayerController* pPlayer) const
{
    if (!m_host)
        return false;

    const auto& rules = m_host->ActiveRules();
    const WeaponRule* rule = rules.FindWeaponRule(weaponName);
    if (!rule)
        return false;

    if (pPlayer)
    {
        MatchContext mc = m_host->GetMatchContext();
        if (!MapRuleResolver::IsRuleActiveForContext(*rule, static_cast<int>(pPlayer->GetTeam()), mc.isWarmup, mc.roundNumber, mc.isPistolRound))
            return false;
        if (m_host->PlayerHasAnyFlag(pPlayer, rule->adminFlagsToIgnoreBlockUsing))
            return false;
    }

    return rule->blockUsing == true || (rule->blockBuy == true && rule->blockPickUp == true);
}

HookReturn<AcquireResult> AcquisitionHandler::OnCanAcquirePre(CanAcquireContext& ctx, bool post)
{
    if (post || !m_host || m_host->IsUnloaded() || m_host->PluginGivingItemFlag())
        return Action::Ignore;

    const auto& rules = m_host->ActiveRules();
    bool hasWeaponRules = !rules.weaponDatas.empty();
    bool hasGroupQuotas = !rules.weaponGroupQuotas.empty();
    bool hasMenuRestriction = rules.weaponMenu.has_value() && rules.weaponMenu->enabled == true && rules.weaponMenu->restrictOtherWeapons == true;
    bool hasGrenadeQuotas = rules.utility.has_value() && rules.utility->enabled != false && !rules.utility->grenadeQuotas.empty();

    if (!hasWeaponRules && !hasGroupQuotas && !hasMenuRestriction && !hasGrenadeQuotas)
        return Action::Ignore;

    if (!ctx.services || !ctx.item)
        return Action::Ignore;

    CCSPlayerPawn* pPawn = ctx.services->GetPlayerPawn();
    if (!pPawn)
        return Action::Ignore;

    CCSPlayerController* pPlayer = pPawn->GetController();
    if (!pPlayer)
        return Action::Ignore;

    uint16_t defIndex = ctx.item->m_iItemDefinitionIndex();
    std::string weaponName = WeaponCatalog::GetClassnameByDefIndex(defIndex);
    if (weaponName.empty())
        return Action::Ignore;

    int playerTeam = static_cast<int>(pPlayer->GetTeam());
    MatchContext mc = m_host->GetMatchContext();

    const WeaponRule* rule = nullptr;
    if (const WeaponRule* found = rules.FindWeaponRule(weaponName))
    {
        if (MapRuleResolver::IsRuleActiveForContext(*found, playerTeam, mc.isWarmup, mc.roundNumber, mc.isPistolRound))
            rule = found;
    }

    bool menuRestricted = hasMenuRestriction && !MapRuleResolver::IsWeaponAllowedByMenu(&(*rules.weaponMenu), rules, weaponName);

    std::vector<const WeaponGroupQuotaRule*> matchingGroups;
    if (hasGroupQuotas)
    {
        for (const auto& kv : rules.weaponGroupQuotas)
        {
            const auto& g = kv.second;
            if (g.enabled == false)
                continue;
            std::vector<std::string> members = !g.weapons.empty()
                                                   ? g.weapons
                                                   : WeaponCatalog::GetWeaponsForCategoryOrGroup(g.groupName);
            for (const auto& m : members)
            {
                if (EqualsIgnoreCase(m, weaponName))
                {
                    matchingGroups.push_back(&g);
                    break;
                }
            }
        }
    }

    // Check utility grenade quota
    std::optional<int> utilGrenadeLimit;
    if (hasGrenadeQuotas)
    {
        for (const auto& kv : rules.utility->grenadeQuotas)
        {
            if (EqualsIgnoreCase(kv.first, weaponName))
            {
                utilGrenadeLimit = kv.second;
                break;
            }
        }
    }

    if (!rule && !menuRestricted && matchingGroups.empty() && !utilGrenadeLimit.has_value())
        return Action::Ignore;

    bool hasWeaponBypass = rule && m_host->PlayerHasAnyFlag(pPlayer, rule->adminFlagsToIgnoreBlockUsing);

    std::optional<int> teamQuotaLimit;
    int currentTeamCount = 0;
    std::optional<int> globalQuotaLimit;
    int currentGlobalCount = 0;
    bool groupExceeded = false;
    bool utilGrenadeExceeded = false;

    bool needTeamQuota = !hasWeaponBypass && rule && (!rule->weaponQuota.empty() || !rule->mapSpecificQuota.empty());
    bool needGlobalQuota = !hasWeaponBypass && rule && !rule->globalQuota.empty();

    if (needTeamQuota || needGlobalQuota || !matchingGroups.empty() || utilGrenadeLimit.has_value())
    {
        std::map<std::string, std::set<std::string>> groupSets;
        std::map<std::string, int> groupTeamCounts;
        std::map<std::string, int> groupGlobalCounts;

        for (const auto* g : matchingGroups)
        {
            std::vector<std::string> members = !g->weapons.empty()
                                                   ? g->weapons
                                                   : WeaponCatalog::GetWeaponsForCategoryOrGroup(g->groupName);
            std::set<std::string> s;
            for (const auto& m : members)
                s.insert(ToLowerAscii(m));
            groupSets[g->groupName] = std::move(s);
            groupTeamCounts[g->groupName] = 0;
            groupGlobalCounts[g->groupName] = 0;
        }

        int teamPlayerCount = 0;
        int totalPlayerCount = 0;
        int grenadeSlot = WeaponCatalog::GetGrenadeAmmoSlot(defIndex);

        CGlobalVars* gv = g_pSource2ModAPI->GetGlobalVars();
        if (gv)
        {
            for (int i = 0; i < gv->maxClients; ++i)
            {
                CCSPlayerController* pOther = CBasePlayerController::FromSlot(i);
                if (!pOther || !pOther->IsConnected())
                    continue;

                int pTeam = static_cast<int>(pOther->GetTeam());
                if (pTeam != TeamConst::T && pTeam != TeamConst::CT)
                    continue;

                ++totalPlayerCount;
                bool sameTeam = (pTeam == playerTeam);
                if (sameTeam)
                    ++teamPlayerCount;

                CCSPlayerPawn* pOtherPawn = pOther->GetPlayerPawn();
                if (!pOtherPawn)
                    continue;
                auto* ws = static_cast<CCSPlayer_WeaponServices*>(pOtherPawn->m_pWeaponServices());
                if (!ws)
                    continue;

                auto& heldList = ws->m_hMyWeapons();
                for (int wIdx = 0; wIdx < heldList.Count(); ++wIdx)
                {
                    CBasePlayerWeapon* pHeld = heldList[wIdx].Get();
                    if (!pHeld)
                        continue;

                    uint16_t heldIdx = pHeld->m_AttributeManager().m_Item().m_iItemDefinitionIndex();
                    if (heldIdx == defIndex)
                    {
                        int weight = grenadeSlot >= 0 ? std::max(static_cast<int>(ws->m_iAmmo()[grenadeSlot]), 1) : 1;
                        if (sameTeam)
                            currentTeamCount += weight;
                        currentGlobalCount += weight;
                    }

                    if (!matchingGroups.empty())
                    {
                        std::string heldName = ToLowerAscii(m_host->ResolveWeaponClassname(pHeld));
                        if (!heldName.empty())
                        {
                            int heldGrenadeSlot = WeaponCatalog::GetGrenadeAmmoSlot(heldIdx);
                            int weight = heldGrenadeSlot >= 0 ? std::max(static_cast<int>(ws->m_iAmmo()[heldGrenadeSlot]), 1) : 1;

                            for (const auto* g : matchingGroups)
                            {
                                if (groupSets[g->groupName].count(heldName) > 0)
                                {
                                    groupGlobalCounts[g->groupName] += weight;
                                    if (sameTeam)
                                        groupTeamCounts[g->groupName] += weight;
                                }
                            }
                        }
                    }
                }
            }
        }

        if (needTeamQuota)
            teamQuotaLimit = MapRuleResolver::ResolveQuotaLimit(rule->weaponQuota, rule->mapSpecificQuota, m_host->CurrentMapName(), teamPlayerCount);
        if (needGlobalQuota)
            globalQuotaLimit = MapRuleResolver::ResolveThresholdQuota(rule->globalQuota, totalPlayerCount);

        for (const auto* g : matchingGroups)
        {
            if (m_host->PlayerHasAnyFlag(pPlayer, g->adminFlagsToBypass))
                continue;
            auto gTeamLim = MapRuleResolver::ResolveThresholdQuota(g->teamQuota, teamPlayerCount);
            if (gTeamLim.has_value() && groupTeamCounts[g->groupName] >= *gTeamLim)
            {
                groupExceeded = true;
                break;
            }
            auto gGlobalLim = MapRuleResolver::ResolveThresholdQuota(g->globalQuota, totalPlayerCount);
            if (gGlobalLim.has_value() && groupGlobalCounts[g->groupName] >= *gGlobalLim)
            {
                groupExceeded = true;
                break;
            }
        }

        if (utilGrenadeLimit.has_value() && !hasWeaponBypass && currentTeamCount >= *utilGrenadeLimit)
            utilGrenadeExceeded = true;
    }

    bool isPickUp = (ctx.method == AcquireMethod::PickUp);
    bool restricted = utilGrenadeExceeded || MapRuleResolver::EvaluateAcquireRestriction(
        hasWeaponBypass,
        rule && rule->blockUsing == true,
        rule && rule->ignorePickUpFromBlockUsing == true,
        isPickUp,
        teamQuotaLimit,
        currentTeamCount,
        rule && rule->blockBuy == true,
        rule && rule->blockPickUp == true,
        globalQuotaLimit,
        currentGlobalCount,
        groupExceeded,
        menuRestricted);

    if (!restricted)
        return Action::Ignore;

    if (groupExceeded || utilGrenadeExceeded ||
        (teamQuotaLimit.has_value() && currentTeamCount >= *teamQuotaLimit) ||
        (globalQuotaLimit.has_value() && currentGlobalCount >= *globalQuotaLimit))
    {
        m_host->Stats().acquireBlockedByQuota++;
    }
    else
    {
        m_host->Stats().acquireBlockedByRule++;
    }

    if (!pPlayer->IsBot() && ShouldSendRestrictedAlert(pPlayer->GetSlot(), weaponName, isPickUp))
    {
        std::string disp = WeaponCatalog::GetDisplayName(weaponName);
        std::string msg = m_host->TranslateFor(pPlayer, "You cannot use this weapon", {disp});
        pPlayer->PrintToCenterAlert(ConfigManager::StripColorTags(msg).c_str());
        if (ICustomhudManager* pHud = m_host->CustomHudManager(); pHud && pHud->IsAvailable())
            pHud->ShowToast(pPlayer->GetPlayerSlot(), HudToastStyle::Danger, "SourceSystem", ConfigManager::StripColorTags(msg).c_str(), 2.5f);
    }

    ctx.result = AcquireResult::NotAllowedByProhibition;
    return Action::Supersede;
}

HookReturn<void> AcquisitionHandler::OnDropWeaponPre(DropWeaponContext& ctx, bool post)
{
    if (post || !m_host || m_host->IsUnloaded() || !ctx.services || !ctx.weapon)
        return Action::Ignore;

    CCSPlayerPawn* pPawn = ctx.services->GetPlayerPawn();
    CCSPlayerController* pPlayer = pPawn ? pPawn->GetController() : nullptr;
    if (!pPlayer)
        return Action::Ignore;

    const auto& rules = m_host->ActiveRules();
    if (rules.player.has_value() && rules.player->enabled != false && rules.player->blockAllDrops == true)
    {
        m_host->Stats().dropBlocked++;
        return Action::Supersede;
    }

    std::string weaponName = m_host->ResolveWeaponClassname(ctx.weapon);
    const WeaponRule* rule = rules.FindWeaponRule(weaponName);
    if (rule && rule->blockDrop == true && !m_host->PlayerHasAnyFlag(pPlayer, rule->adminFlagsToIgnoreBlockUsing))
    {
        m_host->Stats().dropBlocked++;
        return Action::Supersede;
    }

    return Action::Ignore;
}

HookReturn<void> AcquisitionHandler::OnDropWeaponPost(DropWeaponContext& ctx, bool post)
{
    if (!post || !m_host || m_host->IsUnloaded() || !ctx.weapon)
        return Action::Ignore;

    std::optional<float> delay;
    std::string weaponName = m_host->ResolveWeaponClassname(ctx.weapon);
    const auto& rules = m_host->ActiveRules();
    if (const WeaponRule* rule = rules.FindWeaponRule(weaponName);
        rule && rule->enabled != false && rule->autoRemoveDroppedAfterSeconds.has_value())
    {
        delay = rule->autoRemoveDroppedAfterSeconds;
    }
    else if (rules.player.has_value() && rules.player->enabled != false && rules.player->autoRemoveDroppedAfterSeconds.has_value())
    {
        delay = rules.player->autoRemoveDroppedAfterSeconds;
    }

    if (!delay.has_value() || *delay <= 0.0f || !g_pSource2ModScheduler)
        return Action::Ignore;

    CHandle<CBasePlayerWeapon> handle = ctx.weapon->GetHandle();
    uint64_t epoch = m_host->MapEpoch();
    g_pSource2ModScheduler->AddTimer(*delay, [this, handle, epoch]() {
        if (!m_host || m_host->IsUnloaded() || m_host->MapEpoch() != epoch)
            return;
        CBasePlayerWeapon* pDropped = handle.Get();
        if (!pDropped)
            return;
        if (pDropped->m_hOwnerEntity().Get() == nullptr)
            pDropped->Remove(HookChain::Run);
    });

    return Action::Ignore;
}

} // namespace sourcesystem
