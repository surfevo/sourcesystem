#pragma once

#include <cstdint>

namespace sourcesystem
{

struct StatsTracker
{
    uint64_t groundItemsCleaned = 0;
    uint64_t decoyProjectilesCleaned = 0;
    uint64_t dropSpamBlocked = 0;
    uint64_t buySpamBlocked = 0;
    uint64_t acquireBlockedByRule = 0;
    uint64_t acquireBlockedByQuota = 0;
    uint64_t dropBlocked = 0;
    uint64_t damageBlocked = 0;
    uint64_t damageModified = 0;
    uint64_t killsRewarded = 0;
    uint64_t menuSelections = 0;
    uint64_t quickShortcutsUsed = 0;
    uint64_t grenadeRefills = 0;
    uint64_t parachuteActivations = 0;
    uint64_t menuOpens = 0;
    uint64_t configReloads = 0;

    void Reset()
    {
        *this = StatsTracker{};
    }
};

} // namespace sourcesystem
