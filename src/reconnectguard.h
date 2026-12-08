#pragma once

#include <array>
#include <cstdint>
#include <string>

class ReconnectGuard
{
public:
    ReconnectGuard() = default;
    ~ReconnectGuard();
    ReconnectGuard(const ReconnectGuard&) = delete;
    ReconnectGuard& operator=(const ReconnectGuard&) = delete;

    [[nodiscard]] std::uint32_t arm(const std::wstring& trustedCorePath);
    [[nodiscard]] std::uint32_t updateTunnel(bool coreListening);
    [[nodiscard]] std::uint32_t release();
    bool active() const { return engine != nullptr; }
    bool tunnelAllowed() const { return tunnelLuid != 0; }

private:
    void* engine = nullptr;
    std::uint64_t tunnelLuid = 0;
    std::array<std::uint64_t, 4> tunnelRules{};
    alignas(4) std::array<unsigned char, 16> key{};
};
