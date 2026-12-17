#include "network.h"
#include "text.h"
#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#include <bcrypt.h>
#include <netlistmgr.h>
#include <wrl/client.h>
#include <map>
#include <algorithm>
#include <array>
#include <stdexcept>

namespace fq {
namespace {
constexpr char HiddenNetworks[] = "Software\\FileQlick\\HiddenNetworks";

// Network profiles distinguish different Wi-Fi networks on the same adapter.
std::map<std::string, std::string> connected_profiles() {
    using Microsoft::WRL::ComPtr;
    std::map<std::string, std::string> profiles;
    ComPtr<INetworkListManager> manager;
    ComPtr<IEnumNetworkConnections> connections;
    if (FAILED(CoCreateInstance(__uuidof(NetworkListManager), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&manager))) ||
        FAILED(manager->GetNetworkConnections(&connections))) return profiles;
    ComPtr<INetworkConnection> connection;
    ULONG fetched{};
    while (connections->Next(1, connection.ReleaseAndGetAddressOf(), &fetched) == S_OK) {
        ComPtr<INetwork> network;
        GUID adapter{}, profile{};
        if (FAILED(connection->GetAdapterId(&adapter)) || FAILED(connection->GetNetwork(&network)) ||
            FAILED(network->GetNetworkId(&profile))) continue;
        wchar_t a[40]{}, p[40]{};
        if (StringFromGUID2(adapter, a, 40) && StringFromGUID2(profile, p, 40))
            profiles.emplace(utf8(a), utf8(p));
    }
    return profiles;
}
}

bool Network::qr_hidden() const {
    DWORD value{}, size = sizeof(value);
    return RegGetValueA(HKEY_CURRENT_USER, HiddenNetworks, visibilityKey.c_str(),
        RRF_RT_REG_DWORD, nullptr, &value, &size) == ERROR_SUCCESS && value != 0;
}

bool Network::set_qr_hidden(bool hidden) const {
    if (visibilityKey.empty()) return false;
    if (!hidden) {
        const auto result = RegDeleteKeyValueA(HKEY_CURRENT_USER, HiddenNetworks, visibilityKey.c_str());
        return result == ERROR_SUCCESS || result == ERROR_FILE_NOT_FOUND;
    }
    const DWORD value = 1;
    return RegSetKeyValueA(HKEY_CURRENT_USER, HiddenNetworks, visibilityKey.c_str(),
        REG_DWORD, &value, sizeof(value)) == ERROR_SUCCESS;
}

bool Network::contains(const std::string& peer) const {
    in_addr incoming{};
    if (prefix < 1 || prefix > 32 || InetPtonA(AF_INET, peer.c_str(), &incoming) != 1) return false;
    const auto mask = UINT32_MAX << (32 - prefix);
    return (ip & mask) == (ntohl(incoming.s_addr) & mask);
}

std::vector<Network> networks() {
    ULONG length = 16 * 1024;
    std::vector<unsigned char> buffer;
    DWORD result;
    do {
        buffer.resize(length);
        result = GetAdaptersAddresses(AF_INET, GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST |
            GAA_FLAG_SKIP_DNS_SERVER, nullptr, reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buffer.data()), &length);
    } while (result == ERROR_BUFFER_OVERFLOW);
    if (result == ERROR_NO_DATA) return {};
    if (result != NO_ERROR) throw std::runtime_error("Could not enumerate network adapters");

    const auto profiles = connected_profiles();
    std::vector<Network> available;
    for (auto* adapter = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buffer.data()); adapter; adapter = adapter->Next) {
        if (adapter->OperStatus != IfOperStatusUp || adapter->IfType == IF_TYPE_SOFTWARE_LOOPBACK) continue;
        const std::string id = adapter->AdapterName;
        const auto profile = std::ranges::find_if(profiles, [&](const auto& entry) {
            return _stricmp(entry.first.c_str(), id.c_str()) == 0;
        });
        for (auto* address = adapter->FirstUnicastAddress; address; address = address->Next) {
            if (address->DadState != IpDadStatePreferred && address->DadState != IpDadStateDeprecated) continue;
            const auto* socket = reinterpret_cast<const sockaddr_in*>(address->Address.lpSockaddr);
            const auto ip = ntohl(socket->sin_addr.s_addr);
            if (!ip || (ip >> 24) == 127 || address->OnLinkPrefixLength < 1 || address->OnLinkPrefixLength > 32)
                continue;
            if (std::ranges::any_of(available, [ip](const auto& item) { return item.ip == ip; })) continue;
            char printable[INET_ADDRSTRLEN]{};
            if (InetNtopA(AF_INET, &socket->sin_addr, printable, sizeof(printable))) {
                const auto prefix = address->OnLinkPrefixLength;
                const auto subnet = ip & (UINT32_MAX << (32 - prefix));
                const auto key = id + ":" + (profile != profiles.end() ? profile->second :
                    std::to_string(subnet) + "/" + std::to_string(prefix));
                available.push_back({adapter->FriendlyName ? adapter->FriendlyName : L"", printable, ip,
                    prefix, key});
            }
        }
    }
    std::ranges::sort(available, [](const auto& lhs, const auto& rhs) {
        return lhs.name == rhs.name ? lhs.ip < rhs.ip : lhs.name < rhs.name;
    });
    return available;
}

std::string token() {
    std::array<unsigned char, 16> random{};
    if (BCryptGenRandom(nullptr, random.data(), static_cast<ULONG>(random.size()),
                        BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0) {
        throw std::runtime_error("Could not generate random bytes");
    }
    static constexpr char hex[] = "0123456789abcdef";
    std::string result;
    result.reserve(random.size() * 2);
    for (unsigned char byte : random) {
        result += hex[byte >> 4];
        result += hex[byte & 15];
    }
    return result;
}
}
