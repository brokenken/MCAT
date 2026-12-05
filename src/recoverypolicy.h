#pragma once

namespace mcat
{
    inline constexpr int maxRecoveryAttempts = 6;
    inline constexpr int healthFailureLimit = 3;
    inline constexpr long long stableOnlineMs = 60000;
    inline constexpr int retryDelaySeconds(int attempt)
    {
        if (attempt < 0)
            attempt = 0;
        if (attempt > 5)
            attempt = 5;
        const int delay = 2 << attempt;
        return delay > 60 ? 60 : delay;
    }
    inline constexpr bool resetRecoveryBudget(long long onlineMs) { return onlineMs >= stableOnlineMs; }
    inline constexpr bool retryAllowed(bool requested, bool enabled, bool previouslyReady, int attempts)
    {
        return requested && enabled && previouslyReady && attempts < maxRecoveryAttempts;
    }
} // namespace mcat
