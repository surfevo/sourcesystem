#include "features/menu_controller.h"

#include "core/config_manager.h"
#include "core/jsonc.h"
#include "core/map_rule_resolver.h"
#include "core/weapon_catalog.h"
#include "features/antispam_handler.h"
#include "features/player_prefs.h"

#include <source2mod/ISource2ModScheduler.h>

#include <algorithm>
#include <cstdio>

SOURCE2MOD_GLOBALVARS();

namespace sourcesystem
{

void MenuController::Initialize(
    ISource2ModPlugin* owner,
    IRuntimeHost* host,
    PlayerPrefsManager* prefs,
    AntiSpamHandler* antiSpam)
{
    m_owner = owner;
    m_host = host;
    m_prefs = prefs;
    m_antiSpam = antiSpam;
}

void MenuController::Shutdown()
{
    if (g_pSource2ModMenus)
    {
        for (auto& pool : m_slotMenus)
        {
            for (auto& m : pool)
            {
                if (m)
                {
                    g_pSource2ModMenus->CloseMenu(m.get());
                }
            }
            pool.clear();
        }
        for (auto& m : m_retiredMenus)
        {
            if (m)
            {
                g_pSource2ModMenus->CloseMenu(m.get());
            }
        }
    }
    for (auto& pool : m_slotMenus)
    {
        pool.clear();
    }
    m_retiredMenus.clear();
    m_flushScheduled = false;
    m_owner = nullptr;
    m_host = nullptr;
}

void MenuController::CleanupForPlayer(int slot)
{
    if (slot < 0 || slot >= kMaxSlots)
    {
        return;
    }
    QueueRetireSlotMenus(slot);
}

void MenuController::QueueRetireSlotMenus(int slot)
{
    if (slot < 0 || slot >= kMaxSlots)
    {
        return;
    }

    auto& pool = m_slotMenus[slot];
    if (pool.empty())
    {
        return;
    }

    if (g_pSource2ModMenus)
    {
        for (auto& m : pool)
        {
            if (m)
            {
                g_pSource2ModMenus->CloseMenu(m.get());
            }
        }
    }

    for (auto& m : pool)
    {
        m_retiredMenus.push_back(std::move(m));
    }
    pool.clear();

    if (!m_flushScheduled && g_pSource2ModScheduler)
    {
        m_flushScheduled = true;
        g_pSource2ModScheduler->NextFrame([this]() {
            FlushRetiredMenus();
        });
    }
}

void MenuController::FlushRetiredMenus()
{
    m_flushScheduled = false;
    m_retiredMenus.clear();
}

HudMenuPosition MenuController::ParseHudPosition(std::string_view posStr)
{
    std::string lower = ToLowerAscii(posStr);
    if (lower == "center")
    {
        return HudMenuPosition::Center;
    }
    if (lower == "right")
    {
        return HudMenuPosition::Right;
    }
    return HudMenuPosition::Left;
}

IBaseMenu* MenuController::AllocateMenu(
    int slot,
    std::string title,
    bool useHud,
    HudMenuPosition hudPos,
    bool dimBackground,
    bool captureInput,
    bool captureWhenDead,
    bool grid)
{
    if (slot < 0 || slot >= kMaxSlots)
    {
        return nullptr;
    }

    std::unique_ptr<IBaseMenu> created;
    if (useHud && m_host && m_host->CustomHudManager())
    {
        auto hud = std::make_unique<HudMenu>(std::move(title));
        hud->Position = hudPos;
        hud->DimBackground = dimBackground;
        hud->CaptureInput = captureInput;
        hud->CaptureWhenDead = captureWhenDead;
        hud->Grid = grid;
        hud->PrevText = m_host->TranslateFor(nullptr, "menu.nav.prev");
        hud->NextText = m_host->TranslateFor(nullptr, "menu.nav.next");
        hud->CloseText = m_host->TranslateFor(nullptr, "menu.nav.close");
        created = std::move(hud);
    }
    else
    {
        auto html = std::make_unique<CenterHtmlMenu>(std::move(title));
        html->TitleColor = "yellow";
        html->EnabledColor = "green";
        html->DisabledColor = "grey";
        html->PrevPageColor = "yellow";
        html->NextPageColor = "yellow";
        html->CloseColor = "red";
        created = std::move(html);
    }

    created->SetItemsPerPage(6);
    created->SetExitButton(true);

    IBaseMenu* raw = created.get();
    m_slotMenus[slot].push_back(std::move(created));
    return raw;
}

void MenuController::OpenBuiltMenu(CCSPlayerController* pPlayer, IBaseMenu* pRoot, bool useHud)
{
    if (!pPlayer || !pRoot)
    {
        return;
    }

    CPlayerSlot slot = pPlayer->GetPlayerSlot();
    pRoot->SetEndHandler([this, s = slot.Get()](CCSPlayerController*, MenuEndReason reason) {
        if (reason != MenuEndReason::Replaced && s >= 0 && s < kMaxSlots)
        {
            if (!m_flushScheduled && g_pSource2ModScheduler)
            {
                // Retire on next frame only if not immediately replaced
                g_pSource2ModScheduler->NextFrame([this, s]() {
                    // Only retire if no active menu belongs to this pool
                    if (s >= 0 && s < kMaxSlots && !m_slotMenus[s].empty())
                    {
                        bool anyOpen = false;
                        if (g_pSource2ModMenus && g_pSource2ModEntities)
                        {
                            CCSPlayerController* ctrl = CBasePlayerController::FromSlot(s);
                            if (ctrl && ctrl->IsConnected())
                            {
                                IMenu* open = g_pSource2ModMenus->GetOpenMenu(ctrl);
                                if (open)
                                {
                                    for (const auto& m : m_slotMenus[s])
                                    {
                                        if (m.get() == open)
                                        {
                                            anyOpen = true;
                                            break;
                                        }
                                    }
                                }
                            }
                        }
                        if (!anyOpen)
                        {
                            QueueRetireSlotMenus(s);
                        }
                    }
                });
            }
        }
    });

    if (useHud && m_host && m_host->CustomHudManager() && m_owner)
    {
        HudMenu* hud = dynamic_cast<HudMenu*>(pRoot);
        if (hud)
        {
            m_host->CustomHudManager()->OpenMenu(m_owner, slot, hud);
            return;
        }
    }

    if (g_pSource2ModMenus)
    {
        CenterHtmlMenu* html = dynamic_cast<CenterHtmlMenu*>(pRoot);
        if (html)
        {
            g_pSource2ModMenus->OpenCenterHtmlMenu(pPlayer, html);
        }
    }
}

bool MenuController::OpenWeaponMenu(CCSPlayerController* pPlayer, bool forceShow)
{
    if (!m_host || !pPlayer || !pPlayer->IsConnected() || pPlayer->IsBot() || !m_prefs)
    {
        return false;
    }

    const int slot = pPlayer->GetPlayerSlot().Get();
    if (slot < 0 || slot >= kMaxSlots)
    {
        return false;
    }

    const ResolvedMapConfig& rules = m_host->ActiveRules();
    if (!rules.weaponMenu.has_value() || !rules.weaponMenu->enabled.value_or(false))
    {
        if (forceShow)
        {
            m_host->SendChatFormatted(pPlayer, m_host->TranslateFor(pPlayer, "menu.disabled"));
        }
        return false;
    }

    const bool hasBypass = m_host->IsPlayerAdmin(pPlayer, "sourcesystem.bypass");
    MenuWeaponListsResult lists = MapRuleResolver::ResolveMenuWeaponLists(&*rules.weaponMenu, rules, hasBypass);
    if (lists.primaries.empty() && lists.pistols.empty())
    {
        if (forceShow)
        {
            m_host->SendChatFormatted(pPlayer, m_host->TranslateFor(pPlayer, "menu.no_weapons"));
        }
        return false;
    }

    QueueRetireSlotMenus(slot);

    const bool useHud = rules.settings.useCustomHudMenu.value_or(true) && (m_host->CustomHudManager() != nullptr);
    const HudMenuPosition hudPos = ParseHudPosition(rules.settings.hudMenuPosition.value_or("left"));
    const bool allowPrimary = (lists.effectiveMode != "PistolOnly") && !lists.primaries.empty();
    const bool allowPistol = (lists.effectiveMode != "PrimaryOnly") && !lists.pistols.empty();

    std::string title = m_host->TranslateFor(pPlayer, "menu.title");
    IBaseMenu* pRoot = AllocateMenu(slot, std::move(title), useHud, hudPos, false, false, true, false);
    if (!pRoot)
    {
        return false;
    }

    const PlayerPreferences& prefs = m_prefs->GetOrCreate(pPlayer);
    std::string currentPrimaryName = prefs.selectedPrimary.empty()
        ? m_host->TranslateFor(pPlayer, "menu.none")
        : WeaponCatalog::GetDisplayName(prefs.selectedPrimary);
    std::string currentPistolName = prefs.selectedPistol.empty()
        ? m_host->TranslateFor(pPlayer, "menu.none")
        : WeaponCatalog::GetDisplayName(prefs.selectedPistol);

    // 1. Primary Weapons submenu
    if (allowPrimary)
    {
        std::string subTitle = m_host->TranslateFor(pPlayer, "menu.primary_title");
        IBaseMenu* pSub = AllocateMenu(slot, subTitle, useHud, hudPos, false, false, true, useHud);
        BuildPrimarySubmenu(pPlayer, pSub, lists);
        std::string optLabel = m_host->TranslateFor(pPlayer, "menu.choose_primary", {currentPrimaryName});
        pRoot->AddSubmenu(std::move(optLabel), pSub);
    }

    // 2. Pistols submenu
    if (allowPistol)
    {
        std::string subTitle = m_host->TranslateFor(pPlayer, "menu.pistol_title");
        IBaseMenu* pSub = AllocateMenu(slot, subTitle, useHud, hudPos, false, false, true, useHud);
        BuildPistolSubmenu(pPlayer, pSub, lists);
        std::string optLabel = m_host->TranslateFor(pPlayer, "menu.choose_pistol", {currentPistolName});
        pRoot->AddSubmenu(std::move(optLabel), pSub);
    }

    // 3. Re-equip Same Weapons / Random Loadout
    if (rules.weaponMenu->showSameAndRandomOptions.value_or(true))
    {
        std::string sameLabel = m_host->TranslateFor(pPlayer, "menu.same_weapons");
        pRoot->AddMenuOption(std::move(sameLabel), [this, lists](CCSPlayerController* ctrl, ChatMenuOption&) {
            ReequipSavedLoadout(ctrl, lists);
        }).CloseOnSelect = true;

        std::string randLabel = m_host->TranslateFor(pPlayer, "menu.random_weapons");
        pRoot->AddMenuOption(std::move(randLabel), [this, lists, allowPrimary, allowPistol](CCSPlayerController* ctrl, ChatMenuOption&) {
            if (!m_host || !ctrl || !ctrl->IsConnected() || !m_prefs)
            {
                return;
            }
            auto& pref = m_prefs->GetOrCreate(ctrl);
            if (allowPrimary && !lists.primaries.empty())
            {
                const size_t idx = static_cast<size_t>(std::rand()) % lists.primaries.size();
                pref.selectedPrimary = lists.primaries[idx];
                m_host->TryGiveMenuWeapon(ctrl, pref.selectedPrimary, true);
            }
            if (allowPistol && !lists.pistols.empty())
            {
                const size_t idx = static_cast<size_t>(std::rand()) % lists.pistols.size();
                pref.selectedPistol = lists.pistols[idx];
                m_host->TryGiveMenuWeapon(ctrl, pref.selectedPistol, !allowPrimary);
            }
            m_prefs->Save(ctrl);
            m_host->SendChatFormatted(ctrl, m_host->TranslateFor(ctrl, "menu.random_equipped"));
        }).CloseOnSelect = true;
    }

    // 4. Auto-open toggle
    {
        std::string stateText = prefs.autoOpenOnSpawn
            ? m_host->TranslateFor(pPlayer, "menu.state_on")
            : m_host->TranslateFor(pPlayer, "menu.state_off");
        std::string toggleLabel = m_host->TranslateFor(pPlayer, "menu.toggle_auto_open", {stateText});
        pRoot->AddMenuOption(std::move(toggleLabel), [this](CCSPlayerController* ctrl, ChatMenuOption&) {
            if (!m_host || !ctrl || !m_prefs)
            {
                return;
            }
            auto& pref = m_prefs->GetOrCreate(ctrl);
            pref.autoOpenOnSpawn = !pref.autoOpenOnSpawn;
            m_prefs->Save(ctrl);
            std::string newState = pref.autoOpenOnSpawn
                ? m_host->TranslateFor(ctrl, "menu.state_on")
                : m_host->TranslateFor(ctrl, "menu.state_off");
            m_host->SendChatFormatted(ctrl, m_host->TranslateFor(ctrl, "menu.auto_open_changed", {newState}));
            OpenWeaponMenu(ctrl, true);
        }).CloseOnSelect = false;
    }

    // 5. Personal Parachute toggle (when parachute enabled on map)
    if (rules.parachute.has_value() && rules.parachute->enabled.value_or(false))
    {
        std::string stateText = prefs.parachuteEnabled
            ? m_host->TranslateFor(pPlayer, "menu.state_on")
            : m_host->TranslateFor(pPlayer, "menu.state_off");
        std::string paraLabel = m_host->TranslateFor(pPlayer, "menu.toggle_parachute", {stateText});
        pRoot->AddMenuOption(std::move(paraLabel), [this](CCSPlayerController* ctrl, ChatMenuOption&) {
            if (!m_host || !ctrl)
            {
                return;
            }
            m_host->TogglePlayerParachutePref(ctrl);
            OpenWeaponMenu(ctrl, true);
        }).CloseOnSelect = false;
    }

    // 6. Admin Menu shortcut for admins
    if (m_host->IsPlayerAdmin(pPlayer, "sourcesystem.admin"))
    {
        std::string adminLabel = m_host->TranslateFor(pPlayer, "menu.open_admin");
        pRoot->AddMenuOption(std::move(adminLabel), [this](CCSPlayerController* ctrl, ChatMenuOption&) {
            OpenAdminMenu(ctrl);
        }).CloseOnSelect = false;
    }

    OpenBuiltMenu(pPlayer, pRoot, useHud);
    return true;
}

void MenuController::BuildPrimarySubmenu(
    CCSPlayerController* pPlayer,
    IBaseMenu* pSubmenu,
    const MenuWeaponListsResult& lists)
{
    if (!m_host || !pSubmenu || !m_prefs)
    {
        return;
    }
    const PlayerPreferences& prefs = m_prefs->GetOrCreate(pPlayer);
    for (const std::string& w : lists.primaries)
    {
        std::string label = WeaponCatalog::GetDisplayName(w);
        if (prefs.selectedPrimary == w)
        {
            label += " *";
        }
        pSubmenu->AddMenuOption(std::move(label), [this, weapon = w](CCSPlayerController* ctrl, ChatMenuOption&) {
            if (!m_host || !ctrl || !m_prefs)
            {
                return;
            }
            auto& pref = m_prefs->GetOrCreate(ctrl);
            pref.selectedPrimary = weapon;
            m_prefs->Save(ctrl);

            const bool gave = m_host->TryGiveMenuWeapon(ctrl, weapon, true);
            std::string name = WeaponCatalog::GetDisplayName(weapon);
            if (gave)
            {
                m_host->SendChatFormatted(ctrl, m_host->TranslateFor(ctrl, "menu.selected_given", {name}));
            }
            else
            {
                m_host->SendChatFormatted(ctrl, m_host->TranslateFor(ctrl, "menu.selected_saved", {name}));
            }
        }).CloseOnSelect = true;
    }
}

void MenuController::BuildPistolSubmenu(
    CCSPlayerController* pPlayer,
    IBaseMenu* pSubmenu,
    const MenuWeaponListsResult& lists)
{
    if (!m_host || !pSubmenu || !m_prefs)
    {
        return;
    }
    const PlayerPreferences& prefs = m_prefs->GetOrCreate(pPlayer);
    for (const std::string& w : lists.pistols)
    {
        std::string label = WeaponCatalog::GetDisplayName(w);
        if (prefs.selectedPistol == w)
        {
            label += " *";
        }
        pSubmenu->AddMenuOption(std::move(label), [this, weapon = w](CCSPlayerController* ctrl, ChatMenuOption&) {
            if (!m_host || !ctrl || !m_prefs)
            {
                return;
            }
            auto& pref = m_prefs->GetOrCreate(ctrl);
            pref.selectedPistol = weapon;
            m_prefs->Save(ctrl);

            const bool gave = m_host->TryGiveMenuWeapon(ctrl, weapon, true);
            std::string name = WeaponCatalog::GetDisplayName(weapon);
            if (gave)
            {
                m_host->SendChatFormatted(ctrl, m_host->TranslateFor(ctrl, "menu.selected_given", {name}));
            }
            else
            {
                m_host->SendChatFormatted(ctrl, m_host->TranslateFor(ctrl, "menu.selected_saved", {name}));
            }
        }).CloseOnSelect = true;
    }
}

void MenuController::ReequipSavedLoadout(CCSPlayerController* pPlayer, const MenuWeaponListsResult& lists)
{
    if (!m_host || !pPlayer || !m_prefs)
    {
        return;
    }

    const auto& pref = m_prefs->GetOrCreate(pPlayer);
    const ResolvedMapConfig& rules = m_host->ActiveRules();

    std::string primary = pref.selectedPrimary;
    if (primary.empty() && rules.weaponMenu.has_value() && rules.weaponMenu->defaultPrimary.has_value())
    {
        primary = *rules.weaponMenu->defaultPrimary;
    }

    std::string pistol = pref.selectedPistol;
    if (pistol.empty() && rules.weaponMenu.has_value() && rules.weaponMenu->defaultPistol.has_value())
    {
        pistol = *rules.weaponMenu->defaultPistol;
    }

    bool anyGiven = false;
    if (lists.effectiveMode != "PistolOnly" && !primary.empty() &&
        std::find(lists.primaries.begin(), lists.primaries.end(), primary) != lists.primaries.end())
    {
        anyGiven |= m_host->TryGiveMenuWeapon(pPlayer, primary, true);
    }

    if (lists.effectiveMode != "PrimaryOnly" && !pistol.empty() &&
        std::find(lists.pistols.begin(), lists.pistols.end(), pistol) != lists.pistols.end())
    {
        anyGiven |= m_host->TryGiveMenuWeapon(pPlayer, pistol, !anyGiven);
    }

    if (anyGiven)
    {
        m_host->SendChatFormatted(pPlayer, m_host->TranslateFor(pPlayer, "menu.reequipped"));
    }
    else
    {
        m_host->SendChatFormatted(pPlayer, m_host->TranslateFor(pPlayer, "menu.no_saved_loadout"));
    }
}

bool MenuController::OpenAdminMenu(CCSPlayerController* pPlayer)
{
    if (!m_host || !pPlayer || !pPlayer->IsConnected() || pPlayer->IsBot())
    {
        return false;
    }

    if (!m_host->IsPlayerAdmin(pPlayer, "sourcesystem.admin"))
    {
        m_host->SendChatFormatted(pPlayer, m_host->TranslateFor(pPlayer, "admin.no_permission"));
        return false;
    }

    const int slot = pPlayer->GetPlayerSlot().Get();
    if (slot < 0 || slot >= kMaxSlots)
    {
        return false;
    }

    QueueRetireSlotMenus(slot);

    const ResolvedMapConfig& rules = m_host->ActiveRules();
    const bool useHud = rules.settings.useCustomHudMenu.value_or(true) && (m_host->CustomHudManager() != nullptr);
    const HudMenuPosition hudPos = ParseHudPosition(rules.settings.hudMenuPosition.value_or("left"));

    std::string title = m_host->TranslateFor(pPlayer, "admin.menu.title", {m_host->CurrentMapName()});
    IBaseMenu* pRoot = AllocateMenu(slot, std::move(title), useHud, hudPos, false, false, true, false);
    if (!pRoot)
    {
        return false;
    }

    // 1. Live Presets
    {
        std::string activePreset = m_host->RuntimePreset().empty()
            ? m_host->TranslateFor(pPlayer, "menu.none")
            : m_host->RuntimePreset();
        IBaseMenu* pPresets = AllocateMenu(slot, m_host->TranslateFor(pPlayer, "admin.menu.presets"), useHud, hudPos, false, false, true, false);
        BuildPresetsSubmenu(pPlayer, pPresets);
        pRoot->AddSubmenu(m_host->TranslateFor(pPlayer, "admin.menu.presets_item", {activePreset}), pPresets);
    }

    // 2. Quick Rule Toggles for Current Map
    {
        IBaseMenu* pToggles = AllocateMenu(slot, m_host->TranslateFor(pPlayer, "admin.menu.toggles"), useHud, hudPos, false, false, true, false);
        BuildRuleTogglesSubmenu(pPlayer, pToggles);
        pRoot->AddSubmenu(m_host->TranslateFor(pPlayer, "admin.menu.toggles"), pToggles);
    }

    // 3. Weapon Restrictions for Current Map
    {
        IBaseMenu* pRestrict = AllocateMenu(slot, m_host->TranslateFor(pPlayer, "admin.menu.restrictions"), useHud, hudPos, false, false, true, useHud);
        BuildRestrictionsSubmenu(pPlayer, pRestrict);
        pRoot->AddSubmenu(m_host->TranslateFor(pPlayer, "admin.menu.restrictions"), pRestrict);
    }

    // 4. Clean Ground Weapons
    pRoot->AddMenuOption(m_host->TranslateFor(pPlayer, "admin.menu.clean_ground"), [this](CCSPlayerController* ctrl, ChatMenuOption&) {
        if (!m_antiSpam || !m_host)
        {
            return;
        }
        const int removed = m_antiSpam->CleanAllGroundItems();
        m_host->SendChatFormatted(ctrl, m_host->TranslateFor(ctrl, "antispam.cleaned", {std::to_string(removed)}));
    }).CloseOnSelect = false;

    // 5. Save Current Map Override to Disk
    pRoot->AddMenuOption(m_host->TranslateFor(pPlayer, "admin.menu.save_map"), [this](CCSPlayerController* ctrl, ChatMenuOption&) {
        if (!m_host)
        {
            return;
        }
        std::string savedPath;
        if (m_host->ConfigMgr().SaveCurrentMapOverride(m_host->ConfigDirectory(), m_host->CurrentMapName(), m_host->ActiveRules(), savedPath))
        {
            m_host->SendChatFormatted(ctrl, m_host->TranslateFor(ctrl, "admin.menu.saved_ok", {savedPath}));
        }
        else
        {
            m_host->SendChatFormatted(ctrl, m_host->TranslateFor(ctrl, "admin.menu.saved_fail"));
        }
    }).CloseOnSelect = false;

    // 6. Reload Config
    pRoot->AddMenuOption(m_host->TranslateFor(pPlayer, "admin.menu.reload"), [this](CCSPlayerController* ctrl, ChatMenuOption&) {
        if (!m_host)
        {
            return;
        }
        m_host->ReloadAllConfigs();
        m_host->SendChatFormatted(ctrl, m_host->TranslateFor(ctrl, "admin.reloaded"));
        OpenAdminMenu(ctrl);
    }).CloseOnSelect = false;

    OpenBuiltMenu(pPlayer, pRoot, useHud);
    return true;
}

void MenuController::BuildPresetsSubmenu(CCSPlayerController* pPlayer, IBaseMenu* pSubmenu)
{
    if (!m_host || !pSubmenu)
    {
        return;
    }

    pSubmenu->AddMenuOption(m_host->TranslateFor(pPlayer, "admin.menu.preset_off"), [this](CCSPlayerController* ctrl, ChatMenuOption&) {
        if (!m_host)
        {
            return;
        }
        m_host->SetRuntimePreset("");
        m_host->SendChatFormatted(ctrl, m_host->TranslateFor(ctrl, "admin.preset_cleared"));
        OpenAdminMenu(ctrl);
    }).CloseOnSelect = true;

    const auto& presets = m_host->ConfigMgr().Config().presets;
    for (const auto& [name, bundle] : presets)
    {
        (void)bundle;
        std::string label = name;
        if (m_host->RuntimePreset() == name)
        {
            label += " *";
        }
        pSubmenu->AddMenuOption(std::move(label), [this, preset = name](CCSPlayerController* ctrl, ChatMenuOption&) {
            if (!m_host)
            {
                return;
            }
            if (m_host->SetRuntimePreset(preset))
            {
                m_host->SendChatFormatted(ctrl, m_host->TranslateFor(ctrl, "admin.preset_applied", {preset}));
            }
            OpenAdminMenu(ctrl);
        }).CloseOnSelect = true;
    }
}

void MenuController::BuildRuleTogglesSubmenu(CCSPlayerController* pPlayer, IBaseMenu* pSubmenu)
{
    if (!m_host || !pSubmenu)
    {
        return;
    }

    const ResolvedMapConfig& rules = m_host->ActiveRules();
    auto stateStr = [&](bool on) {
        return m_host->TranslateFor(pPlayer, on ? "menu.state_on" : "menu.state_off");
    };

    const bool hsOnly = [&]() {
        const auto* r = rules.FindWeaponRule("*");
        return r && r->onlyHeadshot.value_or(false);
    }();
    pSubmenu->AddMenuOption(m_host->TranslateFor(pPlayer, "admin.toggle.hs_only", {stateStr(hsOnly)}), [this](CCSPlayerController* ctrl, ChatMenuOption&) {
        if (!m_host) return;
        WeaponRule& globalRule = m_host->ActiveRulesMut().weaponDatas["*"];
        const bool next = !globalRule.onlyHeadshot.value_or(false);
        globalRule.onlyHeadshot = next;
        m_host->ReapplyCurrentMapRules("Admin toggle HeadshotOnly");
        OpenAdminMenu(ctrl);
    }).CloseOnSelect = false;

    const bool unlimAmmo = [&]() {
        const auto* r = rules.FindWeaponRule("*");
        return r && r->unlimitedAmmo.value_or(false);
    }();
    pSubmenu->AddMenuOption(m_host->TranslateFor(pPlayer, "admin.toggle.unlim_ammo", {stateStr(unlimAmmo)}), [this](CCSPlayerController* ctrl, ChatMenuOption&) {
        if (!m_host) return;
        WeaponRule& globalRule = m_host->ActiveRulesMut().weaponDatas["*"];
        const bool next = !globalRule.unlimitedAmmo.value_or(false);
        globalRule.unlimitedAmmo = next;
        m_host->ReapplyCurrentMapRules("Admin toggle UnlimitedAmmo");
        OpenAdminMenu(ctrl);
    }).CloseOnSelect = false;

    const bool menuOn = rules.weaponMenu.has_value() && rules.weaponMenu->enabled.value_or(false);
    pSubmenu->AddMenuOption(m_host->TranslateFor(pPlayer, "admin.toggle.weapon_menu", {stateStr(menuOn)}), [this](CCSPlayerController* ctrl, ChatMenuOption&) {
        if (!m_host) return;
        auto& active = m_host->ActiveRulesMut();
        if (!active.weaponMenu.has_value())
        {
            active.weaponMenu = WeaponMenuRule{};
        }
        active.weaponMenu->enabled = !active.weaponMenu->enabled.value_or(false);
        m_host->ReapplyCurrentMapRules("Admin toggle WeaponMenu");
        OpenAdminMenu(ctrl);
    }).CloseOnSelect = false;

    const bool paraOn = rules.parachute.has_value() && rules.parachute->enabled.value_or(false);
    pSubmenu->AddMenuOption(m_host->TranslateFor(pPlayer, "admin.toggle.parachute", {stateStr(paraOn)}), [this](CCSPlayerController* ctrl, ChatMenuOption&) {
        if (!m_host) return;
        auto& active = m_host->ActiveRulesMut();
        if (!active.parachute.has_value())
        {
            active.parachute = ParachuteRule{};
        }
        active.parachute->enabled = !active.parachute->enabled.value_or(false);
        m_host->ReapplyCurrentMapRules("Admin toggle Parachute");
        OpenAdminMenu(ctrl);
    }).CloseOnSelect = false;

    const bool noTeamFlash = rules.utility.has_value() && rules.utility->noTeamFlash.value_or(false);
    pSubmenu->AddMenuOption(m_host->TranslateFor(pPlayer, "admin.toggle.no_team_flash", {stateStr(noTeamFlash)}), [this](CCSPlayerController* ctrl, ChatMenuOption&) {
        if (!m_host) return;
        auto& active = m_host->ActiveRulesMut();
        if (!active.utility.has_value())
        {
            active.utility = UtilityRule{};
        }
        active.utility->noTeamFlash = !active.utility->noTeamFlash.value_or(false);
        m_host->ReapplyCurrentMapRules("Admin toggle NoTeamFlash");
        OpenAdminMenu(ctrl);
    }).CloseOnSelect = false;

    const bool antiSpamOn = rules.antiSpam.has_value() && rules.antiSpam->enabled.value_or(false);
    pSubmenu->AddMenuOption(m_host->TranslateFor(pPlayer, "admin.toggle.antispam", {stateStr(antiSpamOn)}), [this](CCSPlayerController* ctrl, ChatMenuOption&) {
        if (!m_host) return;
        auto& active = m_host->ActiveRulesMut();
        if (!active.antiSpam.has_value())
        {
            active.antiSpam = AntiSpamRule{};
        }
        active.antiSpam->enabled = !active.antiSpam->enabled.value_or(false);
        m_host->ReapplyCurrentMapRules("Admin toggle AntiSpam");
        OpenAdminMenu(ctrl);
    }).CloseOnSelect = false;
}

void MenuController::BuildRestrictionsSubmenu(CCSPlayerController* pPlayer, IBaseMenu* pSubmenu)
{
    if (!m_host || !pSubmenu)
    {
        return;
    }

    const ResolvedMapConfig& rules = m_host->ActiveRules();
    for (const auto& entry : WeaponCatalog::All())
    {
        if (entry.slotCategory == WeaponSlotCategory::Knife ||
            entry.slotCategory == WeaponSlotCategory::Equipment)
        {
            continue;
        }
        const std::string cls = entry.classname;
        const WeaponRule* rule = rules.FindWeaponRule(cls);
        const bool blocked = rule && rule->blockUsing.value_or(false);
        std::string label = std::string(entry.displayName) + (blocked ? " [BLOCKED]" : " [OK]");

        pSubmenu->AddMenuOption(std::move(label), [this, cls](CCSPlayerController* ctrl, ChatMenuOption&) {
            if (!m_host) return;
            WeaponRule& wRule = m_host->ActiveRulesMut().weaponDatas[cls];
            const bool next = !wRule.blockUsing.value_or(false);
            wRule.blockUsing = next;
            m_host->ReapplyCurrentMapRules("Admin toggle BlockUsing");
            OpenAdminMenu(ctrl);
        }).CloseOnSelect = false;
    }
}

} // namespace sourcesystem
