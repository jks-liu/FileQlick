#pragma once
#include "files.h"
#include "network.h"
#include <memory>

namespace fq {
class ShareServer {
public:
    ShareServer(const std::filesystem::path& path, Language language);
    ~ShareServer();
    ShareServer(const ShareServer&) = delete;
    ShareServer& operator=(const ShareServer&) = delete;

    const ShareTarget& target() const;
    std::vector<Network> refresh_networks();
    std::string link(std::string_view address) const;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
