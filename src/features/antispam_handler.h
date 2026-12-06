#pragma once

#include "features/plugin_context.h"

#include <source2mod/ISource2ModCommands.h>
#include <source2mod/ISource2ModEvents.h>
#include <source2mod/ISource2ModScheduler.h>

#include <cstdint>
#include <deque>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace sourcesystem
{

struct ResolvedAntiSpamSettings
{
    bool enabled = true;
    bool enableDropSpamProtection = true;
    float dropCooldownSeconds = 1.2f;
    int maxDropsInWindow = 3;
    float dropWindowSeconds = 4.0f;
    float dropPenaltySeconds = 2.5f;
    bool allowC4DropAlways = true;

    bool enableBuySpamProtection = true;
    float buyCooldownSeconds = 0.5f;
    int maxBuysInWindow = 4;
    float buyWindowSeconds = 3.0f;
    float buyPenaltySeconds = 2.0f;

    bool enableGroundCleaner = true;
    float groundCleanerIntervalSeconds = 2.0f;
    float groundItemLifetimeSeconds = 15.0f;
    float grenadeGroundLifetimeSeconds = 8.0f;
    int maxGroundItemsLimit = 12;
    bool cleanOnRoundStart = true;
    bool cleanOnRoundEnd = false;
    bool cleanDecoyProjectiles = true;
    int maxDecoyProjectilesLimit = 3;
    std::vector<std::string> protectedWeapons = {"weapon_c4"};

    bool notifyPlayerOnBlock = true;
    float warningCooldownSeconds = 2.0f;
    std::string dropSpamWarningMessage = "[lightred]Cok hizli silah atiyorsunuz! Lutfen bekleyin.[default]";
    std::string buySpamWarningMessage = "[lightred]Cok hizli silah satin aliyorsunuz! Lutfen bekleyin.[default]";
    std::string adminPermission = "sourcesystem.admin";

    static ResolvedAntiSpamSettings FromRule(const std::optional<AntiSpamRule>& rule);
};

class AntiSpamHandler
{
public:
    void Initialize(IRuntimeHost* host);
    void Shutdown();
    void OnMapRulesApplied();
    void OnRoundStart();
    void CleanupForPlayer(int slot);

    bool CheckCanDrop(CCSPlayerController* pPlayer);
    bool CheckCanBuy(CCSPlayerController* pPlayer);
    int CleanAllGroundItems();

    ResolvedAntiSpamSettings GetActiveSettings() const;
    size_t TrackedGroundItemCount() const { return m_trackedItems.size(); }

private:
    struct PlayerSpamState
    {
        float lastDropTime = -999.0f;
        std::deque<float> dropHistory;
        float dropBlockedUntil = -999.0f;

        float lastBuyTime = -999.0f;
        std::deque<float> buyHistory;
        float buyBlockedUntil = -999.0f;

        float lastWarningTime = -999.0f;
    };

    struct GroundItemTracker
    {
        int entityIndex = 0;
        float firstSeenTime = 0.0f;
        bool isGrenade = false;
        bool isDecoyProjectile = false;
    };

    Action OnRoundEnd(IGameEvent* pEvent, bool post, bool& dontBroadcast);
    Action OnClientDropCmd(const Source2ModCommandContext& ctx, const Source2ModCommandArgs& args, bool post);
    Action OnClientBuyCmd(const Source2ModCommandContext& ctx, const Source2ModCommandArgs& args, bool post);

    void RestartGroundCleanerTimer(const ResolvedAntiSpamSettings& settings);
    void StopGroundCleanerTimer();
    void ScanAndCleanGround();
    void SendWarning(CCSPlayerController* pPlayer, PlayerSpamState& state, const std::string& msg, const ResolvedAntiSpamSettings& settings);
    float CurrentTime() const;

    static bool IsHoldingC4(CCSPlayerController* pPlayer);
    static bool IsDroppedGroundWeapon(bool isDecoyProj, bool hasValidOwner, bool hasPrevOwner, int dropTick, float droppedAtTime, bool wasActiveWhenDropped);
    static bool IsGrenadeName(std::string_view name);

    IRuntimeHost* m_host = nullptr;
    Timer* m_cleanerTimer = nullptr;
    Source2ModEventHookId m_roundEndHook = 0;
    Source2ModCommandHookId m_dropCmdHook = 0;
    Source2ModCommandHookId m_buyCmdHook = 0;
    Source2ModCommandHookId m_autobuyCmdHook = 0;
    Source2ModCommandHookId m_rebuyCmdHook = 0;

    std::map<int, PlayerSpamState> m_playerStates;
    std::map<int, GroundItemTracker> m_trackedItems;
};

} // namespace sourcesystem
