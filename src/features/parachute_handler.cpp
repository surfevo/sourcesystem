#include "features/parachute_handler.h"
#include "core/jsonc.h"
#include "core/map_rule_resolver.h"

#include <source2mod/ISource2ModApi.h>
#include <source2mod/ISource2ModEntities.h>
#include <source2mod/ISource2ModPlugin.h>
#include <source2mod/sdk/schema/classes/CCSPlayerController.h>
#include <source2mod/sdk/schema/classes/CCSPlayerPawn.h>
#include <source2mod/sdk/schema/classes/CCSPlayer_HostageServices.h>
#include <source2mod/sdk/schema/classes/CCSPlayer_MovementServices.h>

#include <set>

SOURCE2MOD_GLOBALVARS();

namespace sourcesystem
{

void ParachuteHandler::Initialize(IRuntimeHost* host)
{
    m_host = host;

    if (g_pSource2ModConVars)
    {
        bool defVal = true;
        m_cvarIdx = g_pSource2ModConVars->CreateConVar(
            "sv_parachute",
            EConVarType_Bool,
            "Enable/Disable Parachute",
            FCVAR_RELEASE | FCVAR_CLIENT_CAN_EXECUTE | FCVAR_GAMEDLL,
            false,
            false,
            &defVal,
            nullptr,
            nullptr);

        m_convarHook = HOOK_CONVAR_CHANGE([this](ConVarRefAbstract* ref, CSplitScreenSlot, const char*, const char*) {
            if (!ref || !ref->GetName() || !EqualsIgnoreCase(ref->GetName(), "sv_parachute"))
                return;
            if (!IsParachuteActive())
            {
                m_wasEnabled = false;
                CleanupAllActive();
            }
        });
    }

    m_wasEnabled = IsParachuteActive();

    if (g_pSource2ModHooks)
    {
        m_gameFrameHook = g_pSource2ModHooks->Hook(
            HookPoint::GameFrame,
            HookTarget::All(),
            [this](GameFrameContext& ctx, bool post) -> HookReturn<void> {
                if (post)
                    OnGameFrame(ctx.simulating, ctx.firstTick, ctx.lastTick);
                return Action::Ignore;
            },
            true);

        m_clientPutInServerHook = g_pSource2ModHooks->Hook(
            HookPoint::ClientPutInServer,
            HookTarget::All(),
            [this](ClientPutInServerContext& ctx, bool post) -> HookReturn<void> {
                if (post && ctx.slot.IsValid())
                    m_states[ctx.slot.Get()];
                return Action::Ignore;
            },
            true);
    }

    if (g_pSource2ModEvents)
    {
        m_deathHook = HOOK_GAME_EVENT("player_death", [this](IGameEvent* e, bool post, bool& db) {
            return OnPlayerDeathOrTeam(e, post, db);
        }, true);
        m_teamHook = HOOK_GAME_EVENT("player_team", [this](IGameEvent* e, bool post, bool& db) {
            return OnPlayerDeathOrTeam(e, post, db);
        }, true);
    }

    if (CGlobalVars* gv = g_pSource2ModAPI->GetGlobalVars())
    {
        for (int i = 0; i < gv->maxClients; ++i)
        {
            if (CCSPlayerController* pc = CBasePlayerController::FromSlot(i); pc && pc->IsConnected())
                m_states[i];
        }
    }
}

void ParachuteHandler::Shutdown()
{
    CleanupAllActive();
    m_states.clear();

    if (g_pSource2ModHooks)
    {
        if (m_gameFrameHook != 0) { g_pSource2ModHooks->Unhook(m_gameFrameHook); m_gameFrameHook = 0; }
        if (m_clientPutInServerHook != 0) { g_pSource2ModHooks->Unhook(m_clientPutInServerHook); m_clientPutInServerHook = 0; }
    }
    if (g_pSource2ModConVars && m_convarHook != 0)
    {
        g_pSource2ModConVars->UnhookConVarChange(m_convarHook);
        m_convarHook = 0;
    }
    if (g_pSource2ModEvents)
    {
        if (m_deathHook != 0) { g_pSource2ModEvents->UnhookGameEvent(m_deathHook); m_deathHook = 0; }
        if (m_teamHook != 0) { g_pSource2ModEvents->UnhookGameEvent(m_teamHook); m_teamHook = 0; }
    }

    m_host = nullptr;
}

void ParachuteHandler::OnMapRulesApplied()
{
    if (!IsParachuteActive())
    {
        m_wasEnabled = false;
        CleanupAllActive();
    }
}

void ParachuteHandler::OnMapShutdown()
{
    CleanupAllActive();
    m_states.clear();
}

void ParachuteHandler::CleanupForPlayer(int slot)
{
    auto it = m_states.find(slot);
    if (it == m_states.end())
        return;
    CCSPlayerController* pc = CBasePlayerController::FromSlot(slot);
    CCSPlayerPawn* pawn = pc ? pc->GetPlayerPawn() : nullptr;
    ResetState(it->second, pawn, GetNormalGravityScale());
    m_states.erase(it);
}

void ParachuteHandler::ResetOnSpawn(CCSPlayerController* pPlayer)
{
    if (!pPlayer)
        return;
    int slot = pPlayer->GetSlot();
    auto it = m_states.find(slot);
    if (it != m_states.end())
    {
        ResetState(it->second, pPlayer->GetPlayerPawn(), GetNormalGravityScale());
        return;
    }
    m_states[slot];
}

std::vector<std::string> ParachuteHandler::GetModelsToPrecache() const
{
    std::vector<std::string> out;
    if (!m_host)
        return out;

    std::set<std::string> seen;
    auto tryAdd = [&](const std::optional<ParachuteRule>& pr) {
        if (!pr.has_value() || !pr->model.has_value())
            return;
        std::string m = ParachuteKinematics::NormalizeTrimmedSetting(*pr->model);
        if (!m.empty() && seen.insert(ToLowerAscii(m)).second)
            out.push_back(std::move(m));
    };

    const auto& cfg = m_host->ConfigMgr().Config();
    tryAdd(cfg.main.parachute);
    tryAdd(m_host->ActiveRules().parachute);
    for (const auto& kv : cfg.presets)
        tryAdd(kv.second.parachute);
    for (const auto& prof : cfg.mapProfiles)
        tryAdd(prof.parachute);

    return out;
}

bool ParachuteHandler::IsParachuteActive() const
{
    bool cvarOn = true;
    if (g_pSource2ModConVars && m_cvarIdx != SOURCE2MOD_INVALID_CONVAR_INDEX)
        cvarOn = g_pSource2ModConVars->GetBool(m_cvarIdx);

    bool ruleOn = true;
    if (m_host && m_host->ActiveRules().parachute.has_value() && m_host->ActiveRules().parachute->enabled.has_value())
        ruleOn = *m_host->ActiveRules().parachute->enabled;

    return cvarOn && ruleOn;
}

float ParachuteHandler::GetNormalGravityScale() const
{
    if (m_host && m_host->ActiveRules().player.has_value())
    {
        const auto& pr = *m_host->ActiveRules().player;
        if (pr.enabled != false && pr.gravityScale.has_value() && *pr.gravityScale > 0.0f)
            return *pr.gravityScale;
    }
    return ParachuteKinematics::kNormalGravityScale;
}

Action ParachuteHandler::OnPlayerDeathOrTeam(IGameEvent* pEvent, bool post, bool&)
{
    if (!post || !pEvent)
        return Action::Ignore;
    auto* pPlayer = static_cast<CCSPlayerController*>(pEvent->GetPlayerController("userid"));
    if (pPlayer)
        ResetOnSpawn(pPlayer);
    return Action::Ignore;
}

void ParachuteHandler::OnGameFrame(bool simulating, bool, bool)
{
    if (!simulating || !m_host || m_host->IsUnloaded())
        return;

    if (!IsParachuteActive())
    {
        if (m_wasEnabled)
        {
            m_wasEnabled = false;
            CleanupAllActive();
        }
        return;
    }

    m_wasEnabled = true;
    if (m_states.empty())
        return;

    const auto& ruleOpt = m_host->ActiveRules().parachute;
    float fallSpeed = (ruleOpt.has_value() && ruleOpt->fallSpeed.has_value()) ? *ruleOpt->fallSpeed : 85.0f;
    bool linear = (ruleOpt.has_value() && ruleOpt->linear.has_value()) ? *ruleOpt->linear : true;
    float decrease = (ruleOpt.has_value() && ruleOpt->decrease.has_value()) ? *ruleOpt->decrease : 0.0f;
    bool disableWithHostage = (ruleOpt.has_value() && ruleOpt->disableWhenCarryingHostage.has_value()) ? *ruleOpt->disableWhenCarryingHostage : false;
    std::string modelPath = (ruleOpt.has_value() && ruleOpt->model.has_value())
                                ? ParachuteKinematics::NormalizeTrimmedSetting(*ruleOpt->model)
                                : "";
    std::string adminFlag = (ruleOpt.has_value() && ruleOpt->adminFlag.has_value())
                                ? ParachuteKinematics::NormalizeTrimmedSetting(*ruleOpt->adminFlag)
                                : "";
    bool hasModel = !modelPath.empty();
    bool requiresAdminFlag = !adminFlag.empty();
    float normalGravity = GetNormalGravityScale();

    CGlobalVars* gv = g_pSource2ModAPI->GetGlobalVars();
    if (!gv)
        return;

    for (int i = 0; i < gv->maxClients; ++i)
    {
        auto it = m_states.find(i);
        if (it == m_states.end())
            continue;

        CCSPlayerController* pPlayer = CBasePlayerController::FromSlot(i);
        if (!pPlayer || !pPlayer->IsConnected())
            continue;

        CCSPlayerPawn* pPawn = pPlayer->GetPlayerPawn();
        if (!pPawn || !pPawn->IsAlive())
        {
            if (it->second.flying)
                ResetState(it->second, pPawn, normalGravity);
            continue;
        }

        if (!m_host->IsPlayerParachutePrefEnabled(pPlayer))
        {
            if (it->second.flying)
                ResetState(it->second, pPawn, normalGravity);
            continue;
        }

        auto* ms = static_cast<CCSPlayer_MovementServices*>(pPawn->m_pMovementServices());
        bool holdingUse = ms && ((ms->m_nButtons().m_pButtonStates()[0] & static_cast<uint64_t>(IN_USE)) != 0);
        if (!holdingUse)
        {
            if (it->second.flying)
                ResetState(it->second, pPawn, normalGravity);
            continue;
        }

        if (requiresAdminFlag && !m_host->PlayerHasAnyFlag(pPlayer, {adminFlag}))
        {
            if (it->second.flying)
                ResetState(it->second, pPawn, normalGravity);
            continue;
        }

        bool isGrounded = (pPawn->m_hGroundEntity().Get() != nullptr) || pPawn->HasFlags(FL_ONGROUND);
        bool carryingHostage = false;
        if (disableWithHostage)
        {
            if (auto* hs = pPawn->m_pHostageServices())
                carryingHostage = (hs->m_hCarriedHostageProp().Get() != nullptr) || (hs->m_hCarriedHostage().Get() != nullptr);
        }

        if (isGrounded || carryingHostage)
        {
            if (it->second.flying)
                ResetState(it->second, pPawn, normalGravity);
            continue;
        }

        Vector vel = pPawn->GetAbsVelocity();
        if (vel.z >= 0.0f)
        {
            if (it->second.flying)
                SetGravityScale(pPawn, normalGravity);
            continue;
        }

        if (!it->second.flying)
            m_host->Stats().parachuteActivations++;

        SyncVisual(it->second, pPawn, hasModel, modelPath);

        vel.z = ParachuteKinematics::ComputeNextFallVelocity(vel.z, fallSpeed, decrease, linear);
        pPawn->SetAbsVelocity(vel);
        SetGravityScale(pPawn, ParachuteKinematics::kGlidingGravityScale);
        it->second.flying = true;
    }
}

void ParachuteHandler::CleanupAllActive()
{
    float normalGravity = GetNormalGravityScale();
    for (auto& kv : m_states)
    {
        if (!kv.second.flying && kv.second.entityHandle.Get() == nullptr)
            continue;
        CCSPlayerController* pc = CBasePlayerController::FromSlot(kv.first);
        CCSPlayerPawn* pawn = pc ? pc->GetPlayerPawn() : nullptr;
        ResetState(kv.second, pawn, normalGravity);
    }
}

void ParachuteHandler::SyncVisual(ParachuteState& state, CCSPlayerPawn* pPawn, bool hasModel, const std::string& modelPath)
{
    if (hasModel)
    {
        if (state.entityHandle.Get() == nullptr)
            state.entityHandle = CreateParachuteProp(pPawn, modelPath);
        return;
    }

    if (state.entityHandle.Get() != nullptr)
        RemoveParachuteProp(state);
}

CHandle<CDynamicProp> ParachuteHandler::CreateParachuteProp(CCSPlayerPawn* pPawn, const std::string& modelPath)
{
    if (!pPawn || modelPath.empty())
        return CHandle<CDynamicProp>{};

    Vector origin = pPawn->GetAbsOrigin();
    CDynamicProp* pProp = CDynamicProp::New("prop_dynamic_override", true, &origin, nullptr, [&](CEntityKeyValues* kv) {
        kv->SetString("model", modelPath.c_str());
    });
    if (!pProp)
        return CHandle<CDynamicProp>{};

    pProp->m_bCreateNonSolid = true;
    pProp->AcceptInput("SetParent", pPawn, pPawn, "!activator", HookChain::Run);
    return pProp->GetHandle();
}

void ParachuteHandler::RemoveParachuteProp(ParachuteState& state)
{
    if (CDynamicProp* pProp = state.entityHandle.Get())
        pProp->Remove(HookChain::Run);
    state.entityHandle = CHandle<CDynamicProp>{};
}

void ParachuteHandler::ResetState(ParachuteState& state, CCSPlayerPawn* pPawn, float normalGravityScale)
{
    RemoveParachuteProp(state);
    state.flying = false;
    if (pPawn)
        SetGravityScale(pPawn, normalGravityScale);
}

void ParachuteHandler::SetGravityScale(CCSPlayerPawn* pPawn, float scale)
{
    if (!pPawn)
        return;
    if (ParachuteKinematics::AreGravityScalesEqual(pPawn->m_flGravityScale(), scale) &&
        ParachuteKinematics::AreGravityScalesEqual(pPawn->m_flActualGravityScale(), scale))
    {
        return;
    }
    pPawn->m_flGravityScale = scale;
    pPawn->m_flActualGravityScale = scale;
}

} // namespace sourcesystem
