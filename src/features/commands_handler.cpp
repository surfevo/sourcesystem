#include "features/commands_handler.h"

#include "core/config_manager.h"
#include "core/jsonc.h"
#include "core/map_rule_resolver.h"
#include "core/weapon_catalog.h"
#include "features/antispam_handler.h"
#include "features/menu_controller.h"
#include "features/player_prefs.h"

#include <sstream>

SOURCE2MOD_GLOBALVARS();

namespace sourcesystem
{

void CommandsHandler::Initialize(
    IRuntimeHost* host,
    MenuController* menu,
    AntiSpamHandler* antiSpam,
    PlayerPrefsManager* prefs)
{
    m_host = host;
    m_menu = menu;
    m_antiSpam = antiSpam;
    m_prefs = prefs;

    if (!g_pSource2ModCommands)
    {
        return;
    }

    // Player commands (clean sm_ standard)
    m_cmdIds.push_back(g_pSource2ModCommands->RegisterConCommand(
        "sm_guns",
        [this](const Source2ModCommandContext& ctx, const Source2ModCommandArgs& args, bool post) {
            if (!post) HandleGunsCommand(ctx, args);
        }));

    for (const char* chatAlias : {"silah", "weapons", "weapon", "pistol"})
    {
        m_chatIds.push_back(g_pSource2ModCommands->RegisterChatListener(
            chatAlias,
            [this](const Source2ModCommandContext& ctx, const Source2ModCommandArgs& args, bool post) {
                if (!post) HandleGunsCommand(ctx, args);
            }));
    }

    m_cmdIds.push_back(g_pSource2ModCommands->RegisterConCommand(
        "sm_parachute",
        [this](const Source2ModCommandContext& ctx, const Source2ModCommandArgs&, bool post) {
            if (!post) HandleParachuteCommand(ctx);
        }));

    m_chatIds.push_back(g_pSource2ModCommands->RegisterChatListener(
        "parasut",
        [this](const Source2ModCommandContext& ctx, const Source2ModCommandArgs&, bool post) {
            if (!post) HandleParachuteCommand(ctx);
        }));

    // Quick weapon chat shortcuts (!ak, !m4, !awp, etc.)
    for (const auto& [alias, classname] : WeaponCatalog::ShortAliases())
    {
        std::string cls(classname);
        m_chatIds.push_back(g_pSource2ModCommands->RegisterChatListener(
            alias,
            [this, cls](const Source2ModCommandContext& ctx, const Source2ModCommandArgs&, bool post) {
                if (!post) HandleQuickWeaponAlias(ctx, cls);
            }));
    }

    // Admin commands
    m_cmdIds.push_back(g_pSource2ModCommands->RegisterConCommand(
        "sm_sourcesystem",
        [this](const Source2ModCommandContext& ctx, const Source2ModCommandArgs& args, bool post) {
            if (!post) HandleRootCommand(ctx, args);
        },
        "sourcesystem.admin"));

    m_cmdIds.push_back(g_pSource2ModCommands->RegisterConCommand(
        "sm_ss",
        [this](const Source2ModCommandContext& ctx, const Source2ModCommandArgs& args, bool post) {
            if (!post) HandleRootCommand(ctx, args);
        },
        "sourcesystem.admin"));

    m_cmdIds.push_back(g_pSource2ModCommands->RegisterConCommand(
        "sm_ss_reload",
        [this](const Source2ModCommandContext& ctx, const Source2ModCommandArgs&, bool post) {
            if (!post) HandleReload(ctx);
        },
        "sourcesystem.reload"));

    m_cmdIds.push_back(g_pSource2ModCommands->RegisterConCommand(
        "sm_ss_info",
        [this](const Source2ModCommandContext& ctx, const Source2ModCommandArgs&, bool post) {
            if (!post) HandleInfo(ctx);
        },
        "sourcesystem.info"));

    m_cmdIds.push_back(g_pSource2ModCommands->RegisterConCommand(
        "sm_ss_preset",
        [this](const Source2ModCommandContext& ctx, const Source2ModCommandArgs& args, bool post) {
            if (!post) HandlePreset(ctx, args.ArgC() >= 2 ? args.Arg(1) : "");
        },
        "sourcesystem.admin"));

    m_cmdIds.push_back(g_pSource2ModCommands->RegisterConCommand(
        "sm_ss_simulate",
        [this](const Source2ModCommandContext& ctx, const Source2ModCommandArgs& args, bool post) {
            if (!post)
            {
                std::string mapArg = args.ArgC() >= 2 ? args.Arg(1) : "";
                std::string weaponArg = args.ArgC() >= 3 ? args.Arg(2) : "";
                HandleSimulate(ctx, mapArg, weaponArg);
            }
        },
        "sourcesystem.info"));

    m_cmdIds.push_back(g_pSource2ModCommands->RegisterConCommand(
        "sm_ss_validate",
        [this](const Source2ModCommandContext& ctx, const Source2ModCommandArgs&, bool post) {
            if (!post) HandleValidate(ctx);
        },
        "sourcesystem.admin"));

    m_cmdIds.push_back(g_pSource2ModCommands->RegisterConCommand(
        "sm_ss_stats",
        [this](const Source2ModCommandContext& ctx, const Source2ModCommandArgs&, bool post) {
            if (!post) HandleStats(ctx);
        },
        "sourcesystem.info"));

    m_cmdIds.push_back(g_pSource2ModCommands->RegisterConCommand(
        "sm_cleanweapons",
        [this](const Source2ModCommandContext& ctx, const Source2ModCommandArgs&, bool post) {
            if (!post) HandleCleanWeapons(ctx);
        },
        "sourcesystem.admin"));

    m_cmdIds.push_back(g_pSource2ModCommands->RegisterConCommand(
        "sm_antispam",
        [this](const Source2ModCommandContext& ctx, const Source2ModCommandArgs& args, bool post) {
            if (!post) HandleAntiSpam(ctx, args.ArgC() >= 2 ? args.Arg(1) : "");
        },
        "sourcesystem.admin"));
}

void CommandsHandler::Shutdown()
{
    if (g_pSource2ModCommands)
    {
        for (auto id : m_cmdIds)
        {
            g_pSource2ModCommands->UnregisterConCommand(id);
        }
        for (auto id : m_chatIds)
        {
            g_pSource2ModCommands->UnregisterChatListener(id);
        }
    }
    m_cmdIds.clear();
    m_chatIds.clear();
    m_host = nullptr;
    m_menu = nullptr;
    m_antiSpam = nullptr;
    m_prefs = nullptr;
}

CCSPlayerController* CommandsHandler::ResolveInvoker(const Source2ModCommandContext& ctx) const
{
    const int slot = ctx.GetPlayerSlot().Get();
    if (slot < 0)
    {
        return nullptr;
    }
    return CBasePlayerController::FromSlot(slot);
}

void CommandsHandler::ReplyFormatted(const Source2ModCommandContext& ctx, std::string_view taggedMessage) const
{
    CCSPlayerController* pPlayer = ResolveInvoker(ctx);
    if (ctx.IsFromChat() && pPlayer && m_host)
    {
        m_host->SendChatFormatted(pPlayer, taggedMessage);
        return;
    }

    if (g_pSource2ModCommands)
    {
        std::string plain = ConfigManager::StripColorTags(taggedMessage);
        g_pSource2ModCommands->ReplyToCommand(ctx, plain.c_str());
    }
}

void CommandsHandler::ReplyPlain(const Source2ModCommandContext& ctx, std::string_view plainMessage) const
{
    if (g_pSource2ModCommands)
    {
        std::string copy(plainMessage);
        g_pSource2ModCommands->ReplyToCommand(ctx, copy.c_str());
    }
}

void CommandsHandler::HandleGunsCommand(const Source2ModCommandContext& ctx, const Source2ModCommandArgs& args)
{
    if (!m_host)
    {
        return;
    }

    CCSPlayerController* pPlayer = ResolveInvoker(ctx);
    if (!pPlayer || !pPlayer->IsConnected())
    {
        ReplyPlain(ctx, "This command can only be used in-game by a player.");
        return;
    }

    // Support "!guns ak" / "sm_guns awp" quick selection argument
    if (args.ArgC() >= 2)
    {
        std::string resolved = WeaponCatalog::ResolveShortAlias(args.Arg(1));
        if (!resolved.empty())
        {
            HandleQuickWeaponAlias(ctx, resolved);
            return;
        }
    }

    if (m_host->OpenPlayerWeaponMenu(pPlayer, true))
    {
        m_host->Stats().menuOpens++;
    }
}

void CommandsHandler::HandleParachuteCommand(const Source2ModCommandContext& ctx)
{
    if (!m_host)
    {
        return;
    }

    CCSPlayerController* pPlayer = ResolveInvoker(ctx);
    if (!pPlayer || !pPlayer->IsConnected())
    {
        ReplyPlain(ctx, "This command can only be used in-game by a player.");
        return;
    }

    m_host->TogglePlayerParachutePref(pPlayer);
    const bool enabled = m_host->IsPlayerParachutePrefEnabled(pPlayer);
    ReplyFormatted(ctx, m_host->TranslateFor(pPlayer, enabled ? "parachute.enabled" : "parachute.disabled"));
}

void CommandsHandler::HandleQuickWeaponAlias(const Source2ModCommandContext& ctx, const std::string& weaponClassname)
{
    if (!m_host || !m_prefs)
    {
        return;
    }

    const ResolvedMapConfig& rules = m_host->ActiveRules();
    if (!rules.settings.enableQuickWeaponShortcuts.value_or(true))
    {
        return;
    }

    CCSPlayerController* pPlayer = ResolveInvoker(ctx);
    if (!pPlayer || !pPlayer->IsConnected() || pPlayer->IsBot())
    {
        return;
    }

    if (!rules.weaponMenu.has_value() || !rules.weaponMenu->enabled.value_or(false))
    {
        ReplyFormatted(ctx, m_host->TranslateFor(pPlayer, "menu.disabled"));
        return;
    }

    const bool hasBypass = m_host->IsPlayerAdmin(pPlayer, "sourcesystem.bypass");
    if (!hasBypass && !MapRuleResolver::IsWeaponAllowedByMenu(&*rules.weaponMenu, rules, weaponClassname))
    {
        ReplyFormatted(ctx, m_host->TranslateFor(pPlayer, "acquire.blocked_weapon", {WeaponCatalog::GetDisplayName(weaponClassname)}));
        return;
    }

    auto& pref = m_prefs->GetOrCreate(pPlayer);
    if (WeaponCatalog::IsPrimaryWeapon(weaponClassname))
    {
        pref.selectedPrimary = weaponClassname;
    }
    else if (WeaponCatalog::IsPistolWeapon(weaponClassname))
    {
        pref.selectedPistol = weaponClassname;
    }
    m_prefs->Save(pPlayer);

    const bool gave = m_host->TryGiveMenuWeapon(pPlayer, weaponClassname, true);
    m_host->Stats().quickShortcutsUsed++;
    std::string disp = WeaponCatalog::GetDisplayName(weaponClassname);
    ReplyFormatted(ctx, m_host->TranslateFor(pPlayer, gave ? "menu.selected_given" : "menu.selected_saved", {disp}));
}

void CommandsHandler::HandleRootCommand(const Source2ModCommandContext& ctx, const Source2ModCommandArgs& args)
{
    if (args.ArgC() < 2)
    {
        CCSPlayerController* pPlayer = ResolveInvoker(ctx);
        if (pPlayer && pPlayer->IsConnected() && m_menu)
        {
            m_menu->OpenAdminMenu(pPlayer);
        }
        else
        {
            HandleInfo(ctx);
        }
        return;
    }

    std::string sub = ToLowerAscii(args.Arg(1));
    if (sub == "reload")
    {
        HandleReload(ctx);
    }
    else if (sub == "info" || sub == "status")
    {
        HandleInfo(ctx);
    }
    else if (sub == "preset")
    {
        HandlePreset(ctx, args.ArgC() >= 3 ? args.Arg(2) : "");
    }
    else if (sub == "simulate" || sub == "sim")
    {
        HandleSimulate(ctx, args.ArgC() >= 3 ? args.Arg(2) : "", args.ArgC() >= 4 ? args.Arg(3) : "");
    }
    else if (sub == "validate")
    {
        HandleValidate(ctx);
    }
    else if (sub == "stats")
    {
        HandleStats(ctx);
    }
    else if (sub == "clean" || sub == "cleanweapons")
    {
        HandleCleanWeapons(ctx);
    }
    else if (sub == "antispam")
    {
        HandleAntiSpam(ctx, args.ArgC() >= 3 ? args.Arg(2) : "");
    }
    else if (sub == "menu")
    {
        CCSPlayerController* pPlayer = ResolveInvoker(ctx);
        if (pPlayer && m_menu)
        {
            m_menu->OpenAdminMenu(pPlayer);
        }
    }
    else
    {
        ReplyPlain(ctx, "Usage: sm_ss <menu|reload|info|preset <name|off>|simulate <map> [weapon]|validate|stats|clean|antispam>");
    }
}

void CommandsHandler::HandleReload(const Source2ModCommandContext& ctx)
{
    if (!m_host)
    {
        return;
    }
    m_host->ReloadAllConfigs();
    CCSPlayerController* pPlayer = ResolveInvoker(ctx);
    ReplyFormatted(ctx, m_host->TranslateFor(pPlayer, "admin.reloaded"));
}

void CommandsHandler::HandleInfo(const Source2ModCommandContext& ctx)
{
    if (!m_host)
    {
        return;
    }

    const ResolvedMapConfig& rules = m_host->ActiveRules();
    const MatchContext match = m_host->GetMatchContext();

    std::string layersJoined;
    for (size_t i = 0; i < rules.appliedLayers.size(); ++i)
    {
        if (i > 0) layersJoined += ", ";
        layersJoined += rules.appliedLayers[i];
    }
    if (layersJoined.empty())
    {
        layersJoined = "(none)";
    }

    std::string presetStr = m_host->RuntimePreset().empty() ? "none" : m_host->RuntimePreset();
    const char* uiMode = (rules.settings.useCustomHudMenu.value_or(true) && m_host->CustomHudManager())
        ? "CustomHUD"
        : "CenterHTML";

    std::ostringstream oss;
    oss << "[SourceSystem] Map=" << m_host->CurrentMapName()
        << " | Layers=[" << layersJoined << "]"
        << " | Preset=" << presetStr
        << " | WeaponRules=" << rules.weaponDatas.size()
        << " | GroupQuotas=" << rules.weaponGroupQuotas.size()
        << " | Menu=" << (rules.weaponMenu && rules.weaponMenu->enabled.value_or(false) ? "ON" : "OFF")
        << " (" << uiMode << ")"
        << " | Round=" << match.roundNumber
        << (match.isWarmup ? " [WARMUP]" : "")
        << (match.isPistolRound ? " [PISTOL]" : "");

    ReplyPlain(ctx, oss.str());
}

void CommandsHandler::HandlePreset(const Source2ModCommandContext& ctx, std::string_view arg)
{
    if (!m_host)
    {
        return;
    }

    CCSPlayerController* pPlayer = ResolveInvoker(ctx);
    std::string clean = TrimAscii(arg);
    if (clean.empty())
    {
        std::string list;
        for (const auto& [name, bundle] : m_host->ConfigMgr().Config().presets)
        {
            (void)bundle;
            if (!list.empty()) list += ", ";
            list += name;
        }
        if (list.empty()) list = "(none)";
        ReplyPlain(ctx, "Active preset: " + (m_host->RuntimePreset().empty() ? std::string("none") : m_host->RuntimePreset()) + " | Available: " + list);
        return;
    }

    std::string lower = ToLowerAscii(clean);
    if (lower == "off" || lower == "none" || lower == "clear")
    {
        m_host->SetRuntimePreset("");
        ReplyFormatted(ctx, m_host->TranslateFor(pPlayer, "admin.preset_cleared"));
        return;
    }

    if (m_host->SetRuntimePreset(clean))
    {
        ReplyFormatted(ctx, m_host->TranslateFor(pPlayer, "admin.preset_applied", {clean}));
    }
    else
    {
        ReplyFormatted(ctx, m_host->TranslateFor(pPlayer, "admin.preset_not_found", {clean}));
    }
}

void CommandsHandler::HandleSimulate(const Source2ModCommandContext& ctx, std::string_view mapArg, std::string_view weaponArg)
{
    if (!m_host)
    {
        return;
    }

    std::string targetMap = mapArg.empty() ? m_host->CurrentMapName() : std::string(mapArg);
    const MatchContext match = m_host->GetMatchContext();
    std::vector<std::string> lines = ConfigManager::SimulateForMap(
        m_host->ConfigMgr().Config(),
        targetMap,
        "",
        weaponArg,
        match.isWarmup,
        m_host->RuntimePreset());

    for (const std::string& line : lines)
    {
        ReplyPlain(ctx, line);
    }
}

void CommandsHandler::HandleValidate(const Source2ModCommandContext& ctx)
{
    if (!m_host)
    {
        return;
    }

    std::vector<ValidationIssue> issues = ConfigManager::ValidateConfig(m_host->ConfigMgr().Config());
    if (issues.empty())
    {
        ReplyPlain(ctx, "[SourceSystem] Config validation passed with 0 issues.");
        return;
    }

    int errors = 0;
    int warnings = 0;
    for (const auto& issue : issues)
    {
        if (issue.isError) ++errors;
        else ++warnings;
        ReplyPlain(ctx, std::string(issue.isError ? "[ERROR] " : "[WARN]  ") + issue.source + ": " + issue.message);
    }

    ReplyPlain(ctx, "[SourceSystem] Validation finished: " + std::to_string(errors) + " errors, " + std::to_string(warnings) + " warnings.");
}

void CommandsHandler::HandleStats(const Source2ModCommandContext& ctx)
{
    if (!m_host)
    {
        return;
    }

    const StatsTracker& st = m_host->Stats();
    std::ostringstream oss;
    oss << "[SourceSystem Stats] KillsRewarded=" << st.killsRewarded
        << " | DmgModified=" << st.damageModified
        << " | DmgBlocked=" << st.damageBlocked
        << " | Refills=" << st.grenadeRefills
        << " | AcqBlocked=" << (st.acquireBlockedByRule + st.acquireBlockedByQuota)
        << " | DropBlocked=" << (st.dropBlocked + st.dropSpamBlocked)
        << " | BuySpamBlocked=" << st.buySpamBlocked
        << " | GroundCleaned=" << (st.groundItemsCleaned + st.decoyProjectilesCleaned)
        << " | ParachuteUses=" << st.parachuteActivations
        << " | MenuOpens=" << st.menuOpens
        << " | MenuSelections=" << st.menuSelections
        << " | QuickShortcuts=" << st.quickShortcutsUsed
        << " | ConfigReloads=" << st.configReloads;
    ReplyPlain(ctx, oss.str());
}

void CommandsHandler::HandleCleanWeapons(const Source2ModCommandContext& ctx)
{
    if (!m_host || !m_antiSpam)
    {
        return;
    }
    const int removed = m_antiSpam->CleanAllGroundItems();
    CCSPlayerController* pPlayer = ResolveInvoker(ctx);
    ReplyFormatted(ctx, m_host->TranslateFor(pPlayer, "antispam.cleaned", {std::to_string(removed)}));
}

void CommandsHandler::HandleAntiSpam(const Source2ModCommandContext& ctx, std::string_view subArg)
{
    if (!m_host || !m_antiSpam)
    {
        return;
    }

    std::string sub = ToLowerAscii(subArg);
    if (sub == "clean")
    {
        HandleCleanWeapons(ctx);
        return;
    }

    if (sub == "toggle")
    {
        auto& active = m_host->ActiveRulesMut();
        if (!active.antiSpam.has_value())
        {
            active.antiSpam = AntiSpamRule{};
        }
        const bool next = !active.antiSpam->enabled.value_or(true);
        active.antiSpam->enabled = next;
        m_host->ReapplyCurrentMapRules("sm_antispam toggle");
        ReplyPlain(ctx, std::string("[SourceSystem] AntiSpam is now ") + (next ? "ON" : "OFF"));
        return;
    }

    ResolvedAntiSpamSettings s = m_antiSpam->GetActiveSettings();
    std::ostringstream oss;
    oss << "[SourceSystem AntiSpam] Enabled=" << (s.enabled ? "ON" : "OFF")
        << " | DropSpam=" << (s.enableDropSpamProtection ? "ON" : "OFF")
        << " | BuySpam=" << (s.enableBuySpamProtection ? "ON" : "OFF")
        << " | GroundCleaner=" << (s.enableGroundCleaner ? "ON" : "OFF")
        << " | TrackedGroundItems=" << m_antiSpam->TrackedGroundItemCount();
    ReplyPlain(ctx, oss.str());
}

} // namespace sourcesystem
