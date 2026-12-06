#pragma once

#include "features/plugin_context.h"

#include <source2mod/ISource2ModConVars.h>
#include <source2mod/ISource2ModEvents.h>
#include <source2mod/ISource2ModHooks.h>
#include <source2mod/sdk/schema/classes/CDynamicProp.h>

#include <map>
#include <string>
#include <vector>

namespace sourcesystem
{

class ParachuteHandler
{
public:
    void Initialize(IRuntimeHost* host);
    void Shutdown();

    void OnMapRulesApplied();
    void OnMapShutdown();
    void CleanupForPlayer(int slot);
    void ResetOnSpawn(CCSPlayerController* pPlayer);
    std::vector<std::string> GetModelsToPrecache() const;

private:
    struct ParachuteState
    {
        CHandle<CDynamicProp> entityHandle;
        bool flying = false;
    };

    void OnGameFrame(bool simulating, bool firstTick, bool lastTick);
    Action OnPlayerDeathOrTeam(IGameEvent* pEvent, bool post, bool& dontBroadcast);

    bool IsParachuteActive() const;
    float GetNormalGravityScale() const;
    void CleanupAllActive();
    void SyncVisual(ParachuteState& state, CCSPlayerPawn* pPawn, bool hasModel, const std::string& modelPath);
    CHandle<CDynamicProp> CreateParachuteProp(CCSPlayerPawn* pPawn, const std::string& modelPath);
    void RemoveParachuteProp(ParachuteState& state);
    void ResetState(ParachuteState& state, CCSPlayerPawn* pPawn, float normalGravityScale);
    static void SetGravityScale(CCSPlayerPawn* pPawn, float scale);

    IRuntimeHost* m_host = nullptr;
    uint16_t m_cvarIdx = SOURCE2MOD_INVALID_CONVAR_INDEX;
    Source2ModHookId m_gameFrameHook = 0;
    Source2ModHookId m_clientPutInServerHook = 0;
    Source2ModConVarHookId m_convarHook = 0;
    Source2ModEventHookId m_deathHook = 0;
    Source2ModEventHookId m_teamHook = 0;
    bool m_wasEnabled = false;

    std::map<int, ParachuteState> m_states;
};

} // namespace sourcesystem
