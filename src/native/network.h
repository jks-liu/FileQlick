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

    bool contains(const std::string& peer) const;
};

std::vector<Network> networks();
std::string token();
}
