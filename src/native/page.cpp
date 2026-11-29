#include "page.h"
#include <format>

namespace fq {
namespace {
std::string view_link(std::string_view route, std::wstring_view path, Language language) {
    return std::format("{}?p={}&amp;lang={}", route, url_encode(utf8(path)), language_tag(language));
}

std::string name_html(std::wstring_view name) { return escape_html(utf8(name)); }

std::string size_label(std::uint64_t bytes) {
    static constexpr std::string_view units[]{"B", "KB", "MB", "GB", "TB", "PB", "EB"};
    double size = static_cast<double>(bytes);
    size_t unit = 0;
    while (unit + 1 < std::size(units) && size >= 1024) {
        size /= 1024;
        ++unit;
    }
    if (size == static_cast<std::uint64_t>(size)) return std::format("{:.0f} {}", size, units[unit]);
    return std::format("{:.1f} {}", size, units[unit]);
}

void language_link(std::string& html, std::string_view route, std::wstring_view path,
                   Language choice, Language current, std::string_view label) {
    html += std::format(R"(<a lang="{}" href="{}"{}>{}</a>)", language_tag(choice), view_link(route, path, choice),
                        choice == current ? R"( aria-current="true")" : "", label);
}

constexpr std::string_view style = R"(
*{box-sizing:border-box}
body{margin:0;background:#f1f5f4;color:#152723;font:16px/1.5 system-ui,sans-serif}
main{max-width:50rem;margin:auto;padding:clamp(1rem,5vw,3rem) 1rem}
header,section{padding:clamp(1rem,4vw,2rem);background:white;border:1px solid #dce6e2;border-radius:1rem}
header{margin-bottom:.8rem;background:#173c34;color:white;border-color:#173c34}
h1,h2{overflow-wrap:anywhere;line-height:1.2;margin:0 0 1rem}
h1{font-size:clamp(1.6rem,6vw,2.5rem)}h2{font-size:1.1rem}
nav{display:flex;flex-wrap:wrap;gap:.35rem .6rem;margin-bottom:.8rem;color:#ccded7;overflow-wrap:anywhere}
.languages{justify-content:flex-end;font-size:.9rem}
.languages [aria-current]{color:white;font-weight:700;text-decoration:none}
a{color:inherit;text-underline-offset:.2em}a:focus-visible{outline:3px solid #d47c2d;outline-offset:2px}
.formats{display:flex;flex-wrap:wrap;gap:.5rem}
.formats a{border-radius:.6rem;background:#e0f4ea;color:#163b30;padding:.65rem 1rem;text-decoration:none;font-weight:650}
.formats a:hover{background:white}
ul{padding:0;margin:0;list-style:none}li{border-top:1px solid #e1ebe6}
li a{display:flex;justify-content:space-between;align-items:baseline;gap:.6rem;padding:.75rem .25rem;text-decoration:none}
li a:hover{background:#f1f7f4}.name{min-width:0;overflow-wrap:anywhere;font-weight:600}
small,p{color:#4d665f}small{white-space:nowrap}
)";
}

std::string folder_page(std::string_view route, std::wstring_view root, std::wstring_view relative,
                        const std::vector<Entry>& entries, Language language) {
    const auto t = [language](Text key) { return name_html(text(language, key)); };
    const auto heading = name_html(relative.empty() ? root : basename(relative));
    const auto locale = language_tag(language);
    std::string html = std::format(R"(<!doctype html><html lang="{}"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1"><title>{} · {}</title>
<style>{}</style></head><body><main><header><nav class="languages" aria-label="{}">)",
        locale, heading, t(Text::Brand), style, t(Text::Language));
    language_link(html, route, relative, Language::zh, language, "中文");
    language_link(html, route, relative, Language::en, language, "English");
    html += std::format(R"(</nav><nav aria-label="{}">)", t(Text::Breadcrumb));
    if (relative.empty()) {
        html += std::format(R"(<span aria-current="page">{}</span>)", t(Text::Brand));
    } else {
        html += std::format(R"(<a href="{}">{}</a>)", view_link(route, L"", language), name_html(root));
        size_t start = 0;
        for (auto slash = relative.find(L'/'); slash != std::wstring_view::npos; slash = relative.find(L'/', start)) {
            html += std::format(R"(<span aria-hidden="true">/</span><a href="{}">{}</a>)",
                view_link(route, relative.substr(0, slash), language), name_html(relative.substr(start, slash - start)));
            start = slash + 1;
        }
        html += std::format(R"(<span aria-hidden="true">/</span><span aria-current="page">{}</span>)", heading);
    }
    const auto path = url_encode(utf8(relative));
    html += std::format(R"(</nav><h1>{}</h1><div class="formats" aria-label="{}">
<a href="{}/archive?format=zip&amp;p={}&amp;lang={}">{}</a>
<a href="{}/archive?format=7z&amp;p={}&amp;lang={}">{}</a>
</div></header><section><h2>{}</h2>)", heading, t(Text::DownloadFolder),
        route, path, locale, t(Text::DownloadZip), route, path, locale, t(Text::Download7z), t(Text::FileList));

    if (entries.empty()) html += std::format("<p>{}</p>", t(Text::EmptyFolder));
    else {
        html += "<ul>";
        const auto fileRoute = std::string(route) + "/file";
        for (const auto& entry : entries) {
            const auto entryPath = relative.empty() ? entry.name : std::wstring(relative) + L'/' + entry.name;
            const auto detail = entry.directory ? t(Text::Folder) + " ›" : size_label(entry.size) + " · " + t(Text::Download);
            html += std::format(R"(<li><a href="{}"><span class="name">{}</span><small>{}</small></a></li>)",
                view_link(entry.directory ? route : fileRoute, entryPath, language), name_html(entry.name), detail);
        }
        html += "</ul>";
    }
    return html + "</section></main></body></html>";
}
}
