#include "proxypolicy.h"
#include <iostream>

int main()
{
    using namespace mcat;
    int checks = 0;
    for (unsigned flags = 0; flags < 16; ++flags)
    {
        for (bool backup : {false, true})
        {
            const bool configured = (flags & 14) != 0;
            const auto expected = configured ? ProxyAction::AskToDisable
                : backup                     ? ProxyAction::ArchiveStale
                                             : ProxyAction::Ready;
            if (proxyAction(flags, backup) != expected || proxyConfigured(flags) != configured)
            {
                std::cerr << "Wrong action for flags=" << flags << " backup=" << backup << '\n';
                return 1;
            }
            ++checks;
        }
    }
    std::cout << checks << " proxy policy cases passed\n";
}
