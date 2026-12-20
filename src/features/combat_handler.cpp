#include "features/combat_handler.h"
#include "core/jsonc.h"
#include "core/map_rule_resolver.h"
#include "core/weapon_catalog.h"
#include "ICustomhudManager.h"

#include <source2mod/ISource2ModApi.h>
#include <source2mod/ISource2ModPlugin.h>
#include <source2mod/ISource2ModScheduler.h>
#include <source2mod/sdk/game/shared/takedamageinfo.h>
#include <source2mod/sdk/schema/classes/CBaseEntity.h>
#include <source2mod/sdk/schema/classes/CBasePlayerWeapon.h>
#include <source2mod/sdk/schema/classes/CCSPlayerController.h>
#include <source2mod/sdk/schema/classes/CCSPlayerPawn.h>
#include <source2mod/sdk/schema/classes/CCSPlayer_WeaponServices.h>
#include <source2mod/sdk/schema/classes/CCSWeaponBaseVData.h>

#include <algorithm>
#include <cmath>
#include <cstring>

SOURCE2MOD_GLOBALVARS();

namespace sourcesystem
{

void CombatHandler::Initialize(IRuntimeHost* host)
{
    m_host = host;

    if (g_pSource2ModHooks)
    {
        m_takeDamageHook = g_pSource2ModHooks->Hook(
            HookPoint::TakeDamage,
            HookTarget::Class("CCSPlayerPawn"),
            [this](TakeDamageContext& ctx, bool post) { return OnTakeDamagePre(ctx, post); },
            false);
    }

    if (g_pSource2ModEvents)
    {
        m_weaponFireHook = HOOK_GAME_EVENT(
            "weapon_fire",
            [this](IGameEvent* e, bool post, bool& db) { return OnWeaponFire(e, post, db); },
            true);

        m_playerDeathHook = HOOK_GAME_EVENT(
            "player_death",
            [this](IGameEvent* e, bool post, bool& db) { return OnPlayerDeath(e, post, db); },
            true);
    }
}

void CombatHandler::Shutdown()
{
    if (g_pSource2ModHooks && m_takeDamageHook != 0)
    {
        g_pSource2ModHooks->Unhook(m_takeDamageHook);
        m_takeDamageHook = 0;
    }
    if (g_pSource2ModEvents)
    {
        if (m_weaponFireHook != 0)
        {
            g_pSource2ModEvents->UnhookGameEvent(m_weaponFireHook);
            m_weaponFireHook = 0;
        }
        if (m_playerDeathHook != 0)
        {
            g_pSource2ModEvents->UnhookGameEvent(m_playerDeathHook);
            m_playerDeathHook = 0;
        }
    }
    m_killStreaks.clear();
    m_host = nullptr;
}

void CombatHandler::ClearKillStreaks()
{
    m_killStreaks.clear();
}

void CombatHandler::OnEntitySpawned(CEntityInstance* pEntity)
{
    if (!m_host || m_host->IsUnloaded() || !pEntity)
        return;

    const char* rawDesigner = pEntity->GetClassname();
    if (!rawDesigner || !StartsWithIgnoreCase(rawDesigner, "weapon_"))
        return;

    const auto& rules = m_host->ActiveRules();
    if (rules.weaponDatas.empty())
        return;

    auto* pWeapon = reinterpret_cast<CBasePlayerWeapon*>(pEntity);
    std::string weaponName = m_host->ResolveWeaponClassname(pWeapon);
    if (weaponName.empty())
        weaponName = rawDesigner;

    const WeaponRule* rule = rules.FindWeaponRule(weaponName);
    if (!rule || rule->enabled == false)
        return;

    if (!rule->clip.has_value() && !rule->ammo.has_value())
        return;

    std::optional<int> clipOverride = rule->clip;
    std::optional<int> ammoOverride = rule->ammo;
    CHandle<CBasePlayerWeapon> handle = pWeapon->GetHandle();
    uint64_t epoch = m_host->MapEpoch();

    if (g_pSource2ModScheduler)
    {
        g_pSource2ModScheduler->NextFrame([this, handle, epoch, clipOverride, ammoOverride]() {
            if (!m_host || m_host->IsUnloaded() || m_host->MapEpoch() != epoch)
                return;

            CBasePlayerWeapon* pSpawned = handle.Get();
            if (!pSpawned)
                return;

            if (clipOverride.has_value())
                pSpawned->m_iClip1 = *clipOverride;

            if (ammoOverride.has_value())
            {
                pSpawned->m_pReserveAmmo()[0] = *ammoOverride;
                schema::SetStateChanged(pSpawned, "CBasePlayerWeapon", "m_pReserveAmmo");
            }
        });
    }
}

std::string CombatHandler::ResolveDamageWeaponName(CTakeDamageInfo* pInfo) const
{
    if (!pInfo)
        return {};

    if (CBaseEntity* pAbility = pInfo->m_hAbility().Get())
    {
        const char* dn = pAbility->GetClassname();
        if (dn && StartsWithIgnoreCase(dn, "weapon_"))
            return m_host->ResolveWeaponClassname(reinterpret_cast<CBasePlayerWeapon*>(pAbility));
    }

    if (CBaseEntity* pInflictor = pInfo->m_hInflictor().Get())
    {
        const char* dn = pInflictor->GetClassname();
        if (dn)
        {
            if (StartsWithIgnoreCase(dn, "weapon_"))
                return m_host->ResolveWeaponClassname(reinterpret_cast<CBasePlayerWeapon*>(pInflictor));
            if (EqualsIgnoreCase(dn, "hegrenade_projectile")) return "weapon_hegrenade";
            if (EqualsIgnoreCase(dn, "flashbang_projectile")) return "weapon_flashbang";
            if (EqualsIgnoreCase(dn, "smokegrenade_projectile")) return "weapon_smokegrenade";
            if (EqualsIgnoreCase(dn, "decoy_projectile")) return "weapon_decoy";
            if (EqualsIgnoreCase(dn, "molotov_projectile")) return "weapon_molotov";
            if (EqualsIgnoreCase(dn, "incgrenade_projectile") || EqualsIgnoreCase(dn, "inferno")) return "weapon_incgrenade";
        }
    }

    return {};
}

HookReturn<std::int64_t> CombatHandler::OnTakeDamagePre(TakeDamageContext& ctx, bool post)
{
    if (post || !m_host || m_host->IsUnloaded() || !ctx.entity || !ctx.info)
        return Action::Ignore;

    const auto& rules = m_host->ActiveRules();
    const PlayerRule* playerRule = (rules.player.has_value() && rules.player->enabled != false) ? &(*rules.player) : nullptr;
    if (rules.weaponDatas.empty() && !playerRule)
        return Action::Ignore;

    CCSPlayerPawn* pVictimPawn = ctx.entity->IsPlayerPawn();
    if (!pVictimPawn)
        return Action::Ignore;

    bool isFallDamage = (ctx.info->m_bitsDamageType() & DMG_FALL) != 0;

    CBaseEntity* pAttackerEnt = ctx.info->m_hAttacker().Get();
    CCSPlayerPawn* pAttackerPawn = pAttackerEnt ? pAttackerEnt->IsPlayerPawn() : nullptr;

    bool isSelfDamage = (pAttackerPawn != nullptr && pAttackerPawn->GetIndex() == pVictimPawn->GetIndex());
    int victimTeam = static_cast<int>(pVictimPawn->GetTeam());
    int attackerTeam = pAttackerPawn ? static_cast<int>(pAttackerPawn->GetTeam()) : TeamConst::None;
    bool isTeammate = !isSelfDamage && pAttackerPawn != nullptr &&
                      (attackerTeam == TeamConst::T || attackerTeam == TeamConst::CT) &&
                      attackerTeam == victimTeam;
    bool attackerIsScoped = pAttackerPawn ? pAttackerPawn->m_bIsScoped() : false;

    float distanceMeters = 0.0f;
    if (pAttackerPawn)
    {
        Vector aPos = pAttackerPawn->GetAbsOrigin();
        Vector vPos = pVictimPawn->GetAbsOrigin();
        float dx = aPos.x - vPos.x;
        float dy = aPos.y - vPos.y;
        float dz = aPos.z - vPos.z;
        distanceMeters = std::sqrt((dx * dx) + (dy * dy) + (dz * dz)) / 52.4934f;
    }

    const WeaponRule* weaponRule = nullptr;
    if (!isFallDamage)
    {
        std::string weaponName = ResolveDamageWeaponName(ctx.info);
        if (!weaponName.empty())
        {
            if (const WeaponRule* found = rules.FindWeaponRule(weaponName))
            {
                MatchContext mc = m_host->GetMatchContext();
                int evalTeam = (attackerTeam != TeamConst::None) ? attackerTeam : victimTeam;
                if (MapRuleResolver::IsRuleActiveForContext(*found, evalTeam, mc.isWarmup, mc.roundNumber, mc.isPistolRound))
                    weaponRule = found;
            }
        }
    }

    if (!weaponRule && !playerRule)
        return Action::Ignore;

    float origDmg = ctx.info->m_flDamage();
    int hitGroup = static_cast<int>(ctx.info->GetHitGroup());
    auto eval = MapRuleResolver::EvaluateWeaponDamage(
        weaponRule,
        playerRule,
        origDmg,
        hitGroup,
        isSelfDamage,
        isTeammate,
        attackerIsScoped,
        distanceMeters,
        isFallDamage);

    if (eval.block)
    {
        m_host->Stats().damageBlocked++;
        ctx.result = 0;
        return Action::Supersede;
    }

    if (std::fabs(eval.newDamage - origDmg) > 0.0001f)
    {
        m_host->Stats().damageModified++;
        ctx.info->m_flDamage = eval.newDamage;
        ctx.info->m_flOriginalDamage = eval.newDamage;
        ctx.info->m_flTotalledDamage = eval.newDamage;
    }

    if (weaponRule && weaponRule->disableTagging == true)
    {
        CHandle<CCSPlayerPawn> victimHandle = pVictimPawn->GetHandle();
        uint64_t epoch = m_host->MapEpoch();
        if (g_pSource2ModScheduler)
        {
            g_pSource2ModScheduler->NextFrame([this, victimHandle, epoch]() {
                if (!m_host || m_host->IsUnloaded() || m_host->MapEpoch() != epoch)
                    return;
                if (CCSPlayerPawn* pCurrent = victimHandle.Get())
                    pCurrent->m_flVelocityModifier = 1.0f;
            });
        }
    }

    return Action::Ignore;
}

Action CombatHandler::OnWeaponFire(IGameEvent* pEvent, bool post, bool&)
{
    if (!post || !pEvent || !m_host || m_host->IsUnloaded())
        return Action::Ignore;

    const auto& rules = m_host->ActiveRules();
    if (rules.weaponDatas.empty())
        return Action::Ignore;

    auto* pPlayer = static_cast<CCSPlayerController*>(pEvent->GetPlayerController("userid"));
    if (!pPlayer)
        return Action::Ignore;

    CCSPlayerPawn* pPawn = pPlayer->GetPlayerPawn();
    if (!pPawn || !pPawn->IsAlive())
        return Action::Ignore;

    auto* pWs = static_cast<CCSPlayer_WeaponServices*>(pPawn->m_pWeaponServices());
    if (!pWs)
        return Action::Ignore;

    CBasePlayerWeapon* pActive = pWs->m_hActiveWeapon().Get();
    if (!pActive)
        return Action::Ignore;

    std::string weaponName = m_host->ResolveWeaponClassname(pActive);
    const WeaponRule* rule = rules.FindWeaponRule(weaponName);
    if (!rule)
        return Action::Ignore;

    MatchContext mc = m_host->GetMatchContext();
    if (!MapRuleResolver::IsRuleActiveForContext(*rule, static_cast<int>(pPlayer->GetTeam()), mc.isWarmup, mc.roundNumber, mc.isPistolRound))
        return Action::Ignore;

    CCSWeaponBaseVData* pVData = pActive->GetWeaponVData();

    if (rule->unlimitedClip == true)
    {
        int maxClip = std::max(pVData ? pVData->m_iMaxClip1() : 0, pActive->m_iClip1());
        if (pActive->m_iClip1() <= maxClip)
            pActive->m_iClip1 = pActive->m_iClip1() + 1;
    }

    if (rule->unlimitedAmmo == true)
    {
        int defaultMaxReserve = pVData ? pVData->m_nPrimaryReserveAmmoMax() : 30;
        int minHealthy = std::max(rule->ammo.value_or(defaultMaxReserve), std::max(pVData ? pVData->m_iMaxClip1() : 1, 1));
        if (pActive->m_pReserveAmmo()[0] < minHealthy)
        {
            pActive->m_pReserveAmmo()[0] = minHealthy;
            schema::SetStateChanged(pActive, "CBasePlayerWeapon", "m_pReserveAmmo");
        }
    }

    if (rule->reloadAfterShoot == true && g_pSource2ModScheduler)
    {
        auto& weapons = pWs->m_hMyWeapons();
        CBasePlayerWeapon* pOther = nullptr;
        for (int i = 0; i < weapons.Count(); ++i)
        {
            CBasePlayerWeapon* w = weapons[i].Get();
            if (w && w->GetIndex() != pActive->GetIndex())
            {
                pOther = w;
                break;
            }
        }

        if (pOther)
        {
            CHandle<CCSPlayerController> pHandle = pPlayer->GetHandle();
            CHandle<CBasePlayerWeapon> activeHandle = pActive->GetHandle();
            CHandle<CBasePlayerWeapon> otherHandle = pOther->GetHandle();
            uint64_t epoch = m_host->MapEpoch();

            g_pSource2ModScheduler->AddTimer(0.1f, [this, pHandle, otherHandle, epoch]() {
                if (!m_host || m_host->IsUnloaded() || m_host->MapEpoch() != epoch) return;
                CCSPlayerController* pc = pHandle.Get();
                CBasePlayerWeapon* w = otherHandle.Get();
                if (!pc || !w) return;
                CCSPlayerPawn* pawn = pc->GetPlayerPawn();
                if (!pawn || !pawn->IsAlive()) return;
                if (auto* ws = static_cast<CCSPlayer_WeaponServices*>(pawn->m_pWeaponServices()))
                    ws->SelectItem(w, 0, HookChain::Run);
            });

            g_pSource2ModScheduler->AddTimer(0.2f, [this, pHandle, activeHandle, epoch]() {
                if (!m_host || m_host->IsUnloaded() || m_host->MapEpoch() != epoch) return;
                CCSPlayerController* pc = pHandle.Get();
                CBasePlayerWeapon* w = activeHandle.Get();
                if (!pc || !w) return;
                CCSPlayerPawn* pawn = pc->GetPlayerPawn();
                if (!pawn || !pawn->IsAlive()) return;
                if (auto* ws = static_cast<CCSPlayer_WeaponServices*>(pawn->m_pWeaponServices()))
                    ws->SelectItem(w, 0, HookChain::Run);
            });
        }
    }

    return Action::Ignore;
}

Action CombatHandler::OnPlayerDeath(IGameEvent* pEvent, bool post, bool&)
{
    if (!post || !pEvent || !m_host || m_host->IsUnloaded())
        return Action::Ignore;

    auto* pVictim = static_cast<CCSPlayerController*>(pEvent->GetPlayerController("userid"));
    if (pVictim)
        m_killStreaks.erase(pVictim->GetSteamID() != 0 ? pVictim->GetSteamID() : static_cast<uint64_t>(pVictim->GetSlot() + 1));

    auto* pAttacker = static_cast<CCSPlayerController*>(pEvent->GetPlayerController("attacker"));
    if (!pAttacker || (pVictim && pAttacker->GetIndex() == pVictim->GetIndex()))
        return Action::Ignore;

    CCSPlayerPawn* pPawn = pAttacker->GetPlayerPawn();
    if (!pPawn || !pPawn->IsAlive())
        return Action::Ignore;

    const char* rawWeapon = pEvent->GetString("weapon");
    std::string weaponName = rawWeapon ? TrimAscii(rawWeapon) : "";
    if (!weaponName.empty() && !StartsWithIgnoreCase(weaponName, "weapon_"))
        weaponName = "weapon_" + weaponName;

    const auto& rules = m_host->ActiveRules();
    const WeaponRule* weaponRule = nullptr;
    if (!weaponName.empty())
    {
        if (const WeaponRule* found = rules.FindWeaponRule(weaponName))
        {
            MatchContext mc = m_host->GetMatchContext();
            if (MapRuleResolver::IsRuleActiveForContext(*found, static_cast<int>(pAttacker->GetTeam()), mc.isWarmup, mc.roundNumber, mc.isPistolRound))
                weaponRule = found;
        }
    }

    const PlayerRule* playerRule = (rules.player.has_value() && rules.player->enabled != false) ? &(*rules.player) : nullptr;
    if (!weaponRule && !playerRule)
        return Action::Ignore;

    bool headshot = pEvent->GetBool("headshot");
    bool hsOnlyRefill = (weaponRule && weaponRule->refillOnHeadshotOnly.has_value())
                            ? *weaponRule->refillOnHeadshotOnly
                            : (playerRule ? playerRule->refillOnHeadshotOnly.value_or(false) : false);
    bool refillClip = (weaponRule && weaponRule->refillClipOnKill.has_value())
                          ? *weaponRule->refillClipOnKill
                          : (playerRule ? playerRule->refillClipOnKill.value_or(false) : false);
    bool refillAmmo = (weaponRule && weaponRule->refillAmmoOnKill.has_value())
                          ? *weaponRule->refillAmmoOnKill
                          : (playerRule ? playerRule->refillAmmoOnKill.value_or(false) : false);

    bool rewarded = false;
    if ((refillClip || refillAmmo) && (!hsOnlyRefill || headshot))
    {
        if (auto* ws = static_cast<CCSPlayer_WeaponServices*>(pPawn->m_pWeaponServices()))
        {
            if (CBasePlayerWeapon* pActive = ws->m_hActiveWeapon().Get())
            {
                CCSWeaponBaseVData* pVData = pActive->GetWeaponVData();
                if (refillClip)
                {
                    int targetClip = std::max(
                        (weaponRule && weaponRule->clip.has_value()) ? *weaponRule->clip : (pVData ? pVData->m_iMaxClip1() : 0),
                        pActive->m_iClip1());
                    if (targetClip > 0)
                    {
                        pActive->m_iClip1 = targetClip;
                        rewarded = true;
                    }
                }
                if (refillAmmo)
                {
                    int defaultMax = pVData ? pVData->m_nPrimaryReserveAmmoMax() : 30;
                    int targetAmmo = std::max(
                        (weaponRule && weaponRule->ammo.has_value()) ? *weaponRule->ammo : defaultMax,
                        pActive->m_pReserveAmmo()[0]);
                    if (targetAmmo > 0)
                    {
                        pActive->m_pReserveAmmo()[0] = targetAmmo;
                        schema::SetStateChanged(pActive, "CBasePlayerWeapon", "m_pReserveAmmo");
                        rewarded = true;
                    }
                }
            }
        }
    }

    int healAmount = (weaponRule && weaponRule->healOnKill.has_value())
                         ? *weaponRule->healOnKill
                         : (playerRule ? playerRule->healOnKill.value_or(0) : 0);
    if (healAmount > 0)
    {
        int maxCap = (playerRule && playerRule->maxHealOnKill.has_value())
                         ? *playerRule->maxHealOnKill
                         : std::max(pPawn->m_iMaxHealth(), 100);
        int nextHealth = std::min(maxCap, pPawn->m_iHealth() + healAmount);
        if (nextHealth > pPawn->m_iHealth())
        {
            pAttacker->SetHealth(nextHealth);
            rewarded = true;
        }
    }

    int armorAmount = (weaponRule && weaponRule->armorOnKill.has_value())
                          ? *weaponRule->armorOnKill
                          : (playerRule ? playerRule->armorOnKill.value_or(0) : 0);
    if (armorAmount > 0)
    {
        int nextArmor = std::min(100, pPawn->m_ArmorValue() + armorAmount);
        if (nextArmor > pPawn->m_ArmorValue())
        {
            pAttacker->SetArmor(nextArmor, pPawn->m_pItemServices() && static_cast<CCSPlayer_ItemServices*>(pPawn->m_pItemServices())->m_bHasHelmet());
            rewarded = true;
        }
    }

    if (rewarded)
        m_host->Stats().killsRewarded++;

    if (playerRule && (playerRule->killStreakAnnounce == true || (playerRule->killStreakSpeedBonus.has_value() && *playerRule->killStreakSpeedBonus > 0.0f)))
    {
        uint64_t key = pAttacker->GetSteamID() != 0 ? pAttacker->GetSteamID() : static_cast<uint64_t>(pAttacker->GetSlot() + 1);
        int streak = ++m_killStreaks[key];

        if (playerRule->killStreakSpeedBonus.has_value() && *playerRule->killStreakSpeedBonus > 0.0f)
        {
            float targetMod = std::min(1.35f, pPawn->m_flVelocityModifier() + *playerRule->killStreakSpeedBonus);
            if (targetMod > pPawn->m_flVelocityModifier())
                pPawn->m_flVelocityModifier = targetMod;
        }

        if (playerRule->killStreakAnnounce == true && (streak == 3 || streak == 5 || streak == 10))
        {
            const char* attackerName = pAttacker->GetPlayerName();
            std::string safeName = attackerName ? attackerName : "Player";
            std::string streakStr = std::to_string(streak);

            CGlobalVars* gv = g_pSource2ModAPI->GetGlobalVars();
            if (gv)
            {
                for (int i = 0; i < gv->maxClients; ++i)
                {
                    CCSPlayerController* pTarget = CBasePlayerController::FromSlot(i);
                    if (!pTarget || !pTarget->IsConnected() || pTarget->IsBot())
                        continue;

                    std::string msg = m_host->TranslateFor(pTarget, "killstreak.announce", {safeName, streakStr});
                    m_host->SendChatFormatted(pTarget, m_host->GetPrefix() + msg);

                    if (ICustomhudManager* pHud = m_host->CustomHudManager(); pHud && pHud->IsAvailable())
                    {
                        std::string clean = ConfigManager::StripColorTags(msg);
                        pHud->ShowToast(pTarget->GetPlayerSlot(), HudToastStyle::Warning, "KILLSTREAK", clean.c_str(), 3.0f);
                    }
                }
            }
        }
    }

    return Action::Ignore;
}

} // namespace sourcesystem
