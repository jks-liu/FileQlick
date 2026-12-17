#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace fq {
struct Network {
    std::wstring name;
    std::string address;
    std::uint32_t ip;
    unsigned prefix;
    std::string visibilityKey;

    bool qr_hidden() const;
    bool set_qr_hidden(bool hidden) const;

    bool contains(const std::string& peer) const;
};

std::vector<Network> networks();
std::string token();
}
