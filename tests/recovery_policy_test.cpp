#include "recoverypolicy.h"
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
    return failures ? 1 : 0;
}
