#include "window.h"
#include <commctrl.h>
#include <shellapi.h>
#include <shobjidl.h>

namespace {
fq::Language desktop_language() {
    wchar_t selection[16]{};
    DWORD bytes = sizeof(selection);
    if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\FileQlick", L"Language",
        RRF_RT_REG_SZ, nullptr, selection, &bytes) == ERROR_SUCCESS) {
        return fq::request_language(fq::utf8(selection), {}, fq::Language::en);
    }
    return PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_CHINESE ? fq::Language::zh : fq::Language::en;
}
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int) {
    const auto language = desktop_language();
    const auto brand = fq::text(language, fq::Text::Brand);
    int count = 0;
    const auto args = CommandLineToArgvW(GetCommandLineW(), &count);
    if (!args) return 1;
    std::wstring path;
    const bool share = count == 3 && std::wstring_view(args[1]) == L"--share";
    if (share) path = args[2];
    LocalFree(args);
    if (count != 1 && !share) {
        MessageBoxW(nullptr, fq::text(language, fq::Text::Usage), brand, MB_OK | MB_ICONINFORMATION);
        return 1;
    }

    const auto apartment = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    if (FAILED(apartment)) return 1;
    INITCOMMONCONTROLSEX controls{sizeof(controls), ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&controls);
    int result = 1;
    try {
        std::unique_ptr<fq::ShareServer> server;
        if (share) server = std::make_unique<fq::ShareServer>(path, language);
        result = fq::run_window(instance, language, std::move(server));
    } catch (const fq::ShareError&) {
        MessageBoxW(nullptr, fq::text(language, fq::Text::InvalidTarget), brand, MB_OK | MB_ICONWARNING);
    } catch (const std::filesystem::filesystem_error&) {
        MessageBoxW(nullptr, fq::text(language, fq::Text::InvalidTarget), brand, MB_OK | MB_ICONWARNING);
    } catch (const std::exception&) {
        MessageBoxW(nullptr, fq::text(language, fq::Text::StartFailed), brand, MB_OK | MB_ICONERROR);
    }
    CoUninitialize();
    return result;
}
