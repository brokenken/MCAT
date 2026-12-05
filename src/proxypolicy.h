#pragma once

namespace mcat
{
    constexpr unsigned proxyDirect = 1;
    constexpr unsigned proxyManual = 2;
    constexpr unsigned proxyPac = 4;
    constexpr unsigned proxyAuto = 8;
    constexpr unsigned proxyMask = proxyManual | proxyPac | proxyAuto;
    constexpr bool proxyConfigured(unsigned flags) noexcept { return (flags & proxyMask) != 0; }
    enum class ProxyAction
    {
        Ready,
        ArchiveStale,
        AskToDisable
    };
    constexpr ProxyAction proxyAction(unsigned flags, bool backupExists) noexcept
    {
        if (proxyConfigured(flags))
            return ProxyAction::AskToDisable;
        return backupExists ? ProxyAction::ArchiveStale : ProxyAction::Ready;
    }
} // namespace mcat
