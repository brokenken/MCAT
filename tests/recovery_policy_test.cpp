#include "recoverypolicy.h"
#include "listenersnapshot.h"
#include <vector>
#include <iostream>

int main()
{
    int failures = 0;
    auto check = [&](bool ok, const char* label)
    {
        if (!ok)
        {
            std::cerr << label << '\n';
            ++failures;
        }
    };
    const int expected[] = {2, 4, 8, 16, 32, 60};
    for (int i = 0; i < 6; ++i)
        check(mcat::retryDelaySeconds(i) == expected[i], "backoff");
    check(mcat::retryDelaySeconds(-10) == 2, "negative attempts");
    check(mcat::retryDelaySeconds(100) == 60, "bounded delay");
    check(!mcat::resetRecoveryBudget(59999), "short healthy interval must not reset budget");
    check(mcat::resetRecoveryBudget(60000), "stable connection");
    check(!mcat::retryAllowed(false, true, true, 0), "manual stop");
    check(!mcat::retryAllowed(true, false, true, 0), "disabled");
    check(!mcat::retryAllowed(true, true, false, 0), "core never ready");
    check(mcat::retryAllowed(true, true, true, 5), "last attempt");
    check(!mcat::retryAllowed(true, true, true, 6), "exhausted");
    check(mcat::waitForNetworkSignal(true, false), "unguarded retry waits for network");
    check(!mcat::waitForNetworkSignal(true, true), "guard must not wait on blocked NCSI probes");
    check(!mcat::waitForNetworkSignal(false, false), "retry without a disconnected indication");
    using mcat::ProbeAction;
    int streak = 0;
    for (int i = 1; i <= 100; ++i)
        check(mcat::recordProbeFailure(true, streak) == (i == 3 ? ProbeAction::KeepTunnel : ProbeAction::Wait),
              "TUN: log once, never stop on proxied HTTPS failures");
    check(streak == mcat::healthFailureLimit, "long outages saturate the failure counter");
    streak = 0;
    check(mcat::recordProbeFailure(false, streak) == ProbeAction::Wait, "proxy first failure");
    check(mcat::recordProbeFailure(false, streak) == ProbeAction::Wait, "proxy second failure");
    check(mcat::recordProbeFailure(false, streak) == ProbeAction::RestartProxy, "proxy recovery retained");

    constexpr auto resize = 122UL; // ERROR_INSUFFICIENT_BUFFER
    std::vector<char> bytes;
    int calls = 0;
    const auto growingTable = [&](void* data, unsigned long* size)
    {
        ++calls;
        if (calls == 1)
        {
            check(!data && !*size, "initial size query");
            *size = 32;
            return resize;
        }
        if (calls == 2)
        {
            check(data && *size == 32, "initial read");
            *size = 64;
            return resize;
        }
        check(data && *size == 64, "read enlarged snapshot");
        *size = 48;
        return 0UL;
    };
    check(mcat::readListenerSnapshot(bytes, resize, growingTable) && calls == 3, "retry a growing listener table");
    check(bytes.size() == 48, "parse only bytes returned by Windows");
    const auto invalidLength = [](void* data, unsigned long* size)
    {
        *size = data ? 64 : 32;
        return data ? 0UL : resize;
    };
    check(!mcat::readListenerSnapshot(bytes, resize, invalidLength), "reject overreported successful read");
    calls = 0;
    const auto keepsGrowing = [&](void*, unsigned long* size)
    {
        *size += 32;
        ++calls;
        return resize;
    };
    check(!mcat::readListenerSnapshot(bytes, resize, keepsGrowing) && calls == 4, "bounded listener retries");
    calls = 0;
    const auto denied = [&](void* data, unsigned long* size)
    {
        ++calls;
        *size = 32;
        return data ? 5UL : resize;
    };
    check(!mcat::readListenerSnapshot(bytes, resize, denied) && calls == 2, "never retry an access error");
    const auto tooLarge = [](void*, unsigned long* size)
    {
        *size = 16 * 1024 * 1024 + 1;
        return resize;
    };
    check(!mcat::readListenerSnapshot(bytes, resize, tooLarge), "reject oversized snapshots");
    return failures ? 1 : 0;
}
