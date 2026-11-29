#pragma once
#include <string>
#include <string_view>

namespace fq {
enum class Language { en, zh };
enum class Text {
#define MESSAGE(key, english, chinese) key,
#include "translations.inc"
#undef MESSAGE
};

const wchar_t* text(Language language, Text key);
std::wstring format(Language language, Text key, std::wstring_view value);
std::string utf8(std::wstring_view value);
std::wstring wide(std::string_view value);
std::string escape_html(std::string_view value);
std::string url_encode(std::string_view value);
std::string_view language_tag(Language language);
Language request_language(std::string_view query, std::string_view accept, Language fallback);
}
