#pragma once
#include "files.h"
#include <functional>

namespace fq {
void build_archive(const ShareTarget& target, std::wstring directory, std::wstring name, bool sevenZip,
                   const File& output, const std::function<bool()>& cancelled);
}
