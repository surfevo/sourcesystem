#include "features/utility_handler.h"
#include "core/jsonc.h"
#include "core/map_rule_resolver.h"

#include <source2mod/ISource2ModPlugin.h>
#include <source2mod/ISource2ModScheduler.h>
#include <source2mod/sdk/schema/classes/CCSPlayerController.h>
#include <source2mod/sdk/schema/classes/CCSPlayerPawn.h>
#include <source2mod/sdk/schema/classes/CCSPlayer_ItemServices.h>
#include <source2mod/sdk/schema/classes/CSmokeGrenadeProjectile.h>

#include <algorithm>
#include <cmath>

SOURCE2MOD_GLOBALVARS();

namespace sourcesystem
{

void UtilityHandler::Initialize(IRuntimeHost* host)
{
    m_host = host;
    if (g_pSource2ModEvents)
    {
        m_blindHook = HOOK_GAME_EVENT(
            "player_blind",
            [this](IGameEvent* e, bool post, bool& db) { return OnPlayerBlind(e, post, db); },
            true);
        m_grenadeHook = HOOK_GAME_EVENT(
            "grenade_thrown",
            [this](IGameEvent* e, bool post, bool& db) { return OnGrenadeThrown(e, post, db); },
            true);
    }
}

void UtilityHandler::Shutdown()
{
    if (g_pSource2ModEvents)
    {
        if (m_blindHook != 0) { g_pSource2ModEvents->UnhookGameEvent(m_blindHook); m_blindHook = 0; }
        if (m_grenadeHook != 0) { g_pSource2ModEvents->UnhookGameEvent(m_grenadeHook); m_grenadeHook = 0; }
    }
    m_host = nullptr;
}

Action UtilityHandler::OnPlayerBlind(IGameEvent* pEvent, bool post, bool&)
{
    if (!post || !pEvent || !m_host || m_host->IsUnloaded())
        return Action::Ignore;

    const auto& utilOpt = m_host->ActiveRules().utility;
    if (!utilOpt.has_value() || utilOpt->enabled == false)
        return Action::Ignore;

    const auto& util = *utilOpt;
    auto* pVictimCtrl = static_cast<CCSPlayerController*>(pEvent->GetPlayerController("userid"));
    CCSPlayerPawn* pVictimPawn = pVictimCtrl ? pVictimCtrl->GetPlayerPawn() : nullptr;
    if (!pVictimPawn)
        return Action::Ignore;

    auto* pAttackerCtrl = static_cast<CCSPlayerController*>(pEvent->GetPlayerController("attacker"));
    bool isSelf = (pAttackerCtrl && pVictimCtrl && pAttackerCtrl->GetIndex() == pVictimCtrl->GetIndex());
    int attackerTeam = pAttackerCtrl ? static_cast<int>(pAttackerCtrl->GetTeam()) : TeamConst::None;
    int victimTeam = static_cast<int>(pVictimPawn->GetTeam());
    bool isTeammate = !isSelf && pAttackerCtrl &&
                      (attackerTeam == TeamConst::T || attackerTeam == TeamConst::CT) &&
                      attackerTeam == victimTeam;

    if ((isSelf && util.noSelfFlash == true) || (isTeammate && util.noTeamFlash == true))
    {
        pVictimPawn->m_flFlashDuration = 0.0f;
        pVictimPawn->m_flFlashMaxAlpha = 0.0f;
        return Action::Ignore;
    }

    if (util.flashDurationMultiplier.has_value() && std::fabs(*util.flashDurationMultiplier - 1.0f) > 0.001f)
    {
        pVictimPawn->m_flFlashDuration = std::max(0.0f, pVictimPawn->m_flFlashDuration() * (*util.flashDurationMultiplier));
    }

    return Action::Ignore;
}

Action UtilityHandler::OnGrenadeThrown(IGameEvent* pEvent, bool post, bool&)
{
    if (!post || !pEvent || !m_host || m_host->IsUnloaded())
        return Action::Ignore;

    const auto& utilOpt = m_host->ActiveRules().utility;
    if (!utilOpt.has_value() || utilOpt->enabled == false ||
        !utilOpt->refillGrenadesAfterSeconds.has_value() || *utilOpt->refillGrenadesAfterSeconds < 0.0f)
    {
        return Action::Ignore;
    }

    const auto& util = *utilOpt;
    const char* rawPtr = pEvent->GetString("weapon");
    std::string raw = rawPtr ? TrimAscii(rawPtr) : "";
    if (raw.empty())
        return Action::Ignore;

    std::string classname = StartsWithIgnoreCase(raw, "weapon_") ? raw : ("weapon_" + raw);
    if (!util.refillGrenadesList.empty())
    {
        bool matched = false;
        for (const auto& entry : util.refillGrenadesList)
        {
            if (EqualsIgnoreCase(entry, classname) || EqualsIgnoreCase(entry, raw))
            {
                matched = true;
                break;
            }
        }
        if (!matched)
            return Action::Ignore;
    }

    auto* pPlayer = static_cast<CCSPlayerController*>(pEvent->GetPlayerController("userid"));
    if (!pPlayer)
        return Action::Ignore;

    CCSPlayerPawn* pPawn = pPlayer->GetPlayerPawn();
    if (!pPawn || !pPawn->IsAlive())
        return Action::Ignore;

    CHandle<CCSPlayerController> handle = pPlayer->GetHandle();
    uint64_t epoch = m_host->MapEpoch();
    float delay = std::max(0.05f, *util.refillGrenadesAfterSeconds);

    if (g_pSource2ModScheduler)
    {
        g_pSource2ModScheduler->AddTimer(delay, [this, handle, epoch, classname]() {
            if (!m_host || m_host->IsUnloaded() || m_host->MapEpoch() != epoch)
                return;
            CCSPlayerController* pCurrent = handle.Get();
            if (!pCurrent || !pCurrent->IsConnected())
                return;
            CCSPlayerPawn* pCurPawn = pCurrent->GetPlayerPawn();
            if (!pCurPawn || !pCurPawn->IsAlive())
                return;
            auto* items = static_cast<CCSPlayer_ItemServices*>(pCurPawn->m_pItemServices());
            if (!items)
                return;
            m_host->GiveItemWithBypass(items, classname.c_str());
            m_host->Stats().grenadeRefills++;
        });
    }

    return Action::Ignore;
}

void UtilityHandler::OnEntitySpawned(CEntityInstance* pEntity)
{
    if (!m_host || m_host->IsUnloaded() || !pEntity)
        return;

    const char* dn = pEntity->GetClassname();
    if (!dn || !EqualsIgnoreCase(dn, "smokegrenade_projectile"))
        return;

    const auto& rules = m_host->ActiveRules();
    std::string smokeSpec;
    if (const WeaponRule* smokeRule = rules.FindWeaponRule("weapon_smokegrenade");
        smokeRule && smokeRule->enabled != false && smokeRule->smokeColor.has_value() && !smokeRule->smokeColor->empty())
    {
        smokeSpec = *smokeRule->smokeColor;
    }
    else if (rules.utility.has_value() && rules.utility->enabled != false &&
             rules.utility->smokeColor.has_value() && !rules.utility->smokeColor->empty())
    {
        smokeSpec = *rules.utility->smokeColor;
    }

    if (smokeSpec.empty())
        return;

    auto* pSmoke = reinterpret_cast<CSmokeGrenadeProjectile*>(pEntity);
    CHandle<CSmokeGrenadeProjectile> handle = pSmoke->GetHandle();
    uint64_t epoch = m_host->MapEpoch();

    if (g_pSource2ModScheduler)
    {
        g_pSource2ModScheduler->NextFrame([this, handle, epoch, smokeSpec]() {
            if (!m_host || m_host->IsUnloaded() || m_host->MapEpoch() != epoch)
                return;
            CSmokeGrenadeProjectile* pCur = handle.Get();
            if (!pCur)
                return;
            CBaseEntity* pOwner = pCur->m_hOwnerEntity().Get();
            int ownerTeam = pOwner ? static_cast<int>(pOwner->GetTeam()) : TeamConst::None;
            RgbColor rgb{};
            if (MapRuleResolver::TryParseColorRgb(smokeSpec, ownerTeam, rgb))
                pCur->m_vSmokeColor = Vector(rgb.r, rgb.g, rgb.b);
        });
    }
}

} // namespace sourcesystem
