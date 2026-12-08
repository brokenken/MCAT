#include "reconnectguard.h"
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <windows.h>
#include <ws2ipdef.h>
#include <initguid.h>
#include <fwpmu.h>
#include <iphlpapi.h>
#include <objbase.h>
#include <rpc.h>
#include <cstring>
#include <initializer_list>
#include <iterator>
#include <string_view>

namespace
{
    struct Layer
    {
        const GUID& id;
        const GUID& tunnelInterface;
        bool ipv6;
    };

    const Layer layers[] = {
        {FWPM_LAYER_ALE_AUTH_CONNECT_V4, FWPM_CONDITION_IP_NEXTHOP_INTERFACE, false},
        {FWPM_LAYER_ALE_AUTH_RECV_ACCEPT_V4, FWPM_CONDITION_IP_ARRIVAL_INTERFACE, false},
        {FWPM_LAYER_ALE_AUTH_CONNECT_V6, FWPM_CONDITION_IP_NEXTHOP_INTERFACE, true},
        {FWPM_LAYER_ALE_AUTH_RECV_ACCEPT_V6, FWPM_CONDITION_IP_ARRIVAL_INTERFACE, true},
    };

    class Transaction
    {
    public:
        explicit Transaction(HANDLE handle) : engine(handle), result(FwpmTransactionBegin0(handle, 0)) {}
        ~Transaction()
        {
            if (result == ERROR_SUCCESS && !committed)
                FwpmTransactionAbort0(engine);
        }
        DWORD commit()
        {
            const DWORD err = FwpmTransactionCommit0(engine);
            committed = err == ERROR_SUCCESS;
            return err;
        }

        HANDLE engine;
        DWORD result;
        bool committed = false;
    };

    class ApplicationId
    {
    public:
        ~ApplicationId()
        {
            if (id)
                FwpmFreeMemory0(reinterpret_cast<void**>(&id));
        }
        FWP_BYTE_BLOB* id = nullptr;
    };

    FWPM_FILTER_CONDITION0 appId(FWP_BYTE_BLOB* id)
    {
        FWPM_FILTER_CONDITION0 condition{};
        condition.fieldKey = FWPM_CONDITION_ALE_APP_ID;
        condition.matchType = FWP_MATCH_EQUAL;
        condition.conditionValue.type = FWP_BYTE_BLOB_TYPE;
        condition.conditionValue.byteBlob = id;
        return condition;
    }

    FWPM_FILTER_CONDITION0 number(const GUID& field, FWP_DATA_TYPE type, UINT16 value)
    {
        FWPM_FILTER_CONDITION0 condition{};
        condition.fieldKey = field;
        condition.matchType = FWP_MATCH_EQUAL;
        condition.conditionValue.type = type;
        if (type == FWP_UINT8)
            condition.conditionValue.uint8 = static_cast<UINT8>(value);
        else
            condition.conditionValue.uint16 = value;
        return condition;
    }

    FWPM_FILTER_CONDITION0 interfaceId(const GUID& field, UINT64& luid)
    {
        FWPM_FILTER_CONDITION0 condition{};
        condition.fieldKey = field;
        condition.matchType = FWP_MATCH_EQUAL;
        condition.conditionValue.type = FWP_UINT64;
        condition.conditionValue.uint64 = &luid;
        return condition;
    }

    DWORD addFilter(HANDLE handle, const GUID& sublayer, const Layer& layer, bool allow,
                    std::initializer_list<FWPM_FILTER_CONDITION0> conditions, UINT64* id = nullptr)
    {
        // MS SDK signatures require writable buffers, although they are only read.
        FWPM_FILTER_CONDITION0 fields[4]{};
        if (conditions.size() > std::size(fields))
            return ERROR_INVALID_PARAMETER;
        auto* next = fields;
        for (const auto& condition : conditions)
            *next++ = condition;
        wchar_t allowName[] = L"MCAT reconnect guard: allow";
        wchar_t blockName[] = L"MCAT reconnect guard: block";
        FWPM_FILTER0 filter{};
        filter.displayData.name = allow ? allowName : blockName;
        filter.layerKey = layer.id;
        filter.subLayerKey = sublayer;
        filter.weight.type = FWP_UINT8;
        filter.weight.uint8 = allow ? 12 : 1;
        filter.numFilterConditions = static_cast<UINT32>(conditions.size());
        filter.filterCondition = conditions.size() ? fields : nullptr;
        filter.action.type = allow ? FWP_ACTION_PERMIT : FWP_ACTION_BLOCK;
        // A soft permit never overrides a block from Windows Firewall or another sublayer.
        return FwpmFilterAdd0(handle, &filter, nullptr, id);
    }

    DWORD install(HANDLE handle, const GUID& key, const std::wstring& corePath)
    {
        ApplicationId core, dhcp;
        if (const auto err = FwpmGetAppIdFromFileName0(corePath.c_str(), &core.id))
            return err;
        wchar_t system[MAX_PATH]{};
        const auto count = GetSystemDirectoryW(system, MAX_PATH);
        if (!count || count >= MAX_PATH)
            return ERROR_PATH_NOT_FOUND;
        const auto serviceHost = std::wstring(system, count) + L"\\svchost.exe";
        if (const auto err = FwpmGetAppIdFromFileName0(serviceHost.c_str(), &dhcp.id))
            return err;

        Transaction transaction(handle);
        if (transaction.result)
            return transaction.result;
        wchar_t name[] = L"MCAT reconnect guard";
        FWPM_SUBLAYER0 sublayer{};
        sublayer.subLayerKey = key;
        sublayer.displayData.name = name;
        sublayer.weight = 0xfffe;
        if (const auto err = FwpmSubLayerAdd0(handle, &sublayer, nullptr))
            return err;

        FWPM_FILTER_CONDITION0 loopback{};
        loopback.fieldKey = FWPM_CONDITION_FLAGS;
        loopback.matchType = FWP_MATCH_FLAGS_ALL_SET;
        loopback.conditionValue.type = FWP_UINT32;
        loopback.conditionValue.uint32 = FWP_CONDITION_FLAG_IS_LOOPBACK;
        for (const auto& layer : layers)
        {
            if (const auto err = addFilter(handle, key, layer, false, {}))
                return err;
            if (const auto err = addFilter(handle, key, layer, true, {loopback}))
                return err;
            if (const auto err = addFilter(handle, key, layer, true, {appId(core.id)}))
                return err;
            if (const auto err = addFilter(handle, key, layer, true,
                                           {appId(dhcp.id), number(FWPM_CONDITION_IP_PROTOCOL, FWP_UINT8, IPPROTO_UDP),
                                            number(FWPM_CONDITION_IP_LOCAL_PORT, FWP_UINT16, layer.ipv6 ? 546 : 68),
                                            number(FWPM_CONDITION_IP_REMOTE_PORT, FWP_UINT16, layer.ipv6 ? 547 : 67)}))
                return err;
            if (layer.ipv6)
            {
                // In ALE the local/remote port slots carry the ICMP type/code.
                // Keep IPv6 address/router/neighbor discovery, not echo or redirects.
                for (const UINT16 type : {130, 131, 132, 133, 134, 135, 136, 143})
                {
                    if (const auto err = addFilter(handle, key, layer, true,
                                                   {number(FWPM_CONDITION_IP_PROTOCOL, FWP_UINT8, IPPROTO_ICMPV6),
                                                    number(FWPM_CONDITION_IP_LOCAL_PORT, FWP_UINT16, type),
                                                    number(FWPM_CONDITION_IP_REMOTE_PORT, FWP_UINT16, 0)}))
                        return err;
                }
            }
        }
        return transaction.commit();
    }

    UINT64 connectedTun()
    {
        NET_LUID luid{};
        if (ConvertInterfaceAliasToLuid(L"MCAT-TUN", &luid))
            return 0;
        MIB_IF_ROW2 adapter{};
        adapter.InterfaceLuid = luid;
        if (GetIfEntry2(&adapter) || adapter.OperStatus != IfOperStatusUp ||
            !std::wstring_view(adapter.Description).starts_with(L"MCAT"))
            return 0;

        MIB_UNICASTIPADDRESS_ROW gateway{};
        InitializeUnicastIpAddressEntry(&gateway);
        gateway.InterfaceLuid = luid;
        gateway.Address.Ipv4.sin_family = AF_INET;
        gateway.Address.Ipv4.sin_addr.s_addr = htonl(0xac1d6401); // 172.29.100.1, from the MCAT TUN config.
        return GetUnicastIpAddressEntry(&gateway) == NO_ERROR ? luid.Value : 0;
    }
} // namespace

ReconnectGuard::~ReconnectGuard() { (void)release(); }

std::uint32_t ReconnectGuard::arm(const std::wstring& path)
{
    if (active())
        return ERROR_SUCCESS;
    GUID sublayer{};
    if (FAILED(CoCreateGuid(&sublayer)))
        return ERROR_GEN_FAILURE;
    wchar_t name[] = L"MCAT reconnect guard";
    FWPM_SESSION0 session{};
    session.displayData.name = name;
    session.flags = FWPM_SESSION_FLAG_DYNAMIC; // No persistent firewall changes on normal exit or process crash.
    session.txnWaitTimeoutInMSec = 2000;
    HANDLE handle = nullptr;
    if (const auto err = FwpmEngineOpen0(nullptr, RPC_C_AUTHN_WINNT, nullptr, &session, &handle))
        return err;
    if (const auto err = install(handle, sublayer, path))
    {
        FwpmEngineClose0(handle);
        return err;
    }
    static_assert(sizeof(sublayer) == sizeof(key));
    std::memcpy(key.data(), &sublayer, sizeof(sublayer));
    engine = handle;
    return ERROR_SUCCESS;
}

std::uint32_t ReconnectGuard::updateTunnel(bool coreListening)
{
    if (!active())
        return ERROR_SUCCESS;
    auto next = coreListening ? connectedTun() : 0;
    if (next == tunnelLuid)
        return ERROR_SUCCESS;
    Transaction transaction(engine);
    if (transaction.result)
        return transaction.result;
    GUID sublayer{};
    std::memcpy(&sublayer, key.data(), sizeof(sublayer));
    for (const auto id : tunnelRules)
    {
        if (id)
        {
            if (const auto err = FwpmFilterDeleteById0(engine, id))
                return err;
        }
    }
    decltype(tunnelRules) rules{};
    if (next)
    {
        for (std::size_t i = 0; i < rules.size(); ++i)
        {
            const auto& layer = layers[i];
            if (const auto err = addFilter(
                    engine, sublayer, layer, true,
                    {interfaceId(FWPM_CONDITION_IP_LOCAL_INTERFACE, next), interfaceId(layer.tunnelInterface, next)},
                    &rules[i]))
                return err;
        }
    }
    if (const auto err = transaction.commit())
        return err;
    tunnelLuid = next;
    tunnelRules = rules;
    return ERROR_SUCCESS;
}

std::uint32_t ReconnectGuard::release()
{
    if (!active())
        return ERROR_SUCCESS;
    if (const auto err = FwpmEngineClose0(engine))
        return err;
    engine = nullptr;
    tunnelLuid = 0;
    tunnelRules = {};
    return ERROR_SUCCESS;
}
