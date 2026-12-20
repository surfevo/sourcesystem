#include "features/antispam_handler.h"
#include "core/jsonc.h"

#include <source2mod/ISource2ModApi.h>
#include <source2mod/ISource2ModEntities.h>
#include <source2mod/ISource2ModPlugin.h>
#include <source2mod/sdk/schema/classes/CBaseEntity.h>
#include <source2mod/sdk/schema/classes/CBasePlayerWeapon.h>
#include <source2mod/sdk/schema/classes/CCSPlayerController.h>
#include <source2mod/sdk/schema/classes/CCSPlayerPawn.h>
#include <source2mod/sdk/schema/classes/CCSPlayer_WeaponServices.h>
#include <source2mod/sdk/schema/classes/CCSWeaponBase.h>

#include <algorithm>
#include <set>

SOURCE2MOD_GLOBALVARS();

namespace sourcesystem
{

ResolvedAntiSpamSettings ResolvedAntiSpamSettings::FromRule(const std::optional<AntiSpamRule>& r)
{
    ResolvedAntiSpamSettings s;
    if (!r.has_value())
        return s;

    s.enabled = r->enabled.value_or(true);
    s.enableDropSpamProtection = r->enableDropSpamProtection.value_or(true);
    s.dropCooldownSeconds = r->dropCooldownSeconds.value_or(1.2f);
    s.maxDropsInWindow = r->maxDropsInWindow.value_or(3);
    s.dropWindowSeconds = r->dropWindowSeconds.value_or(4.0f);
    s.dropPenaltySeconds = r->dropPenaltySeconds.value_or(2.5f);
    s.allowC4DropAlways = r->allowC4DropAlways.value_or(true);

    s.enableBuySpamProtection = r->enableBuySpamProtection.value_or(true);
    s.buyCooldownSeconds = r->buyCooldownSeconds.value_or(0.5f);
    s.maxBuysInWindow = r->maxBuysInWindow.value_or(4);
    s.buyWindowSeconds = r->buyWindowSeconds.value_or(3.0f);
    s.buyPenaltySeconds = r->buyPenaltySeconds.value_or(2.0f);

    s.enableGroundCleaner = r->enableGroundCleaner.value_or(true);
    s.groundCleanerIntervalSeconds = r->groundCleanerIntervalSeconds.value_or(2.0f);
    s.groundItemLifetimeSeconds = r->groundItemLifetimeSeconds.value_or(15.0f);
    s.grenadeGroundLifetimeSeconds = r->grenadeGroundLifetimeSeconds.value_or(8.0f);
    s.maxGroundItemsLimit = r->maxGroundItemsLimit.value_or(12);
    s.cleanOnRoundStart = r->cleanOnRoundStart.value_or(true);
    s.cleanOnRoundEnd = r->cleanOnRoundEnd.value_or(false);
    s.cleanDecoyProjectiles = r->cleanDecoyProjectiles.value_or(true);
    s.maxDecoyProjectilesLimit = r->maxDecoyProjectilesLimit.value_or(3);
    if (r->hasProtectedWeapons)
        s.protectedWeapons = r->protectedWeapons;

    s.notifyPlayerOnBlock = r->notifyPlayerOnBlock.value_or(true);
    s.warningCooldownSeconds = r->warningCooldownSeconds.value_or(2.0f);
    if (r->dropSpamWarningMessage.has_value())
        s.dropSpamWarningMessage = *r->dropSpamWarningMessage;
    if (r->buySpamWarningMessage.has_value())
        s.buySpamWarningMessage = *r->buySpamWarningMessage;
    if (r->adminPermission.has_value() && !TrimAscii(*r->adminPermission).empty())
        s.adminPermission = TrimAscii(*r->adminPermission);
    return s;
}

ResolvedAntiSpamSettings AntiSpamHandler::GetActiveSettings() const
{
    if (!m_host)
        return ResolvedAntiSpamSettings{};
    return ResolvedAntiSpamSettings::FromRule(m_host->ActiveRules().antiSpam);
}

void AntiSpamHandler::Initialize(IRuntimeHost* host)
{
    m_host = host;

    if (g_pSource2ModEvents)
    {
        m_roundEndHook = HOOK_GAME_EVENT(
            "round_end",
            [this](IGameEvent* e, bool post, bool& db) { return OnRoundEnd(e, post, db); },
            true);
    }

    if (g_pSource2ModCommands)
    {
        m_dropCmdHook = HOOK_CON_COMMAND("drop", [this](const Source2ModCommandContext& c, const Source2ModCommandArgs& a, bool p) {
            return OnClientDropCmd(c, a, p);
        }, false);
        m_buyCmdHook = HOOK_CON_COMMAND("buy", [this](const Source2ModCommandContext& c, const Source2ModCommandArgs& a, bool p) {
            return OnClientBuyCmd(c, a, p);
        }, false);
        m_autobuyCmdHook = HOOK_CON_COMMAND("autobuy", [this](const Source2ModCommandContext& c, const Source2ModCommandArgs& a, bool p) {
            return OnClientBuyCmd(c, a, p);
        }, false);
        m_rebuyCmdHook = HOOK_CON_COMMAND("rebuy", [this](const Source2ModCommandContext& c, const Source2ModCommandArgs& a, bool p) {
            return OnClientBuyCmd(c, a, p);
        }, false);
    }

    RestartGroundCleanerTimer(GetActiveSettings());
}

void AntiSpamHandler::Shutdown()
{
    StopGroundCleanerTimer();

    if (g_pSource2ModEvents && m_roundEndHook != 0)
    {
        g_pSource2ModEvents->UnhookGameEvent(m_roundEndHook);
        m_roundEndHook = 0;
    }

    if (g_pSource2ModCommands)
    {
        if (m_dropCmdHook != 0) { g_pSource2ModCommands->UnhookConCommand(m_dropCmdHook); m_dropCmdHook = 0; }
        if (m_buyCmdHook != 0) { g_pSource2ModCommands->UnhookConCommand(m_buyCmdHook); m_buyCmdHook = 0; }
        if (m_autobuyCmdHook != 0) { g_pSource2ModCommands->UnhookConCommand(m_autobuyCmdHook); m_autobuyCmdHook = 0; }
        if (m_rebuyCmdHook != 0) { g_pSource2ModCommands->UnhookConCommand(m_rebuyCmdHook); m_rebuyCmdHook = 0; }
    }

    m_playerStates.clear();
    m_trackedItems.clear();
    m_host = nullptr;
}

void AntiSpamHandler::OnMapRulesApplied()
{
    RestartGroundCleanerTimer(GetActiveSettings());
}

void AntiSpamHandler::CleanupForPlayer(int slot)
{
    m_playerStates.erase(slot);
}

void AntiSpamHandler::OnRoundStart()
{
    auto settings = GetActiveSettings();
    if (!settings.enabled || !settings.cleanOnRoundStart || !m_host || !g_pSource2ModScheduler)
        return;

    uint64_t epoch = m_host->MapEpoch();
    g_pSource2ModScheduler->NextFrame([this, epoch]() {
        if (!m_host || m_host->IsUnloaded() || m_host->MapEpoch() != epoch)
            return;
        int cleaned = CleanAllGroundItems();
        if (cleaned > 0)
            SOURCE2MOD_LOG("Round start: cleaned %d dropped ground item(s).\n", cleaned);
    });
}

Action AntiSpamHandler::OnRoundEnd(IGameEvent*, bool post, bool&)
{
    if (!post || !m_host || m_host->IsUnloaded())
        return Action::Ignore;

    auto settings = GetActiveSettings();
    if (!settings.enabled || !settings.cleanOnRoundEnd || !g_pSource2ModScheduler)
        return Action::Ignore;

    uint64_t epoch = m_host->MapEpoch();
    g_pSource2ModScheduler->NextFrame([this, epoch]() {
        if (!m_host || m_host->IsUnloaded() || m_host->MapEpoch() != epoch)
            return;
        CleanAllGroundItems();
    });

    return Action::Ignore;
}

void AntiSpamHandler::RestartGroundCleanerTimer(const ResolvedAntiSpamSettings& settings)
{
    StopGroundCleanerTimer();
    if (!settings.enabled || !settings.enableGroundCleaner || settings.groundCleanerIntervalSeconds <= 0.1f || !g_pSource2ModScheduler)
        return;

    m_cleanerTimer = g_pSource2ModScheduler->AddTimer(
        settings.groundCleanerIntervalSeconds,
        [this]() {
            if (m_host && !m_host->IsUnloaded())
                ScanAndCleanGround();
        },
        TIMER_FLAG_REPEAT);
}

void AntiSpamHandler::StopGroundCleanerTimer()
{
    if (g_pSource2ModScheduler && m_cleanerTimer)
    {
        g_pSource2ModScheduler->KillTimer(m_cleanerTimer);
        m_cleanerTimer = nullptr;
    }
}

float AntiSpamHandler::CurrentTime() const
{
    CGlobalVars* gv = g_pSource2ModAPI ? g_pSource2ModAPI->GetGlobalVars() : nullptr;
    return gv ? gv->curtime : 0.0f;
}

bool AntiSpamHandler::IsHoldingC4(CCSPlayerController* pPlayer)
{
    if (!pPlayer)
        return false;
    CCSPlayerPawn* pPawn = pPlayer->GetPlayerPawn();
    if (!pPawn || !pPawn->IsAlive())
        return false;
    auto* ws = static_cast<CCSPlayer_WeaponServices*>(pPawn->m_pWeaponServices());
    if (!ws)
        return false;
    CBasePlayerWeapon* pActive = ws->m_hActiveWeapon().Get();
    return pActive && pActive->GetClassname() && EqualsIgnoreCase(pActive->GetClassname(), "weapon_c4");
}

Action AntiSpamHandler::OnClientDropCmd(const Source2ModCommandContext& ctx, const Source2ModCommandArgs&, bool post)
{
    if (post || !m_host || m_host->IsUnloaded())
        return Action::Ignore;

    CPlayerSlot slot = ctx.GetPlayerSlot();
    if (!slot.IsValid())
        return Action::Ignore;

    CCSPlayerController* pPlayer = CBasePlayerController::FromSlot(slot);
    if (!pPlayer)
        return Action::Ignore;

    if (!CheckCanDrop(pPlayer))
        return Action::Supersede;
    return Action::Ignore;
}

Action AntiSpamHandler::OnClientBuyCmd(const Source2ModCommandContext& ctx, const Source2ModCommandArgs&, bool post)
{
    if (post || !m_host || m_host->IsUnloaded())
        return Action::Ignore;

    CPlayerSlot slot = ctx.GetPlayerSlot();
    if (!slot.IsValid())
        return Action::Ignore;

    CCSPlayerController* pPlayer = CBasePlayerController::FromSlot(slot);
    if (!pPlayer)
        return Action::Ignore;

    if (!CheckCanBuy(pPlayer))
        return Action::Supersede;
    return Action::Ignore;
}

bool AntiSpamHandler::CheckCanDrop(CCSPlayerController* pPlayer)
{
    if (!pPlayer || !m_host)
        return true;

    auto settings = GetActiveSettings();
    if (!settings.enabled || !settings.enableDropSpamProtection)
        return true;

    CCSPlayerPawn* pPawn = pPlayer->GetPlayerPawn();
    if (!pPawn || !pPawn->IsAlive())
        return true;

    if (settings.allowC4DropAlways && IsHoldingC4(pPlayer))
        return true;

    float now = CurrentTime();
    PlayerSpamState& state = m_playerStates[pPlayer->GetSlot()];

    if (now < state.dropBlockedUntil || (now - state.lastDropTime) < settings.dropCooldownSeconds)
    {
        m_host->Stats().dropSpamBlocked++;
        SendWarning(pPlayer, state, settings.dropSpamWarningMessage, settings);
        return false;
    }

    float minTime = now - settings.dropWindowSeconds;
    while (!state.dropHistory.empty() && state.dropHistory.front() < minTime)
        state.dropHistory.pop_front();

    if (static_cast<int>(state.dropHistory.size()) >= settings.maxDropsInWindow)
    {
        state.dropBlockedUntil = now + settings.dropPenaltySeconds;
        m_host->Stats().dropSpamBlocked++;
        SendWarning(pPlayer, state, settings.dropSpamWarningMessage, settings);
        return false;
    }

    state.lastDropTime = now;
    state.dropHistory.push_back(now);
    return true;
}

bool AntiSpamHandler::CheckCanBuy(CCSPlayerController* pPlayer)
{
    if (!pPlayer || !m_host)
        return true;

    auto settings = GetActiveSettings();
    if (!settings.enabled || !settings.enableBuySpamProtection)
        return true;

    CCSPlayerPawn* pPawn = pPlayer->GetPlayerPawn();
    if (!pPawn || !pPawn->IsAlive())
        return true;

    float now = CurrentTime();
    PlayerSpamState& state = m_playerStates[pPlayer->GetSlot()];

    if (now < state.buyBlockedUntil || (now - state.lastBuyTime) < settings.buyCooldownSeconds)
    {
        m_host->Stats().buySpamBlocked++;
        SendWarning(pPlayer, state, settings.buySpamWarningMessage, settings);
        return false;
    }

    float minTime = now - settings.buyWindowSeconds;
    while (!state.buyHistory.empty() && state.buyHistory.front() < minTime)
        state.buyHistory.pop_front();

    if (static_cast<int>(state.buyHistory.size()) >= settings.maxBuysInWindow)
    {
        state.buyBlockedUntil = now + settings.buyPenaltySeconds;
        m_host->Stats().buySpamBlocked++;
        SendWarning(pPlayer, state, settings.buySpamWarningMessage, settings);
        return false;
    }

    state.lastBuyTime = now;
    state.buyHistory.push_back(now);
    return true;
}

void AntiSpamHandler::SendWarning(CCSPlayerController* pPlayer, PlayerSpamState& state, const std::string& msg, const ResolvedAntiSpamSettings& settings)
{
    if (!settings.notifyPlayerOnBlock || msg.empty() || !m_host || !pPlayer || pPlayer->IsBot())
        return;

    float now = CurrentTime();
    if ((now - state.lastWarningTime) >= settings.warningCooldownSeconds)
    {
        state.lastWarningTime = now;
        m_host->SendChatFormatted(pPlayer, m_host->GetPrefix() + msg);
    }
}

bool AntiSpamHandler::IsDroppedGroundWeapon(
    bool isDecoyProj,
    bool hasValidOwner,
    bool hasPrevOwner,
    int dropTick,
    float droppedAtTime,
    bool wasActiveWhenDropped)
{
    if (hasValidOwner)
        return false;
    if (isDecoyProj)
        return true;
    return hasPrevOwner || dropTick > 0 || droppedAtTime > 0.0f || wasActiveWhenDropped;
}

bool AntiSpamHandler::IsGrenadeName(std::string_view name)
{
    std::string lower = ToLowerAscii(name);
    return lower.find("grenade") != std::string::npos ||
           lower.find("molotov") != std::string::npos ||
           lower.find("flashbang") != std::string::npos ||
           lower.find("decoy") != std::string::npos;
}

void AntiSpamHandler::ScanAndCleanGround()
{
    auto settings = GetActiveSettings();
    if (!settings.enabled || !settings.enableGroundCleaner || !g_pSource2ModEntities || !m_host)
        return;

    CGameEntitySystem* pEntSys = g_pSource2ModAPI->GetEntitySystem();
    if (!pEntSys)
        return;

    float now = CurrentTime();
    std::set<std::string> protectedSet;
    protectedSet.insert("weapon_c4");
    for (const auto& w : settings.protectedWeapons)
    {
        std::string t = ToLowerAscii(TrimAscii(w));
        if (!t.empty())
            protectedSet.insert(std::move(t));
    }

    std::set<int> heldIndices;
    if (CGlobalVars* gv = g_pSource2ModAPI->GetGlobalVars())
    {
        for (int i = 0; i < gv->maxClients; ++i)
        {
            CCSPlayerController* pc = CBasePlayerController::FromSlot(i);
            if (!pc || !pc->IsConnected()) continue;
            CCSPlayerPawn* pawn = pc->GetPlayerPawn();
            if (!pawn) continue;
            auto* ws = static_cast<CCSPlayer_WeaponServices*>(pawn->m_pWeaponServices());
            if (!ws) continue;
            auto& weapons = ws->m_hMyWeapons();
            for (int j = 0; j < weapons.Count(); ++j)
            {
                if (CBasePlayerWeapon* w = weapons[j].Get())
                    heldIndices.insert(w->GetIndex());
            }
        }
    }

    struct FoundGround
    {
        CBaseEntity* ent = nullptr;
        bool isGrenade = false;
        bool isDecoyProj = false;
    };
    std::map<int, FoundGround> currentGround;

    for (CEntityIdentity* pIdent = pEntSys->m_EntityList.m_pFirstActiveEntity; pIdent != nullptr; pIdent = pIdent->m_pNext)
    {
        CBaseEntity* pEnt = reinterpret_cast<CBaseEntity*>(pIdent->m_pInstance);
        if (!pEnt)
            continue;
        int idx = pEnt->GetIndex();
        const char* rawName = pEnt->GetClassname();
        if (!rawName || rawName[0] == '\0')
            continue;

        std::string lowerName = ToLowerAscii(rawName);
        if (protectedSet.count(lowerName) > 0)
            continue;

        bool isWeapon = StartsWithIgnoreCase(lowerName, "weapon_");
        bool isDecoyProj = settings.cleanDecoyProjectiles && (lowerName == "decoy_projectile");
        if (!isWeapon && !isDecoyProj)
            continue;

        if (heldIndices.count(idx) > 0)
            continue;

        bool hasValidOwner = (pEnt->m_hOwnerEntity().Get() != nullptr);
        bool hasPrevOwner = false;
        int dropTick = 0;
        float droppedAtTime = 0.0f;
        bool wasActiveWhenDropped = false;

        if (isWeapon)
        {
            auto* pWep = reinterpret_cast<CCSWeaponBase*>(pEnt);
            hasPrevOwner = (pWep->m_hPrevOwner().Get() != nullptr);
            dropTick = pWep->m_nDropTick();
            droppedAtTime = pWep->m_flDroppedAtTime();
            wasActiveWhenDropped = pWep->m_bWasActiveWeaponWhenDropped();
        }

        if (!IsDroppedGroundWeapon(isDecoyProj, hasValidOwner, hasPrevOwner, dropTick, droppedAtTime, wasActiveWhenDropped))
            continue;

        bool isGrenade = isDecoyProj || IsGrenadeName(lowerName);
        currentGround[idx] = {pEnt, isGrenade, isDecoyProj};
    }

    for (auto it = m_trackedItems.begin(); it != m_trackedItems.end();)
    {
        if (currentGround.find(it->first) == currentGround.end())
            it = m_trackedItems.erase(it);
        else
            ++it;
    }

    for (const auto& kv : currentGround)
    {
        if (m_trackedItems.find(kv.first) == m_trackedItems.end())
        {
            m_trackedItems[kv.first] = {kv.first, now, kv.second.isGrenade, kv.second.isDecoyProj};
        }
    }

    auto removeByIdx = [&](int idx, bool isDecoy) {
        auto it = currentGround.find(idx);
        if (it != currentGround.end() && it->second.ent)
        {
            it->second.ent->Remove(HookChain::Run);
            if (isDecoy) m_host->Stats().decoyProjectilesCleaned++;
            else m_host->Stats().groundItemsCleaned++;
        }
        m_trackedItems.erase(idx);
    };

    if (settings.maxDecoyProjectilesLimit > 0)
    {
        std::vector<GroundItemTracker> decoys;
        for (const auto& kv : m_trackedItems)
        {
            if (kv.second.isDecoyProjectile)
                decoys.push_back(kv.second);
        }
        std::sort(decoys.begin(), decoys.end(), [](const GroundItemTracker& a, const GroundItemTracker& b) {
            return a.firstSeenTime < b.firstSeenTime;
        });
        int excess = static_cast<int>(decoys.size()) - settings.maxDecoyProjectilesLimit;
        for (int i = 0; i < excess; ++i)
            removeByIdx(decoys[i].entityIndex, true);
    }

    if (settings.maxGroundItemsLimit > 0 && static_cast<int>(m_trackedItems.size()) > settings.maxGroundItemsLimit)
    {
        std::vector<GroundItemTracker> allItems;
        for (const auto& kv : m_trackedItems)
            allItems.push_back(kv.second);
        std::sort(allItems.begin(), allItems.end(), [](const GroundItemTracker& a, const GroundItemTracker& b) {
            return a.firstSeenTime < b.firstSeenTime;
        });
        int excess = static_cast<int>(m_trackedItems.size()) - settings.maxGroundItemsLimit;
        for (int i = 0; i < excess; ++i)
            removeByIdx(allItems[i].entityIndex, allItems[i].isDecoyProjectile);
    }

    std::vector<std::pair<int, bool>> expired;
    for (const auto& kv : m_trackedItems)
    {
        float maxLife = kv.second.isGrenade ? settings.grenadeGroundLifetimeSeconds : settings.groundItemLifetimeSeconds;
        if (maxLife > 0.0f && (now - kv.second.firstSeenTime) >= maxLife)
            expired.emplace_back(kv.first, kv.second.isDecoyProjectile);
    }
    for (const auto& item : expired)
        removeByIdx(item.first, item.second);
}

int AntiSpamHandler::CleanAllGroundItems()
{
    auto settings = GetActiveSettings();
    CGameEntitySystem* pEntSys = g_pSource2ModAPI ? g_pSource2ModAPI->GetEntitySystem() : nullptr;
    if (!pEntSys || !m_host)
        return 0;

    std::set<std::string> protectedSet;
    protectedSet.insert("weapon_c4");
    for (const auto& w : settings.protectedWeapons)
    {
        std::string t = ToLowerAscii(TrimAscii(w));
        if (!t.empty())
            protectedSet.insert(std::move(t));
    }

    std::set<int> heldIndices;
    if (CGlobalVars* gv = g_pSource2ModAPI->GetGlobalVars())
    {
        for (int i = 0; i < gv->maxClients; ++i)
        {
            CCSPlayerController* pc = CBasePlayerController::FromSlot(i);
            if (!pc || !pc->IsConnected()) continue;
            CCSPlayerPawn* pawn = pc->GetPlayerPawn();
            if (!pawn) continue;
            auto* ws = static_cast<CCSPlayer_WeaponServices*>(pawn->m_pWeaponServices());
            if (!ws) continue;
            auto& weapons = ws->m_hMyWeapons();
            for (int j = 0; j < weapons.Count(); ++j)
            {
                if (CBasePlayerWeapon* w = weapons[j].Get())
                    heldIndices.insert(w->GetIndex());
            }
        }
    }

    std::vector<std::pair<CBaseEntity*, bool>> toRemove;
    for (CEntityIdentity* pIdent = pEntSys->m_EntityList.m_pFirstActiveEntity; pIdent != nullptr; pIdent = pIdent->m_pNext)
    {
        CBaseEntity* pEnt = reinterpret_cast<CBaseEntity*>(pIdent->m_pInstance);
        if (!pEnt)
            continue;
        int idx = pEnt->GetIndex();
        const char* rawName = pEnt->GetClassname();
        if (!rawName || rawName[0] == '\0')
            continue;

        std::string lowerName = ToLowerAscii(rawName);
        if (protectedSet.count(lowerName) > 0)
            continue;

        bool isWeapon = StartsWithIgnoreCase(lowerName, "weapon_");
        bool isDecoyProj = settings.cleanDecoyProjectiles && (lowerName == "decoy_projectile");
        if (!isWeapon && !isDecoyProj)
            continue;
        if (heldIndices.count(idx) > 0)
            continue;

        bool hasValidOwner = (pEnt->m_hOwnerEntity().Get() != nullptr);
        bool hasPrevOwner = false;
        int dropTick = 0;
        float droppedAtTime = 0.0f;
        bool wasActiveWhenDropped = false;

        if (isWeapon)
        {
            auto* pWep = reinterpret_cast<CCSWeaponBase*>(pEnt);
            hasPrevOwner = (pWep->m_hPrevOwner().Get() != nullptr);
            dropTick = pWep->m_nDropTick();
            droppedAtTime = pWep->m_flDroppedAtTime();
            wasActiveWhenDropped = pWep->m_bWasActiveWeaponWhenDropped();
        }

        if (!IsDroppedGroundWeapon(isDecoyProj, hasValidOwner, hasPrevOwner, dropTick, droppedAtTime, wasActiveWhenDropped))
            continue;

        toRemove.emplace_back(pEnt, isDecoyProj);
    }

    int deletedCount = 0;
    for (auto& pair : toRemove)
    {
        pair.first->Remove(HookChain::Run);
        ++deletedCount;
        if (pair.second) m_host->Stats().decoyProjectilesCleaned++;
        else m_host->Stats().groundItemsCleaned++;
    }

    m_trackedItems.clear();
    return deletedCount;
}

} // namespace sourcesystem
