#pragma once
#include "files.h"

namespace fq {
std::string folder_page(std::string_view route, std::wstring_view root, std::wstring_view relative,
                        const std::vector<Entry>& entries, Language language);
}
