#include "text.h"
#include <windows.h>
#include <charconv>
#include <optional>
#include <stdexcept>

namespace fq {
const wchar_t* text(Language language, Text key) {
    struct Translation { const wchar_t* en; const wchar_t* zh; };
    static constexpr Translation strings[] = {
#define MESSAGE(key, english, chinese) {english, chinese},
#include "translations.inc"
#undef MESSAGE
    };
    const auto& translation = strings[static_cast<int>(key)];
    return language == Language::zh ? translation.zh : translation.en;
}

std::wstring format(Language language, Text key, std::wstring_view value) {
    std::wstring result = text(language, key);
    result.replace(result.find(L"{0}"), 3, value);
    return result;
}

std::string utf8(std::wstring_view value) {
    if (value.empty()) return {};
    const int size = static_cast<int>(value.size());
    const int bytes = WideCharToMultiByte(CP_UTF8, 0, value.data(), size, nullptr, 0, nullptr, nullptr);
    if (!bytes) throw std::invalid_argument("Invalid UTF-16");
    std::string result(bytes, '\0');
    WideCharToMultiByte(CP_UTF8, 0, value.data(), size, result.data(), bytes, nullptr, nullptr);
    return result;
}

std::wstring wide(std::string_view value) {
    if (value.empty()) return {};
    const int size = static_cast<int>(value.size());
    const int units = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.data(), size, nullptr, 0);
    if (!units) throw std::invalid_argument("Invalid UTF-8");
    std::wstring result(units, L'\0');
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.data(), size, result.data(), units);
    return result;
}

std::string escape_html(std::string_view value) {
    std::string escaped;
    escaped.reserve(value.size());
    for (char unit : value) {
        switch (unit) {
        case '&': escaped += "&amp;"; break;
        case '<': escaped += "&lt;"; break;
        case '>': escaped += "&gt;"; break;
        case '"': escaped += "&quot;"; break;
        case '\'': escaped += "&#39;"; break;
        default: escaped += unit;
        }
    }
    return escaped;
}

std::string url_encode(std::string_view value) {
    static constexpr char hex[] = "0123456789ABCDEF";
    std::string encoded;
    for (unsigned char unit : value) {
        if ((unit >= 'a' && unit <= 'z') || (unit >= 'A' && unit <= 'Z') ||
            (unit >= '0' && unit <= '9') || unit == '-' || unit == '_' || unit == '.' || unit == '~') {
            encoded += static_cast<char>(unit);
        } else {
            encoded += '%';
            encoded += hex[unit >> 4];
            encoded += hex[unit & 15];
        }
    }
    return encoded;
}

std::string_view language_tag(Language language) { return language == Language::zh ? "zh-CN" : "en"; }

static std::string_view trim(std::string_view value) {
    const auto first = value.find_first_not_of(" \t");
    if (first == std::string_view::npos) return {};
    return value.substr(first, value.find_last_not_of(" \t") - first + 1);
}

static std::optional<Language> match(std::string_view tag) {
    const auto prefix = tag.substr(0, tag.find('-'));
    if (prefix == "en" || prefix == "EN" || prefix == "En" || prefix == "eN") return Language::en;
    if (prefix == "zh" || prefix == "ZH" || prefix == "Zh" || prefix == "zH") return Language::zh;
    return std::nullopt;
}

Language request_language(std::string_view query, std::string_view accept, Language fallback) {
    if (const auto chosen = match(query)) return *chosen;
    double best = 0.0;
    while (!accept.empty()) {
        const auto comma = accept.find(',');
        const auto field = trim(accept.substr(0, comma));
        const auto semicolon = field.find(';');
        if (const auto language = match(trim(field.substr(0, semicolon)))) {
            double quality = 1.0;
            if (semicolon != std::string_view::npos) {
                auto parameter = trim(field.substr(semicolon + 1));
                if (!parameter.starts_with("q=")) {
                    quality = 0.0;
                } else {
                    parameter.remove_prefix(2);
                    const auto parsed = std::from_chars(parameter.data(), parameter.data() + parameter.size(), quality);
                    if (parsed.ec != std::errc{} || parsed.ptr != parameter.data() + parameter.size()) quality = 0.0;
                }
            }
            if (quality > best && quality <= 1.0) {
                best = quality;
                fallback = *language;
            }
        }
        if (comma == std::string_view::npos) break;
        accept.remove_prefix(comma + 1);
    }
    return fallback;
}
}
