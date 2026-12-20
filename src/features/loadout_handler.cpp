#include "features/loadout_handler.h"
#include "core/jsonc.h"
#include "core/map_rule_resolver.h"
#include "core/weapon_catalog.h"
#include "features/antispam_handler.h"
#include "features/combat_handler.h"
#include "features/parachute_handler.h"
#include "features/player_prefs.h"
#include "ICustomhudManager.h"

#include <source2mod/ISource2ModApi.h>
#include <source2mod/ISource2ModPlugin.h>
#include <source2mod/ISource2ModScheduler.h>
#include <source2mod/sdk/schema/classes/CBasePlayerWeapon.h>
#include <source2mod/sdk/schema/classes/CCSPlayerController.h>
#include <source2mod/sdk/schema/classes/CCSPlayerPawn.h>
#include <source2mod/sdk/schema/classes/CCSPlayer_ItemServices.h>
#include <source2mod/sdk/schema/classes/CCSPlayer_WeaponServices.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <random>

SOURCE2MOD_GLOBALVARS();

namespace sourcesystem
{

namespace
{

std::string PickFallbackWeapon(const std::optional<std::string>& spec, const std::vector<std::string>& allowed)
{
    if (allowed.empty() || !spec.has_value() || TrimAscii(*spec).empty())
        return {};
    std::string s = TrimAscii(*spec);
    if (EqualsIgnoreCase(s, "random"))
    {
        static thread_local std::mt19937 rng{std::random_device{}()};
        std::uniform_int_distribution<size_t> dist(0, allowed.size() - 1);
        return allowed[dist(rng)];
    }
    for (const auto& w : allowed)
    {
        if (EqualsIgnoreCase(w, s))
            return w;
    }
    return allowed[0];
}

std::string ResolveValidSelection(const std::string& saved, const std::optional<std::string>& defaultSpec, const std::vector<std::string>& allowed)
{
    if (allowed.empty())
        return {};
    if (!saved.empty())
    {
        for (const auto& w : allowed)
        {
            if (EqualsIgnoreCase(w, saved))
                return w;
        }
    }
    return PickFallbackWeapon(defaultSpec, allowed);
}

std::string HtmlEscape(std::string_view s)
{
    std::string out;
    out.reserve(s.size());
    for (char c : s)
    {
        switch (c)
        {
            case '&': out += "&amp;"; break;
            case '<': out += "&lt;"; break;
            case '>': out += "&gt;"; break;
            case '"': out += "&quot;"; break;
            default: out.push_back(c); break;
        }
    }
    return out;
}

} // namespace

void LoadoutHandler::Initialize(
    IRuntimeHost* host,
    CombatHandler* combat,
    AntiSpamHandler* antiSpam,
    ParachuteHandler* parachute,
    PlayerPrefsManager* prefs)
{
    m_host = host;
    m_combat = combat;
    m_antiSpam = antiSpam;
    m_parachute = parachute;
    m_prefs = prefs;

    if (g_pSource2ModEvents)
    {
        m_roundStartHook = HOOK_GAME_EVENT(
            "round_start",
            [this](IGameEvent* e, bool post, bool& db) { return OnRoundStart(e, post, db); },
            true);
        m_playerSpawnHook = HOOK_GAME_EVENT(
            "player_spawn",
            [this](IGameEvent* e, bool post, bool& db) { return OnPlayerSpawn(e, post, db); },
            true);
    }
}

void LoadoutHandler::Shutdown()
{
    if (g_pSource2ModEvents)
    {
        if (m_roundStartHook != 0) { g_pSource2ModEvents->UnhookGameEvent(m_roundStartHook); m_roundStartHook = 0; }
        if (m_playerSpawnHook != 0) { g_pSource2ModEvents->UnhookGameEvent(m_playerSpawnHook); m_playerSpawnHook = 0; }
    }
    m_host = nullptr;
    m_combat = nullptr;
    m_antiSpam = nullptr;
    m_parachute = nullptr;
    m_prefs = nullptr;
}

Action LoadoutHandler::OnRoundStart(IGameEvent*, bool post, bool&)
{
    if (!post || !m_host || m_host->IsUnloaded())
        return Action::Ignore;

    if (m_combat)
        m_combat->ClearKillStreaks();
    if (m_antiSpam)
        m_antiSpam->OnRoundStart();

    // Re-evaluate WarmupPreset when round starts (e.g. warmup -> live transition)
    m_host->ReapplyCurrentMapRules("RoundStart");

    const auto& rules = m_host->ActiveRules();
    if (rules.settings.announceMapRulesOnRoundStart != true)
        return Action::Ignore;

    bool hasAnything = !rules.weaponDatas.empty() ||
                       (rules.player.has_value() && rules.player->enabled != false) ||
                       (rules.utility.has_value() && rules.utility->enabled != false) ||
                       (rules.weaponMenu.has_value() && rules.weaponMenu->enabled == true);
    if (!hasAnything)
        return Action::Ignore;

    std::string mode = ToLowerAscii(TrimAscii(rules.settings.announcementMode.value_or("chat")));
    std::string mapLabel = m_host->CurrentMapName().empty() ? "map" : m_host->CurrentMapName();
    std::string summary = BuildMapAnnouncementSummary();
    std::string prefix = m_host->GetPrefix();

    CGlobalVars* gv = g_pSource2ModAPI->GetGlobalVars();
    if (!gv)
        return Action::Ignore;

    for (int i = 0; i < gv->maxClients; ++i)
    {
        CCSPlayerController* pPlayer = CBasePlayerController::FromSlot(i);
        if (!pPlayer || !pPlayer->IsConnected() || pPlayer->IsBot())
            continue;

        if (mode == "chat" || mode == "both")
        {
            std::string sumMsg = m_host->TranslateFor(pPlayer, "round.summary", {mapLabel, summary});
            m_host->SendChatFormatted(pPlayer, prefix + sumMsg);
            if (rules.weaponMenu.has_value() && rules.weaponMenu->enabled == true)
                m_host->SendChatFormatted(pPlayer, prefix + m_host->TranslateFor(pPlayer, "round.menu_hint"));
        }

        if (mode == "centerhtml" || mode == "both")
        {
            std::string html = "<font class='fontSize-m' color='#FFD700'>" + HtmlEscape(mapLabel) +
                               "</font><br><font class='fontSize-sm' color='#FFFFFF'>" + HtmlEscape(summary) + "</font>";
            pPlayer->PrintToCenterHtml(html.c_str(), 5, false);
        }

        if (mode == "hud" || mode == "both")
        {
            if (ICustomhudManager* pHud = m_host->CustomHudManager(); pHud && pHud->IsAvailable())
                pHud->ShowAnnounce(pPlayer->GetPlayerSlot(), mapLabel.c_str(), summary.c_str(), 4.5f, HudColor::Gold);
        }
    }

    return Action::Ignore;
}

std::string LoadoutHandler::BuildMapAnnouncementSummary() const
{
    const auto& rules = m_host->ActiveRules();
    std::vector<std::string> parts;

    if (rules.weaponMenu.has_value() && rules.weaponMenu->enabled == true)
    {
        std::string mode = ToLowerAscii(rules.weaponMenu->mode.value_or("Full"));
        bool pistolOnly = (mode.find("pistol") != std::string::npos);
        parts.push_back(pistolOnly ? "Pistol Menu (!guns / !pistol)" : "Weapon Menu (!guns)");
    }

    if (rules.player.has_value() && rules.player->enabled != false)
    {
        const auto& pr = *rules.player;
        if (pr.healOnKill.has_value() && *pr.healOnKill > 0)
            parts.push_back("+" + std::to_string(*pr.healOnKill) + " HP/Kill");
        if (pr.refillClipOnKill == true)
            parts.push_back("Refill on Kill");
        if (pr.gravityScale.has_value() && std::fabs(*pr.gravityScale - 1.0f) > 0.01f)
        {
            char buf[32];
            std::snprintf(buf, sizeof(buf), "Gravity %.2gx", *pr.gravityScale);
            parts.push_back(buf);
        }
        if (pr.fallDamageMultiplier.has_value() && std::fabs(*pr.fallDamageMultiplier) < 0.001f)
            parts.push_back("No Fall Damage");
    }

    if (rules.utility.has_value() && rules.utility->enabled != false)
    {
        const auto& ur = *rules.utility;
        if (ur.noTeamFlash == true) parts.push_back("No Team Flash");
        if (ur.refillGrenadesAfterSeconds.has_value() && *ur.refillGrenadesAfterSeconds >= 0.0f) parts.push_back("Grenade Refill");
    }

    if (!rules.weaponDatas.empty())
        parts.push_back(std::to_string(rules.weaponDatas.size()) + " Weapon Rule(s)");

    if (parts.empty())
        return "Default";

    std::string joined;
    for (size_t i = 0; i < parts.size(); ++i)
    {
        if (i > 0) joined += " | ";
        joined += parts[i];
    }
    return joined;
}

Action LoadoutHandler::OnPlayerSpawn(IGameEvent* pEvent, bool post, bool&)
{
    if (!post || !pEvent || !m_host || m_host->IsUnloaded())
        return Action::Ignore;

    auto* pPlayer = static_cast<CCSPlayerController*>(pEvent->GetPlayerController("userid"));
    if (!pPlayer)
        return Action::Ignore;

    if (m_parachute)
        m_parachute->ResetOnSpawn(pPlayer);

    if (CGlobalVars* gv = g_pSource2ModAPI->GetGlobalVars())
        m_host->RecordPlayerSpawnTime(pPlayer->GetSlot(), gv->curtime);

    CHandle<CCSPlayerController> handle = pPlayer->GetHandle();
    uint64_t epoch = m_host->MapEpoch();
    if (g_pSource2ModScheduler)
    {
        g_pSource2ModScheduler->NextFrame([this, handle, epoch]() {
            ApplySpawnRules(handle, epoch);
        });
    }
    return Action::Ignore;
}

void LoadoutHandler::ApplySpawnRules(CHandle<CCSPlayerController> playerHandle, uint64_t epoch)
{
    if (!m_host || m_host->IsUnloaded() || m_host->MapEpoch() != epoch)
        return;

    CCSPlayerController* pPlayer = playerHandle.Get();
    if (!pPlayer || !pPlayer->IsConnected())
        return;

    CCSPlayerPawn* pPawn = pPlayer->GetPlayerPawn();
    if (!pPawn || !pPawn->IsAlive())
        return;

    int team = static_cast<int>(pPlayer->GetTeam());
    if (team != TeamConst::T && team != TeamConst::CT)
        return;

    bool isBot = pPlayer->IsBot();
    bool applyToBots = m_host->ActiveRules().settings.applyLoadoutToBots.value_or(true);
    if (isBot && !applyToBots)
        return;

    ApplySpawnPlayerStats(pPawn, team);
    ApplySpawnLoadoutAndMenuWeapons(pPlayer, pPawn, team);

    const auto& wm = m_host->ActiveRules().weaponMenu;
    if (!isBot && wm.has_value() && wm->enabled == true && wm->openOnSpawn == true && m_prefs)
    {
        if (m_prefs->GetOrCreate(pPlayer).autoOpenOnSpawn)
            m_host->OpenPlayerWeaponMenu(pPlayer, false);
    }
}

void LoadoutHandler::ApplySpawnPlayerStats(CCSPlayerPawn* pPawn, int team)
{
    const auto& prOpt = m_host->ActiveRules().player;
    if (!prOpt.has_value() || prOpt->enabled == false)
        return;

    const auto& pr = *prOpt;
    CCSPlayerController* pCtrl = pPawn->GetController();

    if (pr.maxHealth.has_value() && *pr.maxHealth > 0)
    {
        if (pCtrl) pCtrl->SetMaxHealth(*pr.maxHealth);
        else pPawn->m_iMaxHealth = *pr.maxHealth;
    }

    if (pr.health.has_value() && *pr.health > 0)
    {
        if (*pr.health > pPawn->m_iMaxHealth())
        {
            if (pCtrl) pCtrl->SetMaxHealth(*pr.health);
            else pPawn->m_iMaxHealth = *pr.health;
        }
        if (pCtrl) pCtrl->SetHealth(*pr.health);
        else pPawn->m_iHealth = *pr.health;
    }

    if (pr.armor.has_value() && *pr.armor >= 0)
    {
        bool helmet = pr.helmet.value_or(pPawn->m_pItemServices() && static_cast<CCSPlayer_ItemServices*>(pPawn->m_pItemServices())->m_bHasHelmet());
        if (pCtrl) pCtrl->SetArmor(*pr.armor, helmet);
        else pPawn->m_ArmorValue = *pr.armor;
    }

    if (auto* items = static_cast<CCSPlayer_ItemServices*>(pPawn->m_pItemServices()))
    {
        if (pr.helmet.has_value())
            items->m_bHasHelmet = *pr.helmet;
        if (pr.defuser.has_value() && team == TeamConst::CT)
            items->m_bHasDefuser = *pr.defuser;
    }

    if (pr.gravityScale.has_value() && *pr.gravityScale >= 0.0f)
    {
        pPawn->m_flGravityScale = *pr.gravityScale;
        pPawn->m_flActualGravityScale = *pr.gravityScale;
    }

    if (pr.velocityModifier.has_value() && *pr.velocityModifier >= 0.0f)
        pPawn->m_flVelocityModifier = *pr.velocityModifier;
}

void LoadoutHandler::ApplySpawnLoadoutAndMenuWeapons(CCSPlayerController* pPlayer, CCSPlayerPawn* pPawn, int team)
{
    const auto& rules = m_host->ActiveRules();
    const LoadoutRule* loadout = (rules.loadout.has_value() && rules.loadout->enabled != false) ? &(*rules.loadout) : nullptr;
    const WeaponMenuRule* menu = (rules.weaponMenu.has_value() && rules.weaponMenu->enabled == true) ? &(*rules.weaponMenu) : nullptr;
    if (!loadout && !menu)
        return;

    auto* ws = static_cast<CCSPlayer_WeaponServices*>(pPawn->m_pWeaponServices());
    auto* itemServices = static_cast<CCSPlayer_ItemServices*>(pPawn->m_pItemServices());
    if (!ws || !itemServices)
        return;

    bool respectMenu = loadout ? loadout->respectPlayerMenuSelection.value_or(true) : true;
    bool shouldStrip = (loadout && loadout->stripWeaponsOnSpawn == true) ||
                       (menu && menu->stripBeforeGive != false && respectMenu);

    if (shouldStrip)
    {
        bool preserveKnife = loadout ? loadout->preserveKnife.value_or(true) : true;
        bool preserveC4 = loadout ? loadout->preserveC4.value_or(true) : true;
        StripPlayerWeapons(ws, itemServices, preserveKnife, preserveC4);
    }

    if (loadout)
    {
        GiveConfiguredWeaponList(itemServices, loadout->giveWeapons);
        GiveConfiguredWeaponList(itemServices, team == TeamConst::T ? loadout->giveWeaponsT : loadout->giveWeaponsCT);

        if (!loadout->giveWeaponsVip.empty() && !pPlayer->IsBot() &&
            (loadout->vipFlags.empty() || m_host->PlayerHasAnyFlag(pPlayer, loadout->vipFlags)))
        {
            GiveConfiguredWeaponList(itemServices, loadout->giveWeaponsVip);
        }
    }

    if (menu && respectMenu)
        GiveMenuWeaponsOnSpawn(pPlayer, ws, itemServices, *menu);

    if ((loadout && loadout->selectPrimaryOnSpawn == true) || menu != nullptr)
        SelectBestWeaponForPlayer(ws);
}

void LoadoutHandler::StripPlayerWeapons(CCSPlayer_WeaponServices* ws, CCSPlayer_ItemServices* itemServices, bool preserveKnife, bool preserveC4)
{
    if (!ws || !itemServices)
        return;

    bool hasKnife = false;
    std::vector<CBasePlayerWeapon*> toRemove;
    auto& myWeapons = ws->m_hMyWeapons();
    for (int i = 0; i < myWeapons.Count(); ++i)
    {
        CBasePlayerWeapon* w = myWeapons[i].Get();
        if (!w)
            continue;
        std::string name = m_host->ResolveWeaponClassname(w);
        if (preserveKnife && WeaponCatalog::IsKnifeClassname(name))
        {
            hasKnife = true;
            continue;
        }
        if (preserveC4 && EqualsIgnoreCase(name, "weapon_c4"))
            continue;
        toRemove.push_back(w);
    }

    for (CBasePlayerWeapon* w : toRemove)
        ws->Destroy(w, HookChain::Run);

    if (preserveKnife && !hasKnife)
        m_host->GiveItemWithBypass(itemServices, "weapon_knife");
}

void LoadoutHandler::GiveConfiguredWeaponList(CCSPlayer_ItemServices* itemServices, const std::vector<std::string>& weapons)
{
    for (const std::string& raw : weapons)
    {
        std::string w = TrimAscii(raw);
        if (!w.empty())
            m_host->GiveItemWithBypass(itemServices, w.c_str());
    }
}

void LoadoutHandler::GiveMenuWeaponsOnSpawn(
    CCSPlayerController* pPlayer,
    CCSPlayer_WeaponServices* ws,
    CCSPlayer_ItemServices* itemServices,
    const WeaponMenuRule& menu)
{
    bool hasBypass = m_host->IsPlayerAdmin(pPlayer, "sourcesystem.bypass");
    auto lists = MapRuleResolver::ResolveMenuWeaponLists(&menu, m_host->ActiveRules(), hasBypass);

    bool isPistolOnly = EqualsIgnoreCase(lists.effectiveMode, "PistolOnly") ||
                        EqualsIgnoreCase(lists.effectiveMode, "PistolsOnly");

    if (pPlayer->IsBot())
    {
        std::string botPrimary = PickFallbackWeapon(menu.defaultPrimary, lists.primaries);
        std::string botPistol = PickFallbackWeapon(menu.defaultPistol, lists.pistols);
        if (!isPistolOnly && !botPrimary.empty())
            GiveWeaponReplacingSlot(ws, itemServices, botPrimary);
        if (!botPistol.empty())
            GiveWeaponReplacingSlot(ws, itemServices, botPistol);
        return;
    }

    if (!m_prefs)
        return;

    auto& prefs = m_prefs->GetOrCreate(pPlayer);

    if (isPistolOnly)
    {
        std::string chosenPistol = ResolveValidSelection(prefs.selectedPistolOnly, menu.defaultPistol, lists.pistols);
        if (!chosenPistol.empty())
        {
            if (prefs.selectedPistolOnly.empty())
                prefs.selectedPistolOnly = chosenPistol;
            GiveWeaponReplacingSlot(ws, itemServices, chosenPistol);
        }
        return;
    }

    if (!lists.primaries.empty())
    {
        std::string chosenPrimary = ResolveValidSelection(prefs.selectedPrimary, menu.defaultPrimary, lists.primaries);
        if (!chosenPrimary.empty())
        {
            if (prefs.selectedPrimary.empty())
                prefs.selectedPrimary = chosenPrimary;
            GiveWeaponReplacingSlot(ws, itemServices, chosenPrimary);
        }
    }

    if (!lists.pistols.empty())
    {
        std::string chosenPistol = ResolveValidSelection(prefs.selectedPistol, menu.defaultPistol, lists.pistols);
        if (!chosenPistol.empty())
        {
            if (prefs.selectedPistol.empty())
                prefs.selectedPistol = chosenPistol;
            GiveWeaponReplacingSlot(ws, itemServices, chosenPistol);
        }
    }
}

void LoadoutHandler::GiveWeaponReplacingSlot(CCSPlayer_WeaponServices* ws, CCSPlayer_ItemServices* itemServices, const std::string& weaponClassname)
{
    if (!ws || !itemServices || weaponClassname.empty())
        return;

    bool targetIsPistol = WeaponCatalog::IsPistolWeapon(weaponClassname);
    bool targetIsPrimary = WeaponCatalog::IsPrimaryWeapon(weaponClassname);

    std::vector<CBasePlayerWeapon*> toRemove;
    auto& myWeapons = ws->m_hMyWeapons();
    for (int i = 0; i < myWeapons.Count(); ++i)
    {
        CBasePlayerWeapon* w = myWeapons[i].Get();
        if (!w)
            continue;
        std::string heldName = m_host->ResolveWeaponClassname(w);
        if ((targetIsPistol && WeaponCatalog::IsPistolWeapon(heldName)) ||
            (targetIsPrimary && WeaponCatalog::IsPrimaryWeapon(heldName)))
        {
            toRemove.push_back(w);
        }
    }

    for (CBasePlayerWeapon* w : toRemove)
        ws->Destroy(w, HookChain::Run);

    m_host->GiveItemWithBypass(itemServices, weaponClassname.c_str());
}

void LoadoutHandler::SelectBestWeaponForPlayer(CCSPlayer_WeaponServices* ws)
{
    if (!ws)
        return;

    CBasePlayerWeapon* bestPrimary = nullptr;
    CBasePlayerWeapon* bestPistol = nullptr;
    auto& myWeapons = ws->m_hMyWeapons();
    for (int i = 0; i < myWeapons.Count(); ++i)
    {
        CBasePlayerWeapon* w = myWeapons[i].Get();
        if (!w)
            continue;
        std::string name = m_host->ResolveWeaponClassname(w);
        if (!bestPrimary && WeaponCatalog::IsPrimaryWeapon(name))
            bestPrimary = w;
        else if (!bestPistol && WeaponCatalog::IsPistolWeapon(name))
            bestPistol = w;
    }

    if (bestPrimary)
        ws->SelectItem(bestPrimary, 0, HookChain::Run);
    else if (bestPistol)
        ws->SelectItem(bestPistol, 0, HookChain::Run);
}

bool LoadoutHandler::SelectWeaponByClassname(CCSPlayer_WeaponServices* ws, const std::string& weaponClassname)
{
    if (!ws || weaponClassname.empty())
        return false;

    auto& myWeapons = ws->m_hMyWeapons();
    for (int i = 0; i < myWeapons.Count(); ++i)
    {
        CBasePlayerWeapon* w = myWeapons[i].Get();
        if (!w)
            continue;
        if (EqualsIgnoreCase(m_host->ResolveWeaponClassname(w), weaponClassname))
        {
            ws->SelectItem(w, 0, HookChain::Run);
            return true;
        }
    }
    return false;
}

} // namespace sourcesystem
