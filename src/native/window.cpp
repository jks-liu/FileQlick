#include "window.h"
#include <qrcodegen.hpp>
#include <shobjidl.h>
#include <windowsx.h>
#include <algorithm>
#include <cstring>
#include <optional>
#include <utility>
#include <wrl/client.h>

namespace fq {
namespace {
constexpr wchar_t MainClass[] = L"FileQlick.Window";
constexpr wchar_t CardsClass[] = L"FileQlick.Networks";
constexpr COLORREF Surface = RGB(241, 247, 244);
constexpr COLORREF Ink = RGB(21, 45, 37);
constexpr COLORREF Muted = RGB(199, 226, 216);
constexpr COLORREF Accent = RGB(28, 104, 79);
constexpr int ChooseFile = 1, ChooseFolder = 2, Refresh = 3, Restore = 4, FirstCard = 100;

void fill(HDC dc, RECT box, COLORREF color) {
    SetDCBrushColor(dc, color);
    FillRect(dc, &box, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
}

void label(HDC dc, HFONT font, std::wstring_view value, RECT box, COLORREF color, UINT flags = 0) {
    SelectObject(dc, font);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, color);
    DrawTextW(dc, value.data(), static_cast<int>(value.size()), &box,
        DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX | flags);
}

std::optional<std::filesystem::path> select_path(HWND owner, bool folder, const wchar_t* title) {
    Microsoft::WRL::ComPtr<IFileOpenDialog> dialog;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)))) return {};
    DWORD options{};
    if (FAILED(dialog->GetOptions(&options))) return {};
    options |= FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST | (folder ? FOS_PICKFOLDERS : FOS_FILEMUSTEXIST);
    if (FAILED(dialog->SetOptions(options)) || FAILED(dialog->SetTitle(title)) || FAILED(dialog->Show(owner))) return {};
    Microsoft::WRL::ComPtr<IShellItem> item;
    PWSTR result{};
    if (FAILED(dialog->GetResult(&item)) || FAILED(item->GetDisplayName(SIGDN_FILESYSPATH, &result))) return {};
    const std::unique_ptr<wchar_t, decltype(&CoTaskMemFree)> path(result, CoTaskMemFree);
    return std::filesystem::path(path.get());
}

bool clipboard(HWND owner, const std::wstring& value) {
    const auto bytes = (value.size() + 1) * sizeof(wchar_t);
    auto memory = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (!memory) return false;
    const auto data = GlobalLock(memory);
    if (!data) {
        GlobalFree(memory);
        return false;
    }
    std::memcpy(data, value.c_str(), bytes);
    GlobalUnlock(memory);
    if (!OpenClipboard(owner)) {
        GlobalFree(memory);
        return false;
    }
    const bool copied = EmptyClipboard() && SetClipboardData(CF_UNICODETEXT, memory);
    CloseClipboard();
    if (!copied) GlobalFree(memory);
    return copied;
}

class Window {
public:
    Window(HINSTANCE instance, Language language, std::unique_ptr<ShareServer> server)
        : instance_(instance), language_(language), server_(std::move(server)) {}
    ~Window() {
        if (font_) DeleteObject(font_);
        if (heading_) DeleteObject(heading_);
        if (surface_) DeleteObject(surface_);
    }

    int run() {
        register_class(MainClass, main_proc);
        register_class(CardsClass, cards_proc);
        const auto title = caption();
        if (!CreateWindowExW(0, MainClass, title.c_str(), WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
            CW_USEDEFAULT, CW_USEDEFAULT, 680, 570, nullptr, nullptr, instance_, this)) return 1;
        center();
        ShowWindow(hwnd_, SW_SHOWNORMAL);
        UpdateWindow(hwnd_);
        MSG message{};
        int result;
        while ((result = GetMessageW(&message, nullptr, 0, 0)) > 0) {
            if (!IsDialogMessageW(hwnd_, &message)) {
                TranslateMessage(&message);
                DispatchMessageW(&message);
            }
        }
        server_.reset();
        return result < 0 ? 1 : 0;
    }

private:
    struct Card {
        Network network;
        std::string link;
        qrcodegen::QrCode qr;
        HWND copy, hide;
    };

    HINSTANCE instance_;
    Language language_;
    std::unique_ptr<ShareServer> server_;
    HWND hwnd_{}, panel_{}, status_{}, refresh_{}, restore_{}, file_{}, folder_{};
    HBRUSH surface_{};
    HFONT font_{}, heading_{};
    UINT dpi_ = 96;
    int scroll_ = 0, columns_ = 1;
    std::vector<Card> cards_;
    std::vector<Network> hidden_;

    int px(int value) const { return MulDiv(value, static_cast<int>(dpi_), 96); }
    const wchar_t* t(Text key) const { return text(language_, key); }

    void register_class(const wchar_t* name, WNDPROC proc) const {
        WNDCLASSW type{};
        type.lpfnWndProc = proc;
        type.hInstance = instance_;
        type.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        type.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
        type.lpszClassName = name;
        if (!RegisterClassW(&type) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
            throw std::runtime_error("Could not create window class");
    }

    std::wstring caption() const {
        return std::wstring(t(Text::Brand)) + L" · " +
            (server_ ? server_->target().name(language_) : std::wstring(t(Text::NewShare)));
    }

    HWND control(HWND parent, const wchar_t* kind, const wchar_t* title, DWORD style, int id = 0) {
        const auto menu = reinterpret_cast<HMENU>(static_cast<INT_PTR>(id));
        HWND child = CreateWindowExW(0, kind, title, WS_CHILD | WS_VISIBLE | style, 0, 0, 0, 0,
            parent, menu, instance_, nullptr);
        if (!child) throw std::runtime_error("Could not create window control");
        SendMessageW(child, WM_SETFONT, reinterpret_cast<WPARAM>(font_), FALSE);
        return child;
    }

    HWND button(HWND parent, Text caption, int id) {
        return control(parent, L"BUTTON", t(caption), WS_TABSTOP | BS_PUSHBUTTON, id);
    }

    void fonts() {
        const auto previousFont = font_;
        const auto previousHeading = heading_;
        font_ = CreateFontW(-MulDiv(10, static_cast<int>(dpi_), 72), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Microsoft YaHei UI");
        heading_ = CreateFontW(-MulDiv(17, static_cast<int>(dpi_), 72), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Microsoft YaHei UI");
        for (const HWND child : {status_, refresh_, restore_, file_, folder_}) {
            if (child) SendMessageW(child, WM_SETFONT, reinterpret_cast<WPARAM>(font_), TRUE);
        }
        for (auto& card : cards_) {
            for (auto child : {card.copy, card.hide})
                SendMessageW(child, WM_SETFONT, reinterpret_cast<WPARAM>(font_), TRUE);
        }
        if (previousFont) DeleteObject(previousFont);
        if (previousHeading) DeleteObject(previousHeading);
    }

    void center() {
        const DWORD style = static_cast<DWORD>(GetWindowLongPtrW(hwnd_, GWL_STYLE));
        RECT area{0, 0, px(server_ ? 660 : 456), px(server_ ? 510 : 158)};
        AdjustWindowRectExForDpi(&area, style, FALSE, 0, dpi_);
        MONITORINFO monitor{sizeof(monitor)};
        GetMonitorInfoW(MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST), &monitor);
        const auto width = std::min(area.right - area.left, monitor.rcWork.right - monitor.rcWork.left);
        const auto height = std::min(area.bottom - area.top, monitor.rcWork.bottom - monitor.rcWork.top);
        SetWindowPos(hwnd_, nullptr, monitor.rcWork.left + (monitor.rcWork.right - monitor.rcWork.left - width) / 2,
            monitor.rcWork.top + (monitor.rcWork.bottom - monitor.rcWork.top - height) / 2, width, height, SWP_NOZORDER);
    }

    void setup() {
        dpi_ = GetDpiForWindow(hwnd_);
        surface_ = CreateSolidBrush(Surface);
        fonts();
        if (server_) share_controls();
        else {
            file_ = button(hwnd_, Text::ChooseFile, ChooseFile);
            folder_ = button(hwnd_, Text::ChooseFolder, ChooseFolder);
            SetFocus(file_);
        }
        layout();
    }

    void share_controls() {
        status_ = control(hwnd_, L"STATIC", t(Text::Starting), SS_ENDELLIPSIS | SS_CENTERIMAGE);
        restore_ = button(hwnd_, Text::RestoreQr, Restore);
        refresh_ = button(hwnd_, Text::Refresh, Refresh);
        panel_ = CreateWindowExW(WS_EX_CONTROLPARENT, CardsClass, L"", WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN | WS_VSCROLL,
            0, 0, 0, 0, hwnd_, nullptr, instance_, this);
        if (!panel_) throw std::runtime_error("Could not create network panel");
        refresh_cards();
    }

    void refresh_cards() {
        std::vector<Network> adapters;
        try {
            adapters = server_->refresh_networks();
        } catch (const std::exception&) {
            SetWindowTextW(status_, t(Text::NetworkFailed));
            return;
        }
        for (const auto& card : cards_) {
            DestroyWindow(card.copy);
            DestroyWindow(card.hide);
        }
        hidden_.clear();
        cards_.clear();
        scroll_ = 0;
        int id = FirstCard;
        for (auto& network : adapters) {
            if (network.qr_hidden()) {
                hidden_.push_back(std::move(network));
                continue;
            }
            const auto link = server_->link(network.address);
            cards_.push_back({std::move(network), link,
                qrcodegen::QrCode::encodeText(link.c_str(), qrcodegen::QrCode::Ecc::MEDIUM),
                button(panel_, Text::CopyLink, id++), button(panel_, Text::HideQr, id++)});
        }
        ShowWindow(restore_, hidden_.empty() ? SW_HIDE : SW_SHOWNA);
        SetWindowTextW(status_, t(adapters.empty() ? Text::NoNetwork :
            cards_.empty() ? Text::Hidden : Text::Ready));
        layout_cards();
    }

    void change_visibility(const Network& network, bool hidden) {
        if (!network.set_qr_hidden(hidden)) {
            SetWindowTextW(status_, t(Text::SaveFailed));
            return;
        }
        SetFocus(refresh_);
        refresh_cards();
        if (hidden && !cards_.empty()) SetWindowTextW(status_, t(Text::Hidden));
    }

    void restore_menu() {
        if (hidden_.empty()) return;
        const auto menu = CreatePopupMenu();
        if (!menu) return;
        for (size_t i = 0; i < hidden_.size(); ++i) {
            const auto& network = hidden_[i];
            std::wstring name;
            for (auto ch : network.name) {
                if (ch == L'&') name += ch;
                name += ch;
            }
            name += L"  (" + wide(network.address) + L")";
            AppendMenuW(menu, MF_STRING, i + 1, name.c_str());
        }
        RECT box{};
        GetWindowRect(restore_, &box);
        const auto choice = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTALIGN | TPM_NONOTIFY,
            box.right, box.bottom, 0, hwnd_, nullptr);
        DestroyMenu(menu);
        if (choice > 0 && static_cast<size_t>(choice) <= hidden_.size())
            change_visibility(hidden_[choice - 1], false);
    }

    void choose(bool folder) {
        const auto selected = select_path(hwnd_, folder, t(folder ? Text::ChooseFolderTitle : Text::ChooseFileTitle));
        if (!selected) return;
        try {
            server_ = std::make_unique<ShareServer>(*selected, language_);
        } catch (const ShareError&) {
            MessageBoxW(hwnd_, t(Text::InvalidTarget), t(Text::Brand), MB_OK | MB_ICONWARNING);
            return;
        } catch (const std::filesystem::filesystem_error&) {
            MessageBoxW(hwnd_, t(Text::InvalidTarget), t(Text::Brand), MB_OK | MB_ICONWARNING);
            return;
        } catch (const std::exception&) {
            MessageBoxW(hwnd_, t(Text::StartFailed), t(Text::Brand), MB_OK | MB_ICONERROR);
            return;
        }
        DestroyWindow(std::exchange(file_, nullptr));
        DestroyWindow(std::exchange(folder_, nullptr));
        SetWindowTextW(hwnd_, caption().c_str());
        share_controls();
        center();
        layout();
        SetFocus(refresh_);
    }

    void copy(size_t index) const {
        if (index >= cards_.size()) return;
        const auto& card = cards_[index];
        const auto message = clipboard(hwnd_, wide(card.link))
            ? format(language_, Text::Copied, wide(card.link.substr(7, card.link.find('/', 7) - 7)))
            : std::wstring(t(Text::ClipboardBusy));
        SetWindowTextW(status_, message.c_str());
    }

    void layout() {
        RECT bounds{};
        GetClientRect(hwnd_, &bounds);
        if (!server_) {
            if (file_ && folder_) {
                MoveWindow(file_, px(22), px(76), px(132), px(42), TRUE);
                MoveWindow(folder_, px(166), px(76), px(144), px(42), TRUE);
            }
        } else if (panel_ && status_ && refresh_) {
            const int width = bounds.right;
            const int height = bounds.bottom;
            MoveWindow(restore_, width - px(156), px(16), px(132), px(26), TRUE);
            MoveWindow(panel_, px(16), px(113), std::max(0, width - px(32)), std::max(0, height - px(165)), TRUE);
            MoveWindow(status_, px(16), height - px(46), std::max(0, width - px(181)), px(34), TRUE);
            MoveWindow(refresh_, width - px(154), height - px(46), px(138), px(34), TRUE);
            layout_cards();
        }
        InvalidateRect(hwnd_, nullptr, FALSE);
    }

    void layout_cards() {
        if (!panel_) return;
        RECT bounds{};
        GetClientRect(panel_, &bounds);
        columns_ = std::max(1, (static_cast<int>(bounds.right) + px(10)) / px(282));
        const int rows = (static_cast<int>(cards_.size()) + columns_ - 1) / columns_;
        const int height = rows * px(304);
        const int visible = std::max<int>(1, bounds.bottom);
        scroll_ = std::clamp(scroll_, 0, std::max(0, height - visible));
        SCROLLINFO scrolling{sizeof(scrolling), SIF_RANGE | SIF_PAGE | SIF_POS, 0, std::max(0, height - 1),
            static_cast<UINT>(visible), scroll_, 0};
        SetScrollInfo(panel_, SB_VERT, &scrolling, TRUE);
        for (size_t i = 0; i < cards_.size(); ++i) {
            const auto box = card_bounds(i);
            MoveWindow(cards_[i].hide, box.right - px(136), box.top + px(244), px(124), px(36), TRUE);
            MoveWindow(cards_[i].copy, box.left + px(12), box.top + px(244), px(116), px(36), TRUE);
        }
        InvalidateRect(panel_, nullptr, FALSE);
    }

    RECT card_bounds(size_t index) const {
        const int x = static_cast<int>(index % columns_) * px(282);
        const int y = static_cast<int>(index / columns_) * px(304) - scroll_;
        return {x, y, x + px(272), y + px(294)};
    }

    void paint_main() const {
        PAINTSTRUCT paint{};
        HDC dc = BeginPaint(hwnd_, &paint);
        RECT bounds{};
        GetClientRect(hwnd_, &bounds);
        const auto saved = SaveDC(dc);
        fill(dc, bounds, Surface);
        if (!server_) {
            label(dc, heading_, t(Text::ChooseContent), {px(22), px(22), bounds.right - px(20), px(60)}, Ink);
        } else {
            fill(dc, {px(16), px(12), bounds.right - px(16), px(104)}, Ink);
            const auto kind = std::wstring(t(Text::Brand)) + L"  /  " +
                t(server_->target().is_directory() ? Text::FolderShare : Text::FileShare);
            label(dc, font_, kind, {px(30), px(17), bounds.right - px(hidden_.empty() ? 28 : 164), px(41)}, Muted);
            label(dc, heading_, server_->target().name(language_), {px(30), px(38), bounds.right - px(28), px(73)}, RGB(255,255,255));
            label(dc, font_, server_->target().path().native(), {px(30), px(74), bounds.right - px(28), px(96)}, Muted);
        }
        RestoreDC(dc, saved);
        EndPaint(hwnd_, &paint);
    }

    void paint_cards() const {
        PAINTSTRUCT paint{};
        HDC dc = BeginPaint(panel_, &paint);
        const auto saved = SaveDC(dc);
        fill(dc, paint.rcPaint, Surface);
        if (cards_.empty() && !hidden_.empty()) {
            RECT area{};
            GetClientRect(panel_, &area);
            label(dc, font_, t(Text::AllHidden), area, Ink, DT_CENTER);
        }
        for (size_t i = 0; i < cards_.size(); ++i) {
            const auto box = card_bounds(i);
            RECT visible{};
            if (!IntersectRect(&visible, &paint.rcPaint, &box)) continue;
            const auto& card = cards_[i];
            fill(dc, box, RGB(255,255,255));
            label(dc, font_, card.network.name, {box.left+px(12), box.top+px(10), box.right-px(12), box.top+px(36)}, Ink);
            const auto host = wide(card.link.substr(7, card.link.find('/', 7) - 7));
            label(dc, font_, host, {box.left+px(12), box.top+px(36), box.right-px(12), box.top+px(58)}, Accent);
            const int size = card.qr.getSize();
            const int module = std::max(1, px(176) / (size + 8));
            const int x = box.left + (box.right - box.left - size * module) / 2;
            const int y = box.top + px(60) + (px(174) - size * module) / 2;
            auto black = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
            for (int row = 0; row < size; ++row) {
                for (int column = 0; column < size; ++column) {
                    if (!card.qr.getModule(column, row)) continue;
                    const RECT cell{x + column * module, y + row * module,
                        x + (column + 1) * module, y + (row + 1) * module};
                    FillRect(dc, &cell, black);
                }
            }
        }
        RestoreDC(dc, saved);
        EndPaint(panel_, &paint);
    }

    void scroll(WPARAM parameter) {
        RECT box{};
        GetClientRect(panel_, &box);
        SCROLLINFO info{sizeof(info), SIF_TRACKPOS};
        GetScrollInfo(panel_, SB_VERT, &info);
        switch (LOWORD(parameter)) {
        case SB_LINEUP: scroll_ -= px(32); break;
        case SB_LINEDOWN: scroll_ += px(32); break;
        case SB_PAGEUP: scroll_ -= box.bottom; break;
        case SB_PAGEDOWN: scroll_ += box.bottom; break;
        case SB_THUMBPOSITION:
        case SB_THUMBTRACK: scroll_ = info.nTrackPos; break;
        case SB_TOP: scroll_ = 0; break;
        case SB_BOTTOM: scroll_ = static_cast<int>(cards_.size()) * px(304); break;
        default: return;
        }
        layout_cards();
    }

    static LRESULT CALLBACK main_proc(HWND hwnd, UINT message, WPARAM wp, LPARAM lp) {
        auto self = reinterpret_cast<Window*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        if (message == WM_NCCREATE) {
            self = static_cast<Window*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
            self->hwnd_ = hwnd;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        }
        if (!self) return DefWindowProcW(hwnd, message, wp, lp);
        try {
            switch (message) {
            case WM_CREATE: self->setup(); return 0;
            case WM_SIZE: self->layout(); return 0;
            case WM_ERASEBKGND: return 1;
            case WM_PAINT: self->paint_main(); return 0;
            case WM_CTLCOLORSTATIC:
                SetBkColor(reinterpret_cast<HDC>(wp), Surface);
                SetTextColor(reinterpret_cast<HDC>(wp), Ink);
                return reinterpret_cast<LRESULT>(self->surface_);
            case WM_COMMAND:
                if (HIWORD(wp) != BN_CLICKED) break;
                if (LOWORD(wp) == ChooseFile || LOWORD(wp) == ChooseFolder) self->choose(LOWORD(wp) == ChooseFolder);
                else if (LOWORD(wp) == Restore) self->restore_menu();
                else if (LOWORD(wp) == Refresh) self->refresh_cards();
                return 0;
            case WM_MOUSEWHEEL:
                if (self->panel_) {
                    self->scroll_ -= GET_WHEEL_DELTA_WPARAM(wp) * self->px(48) / WHEEL_DELTA;
                    self->layout_cards();
                    return 0;
                }
                break;
            case WM_DPICHANGED: {
                self->dpi_ = LOWORD(wp);
                self->fonts();
                const auto* box = reinterpret_cast<const RECT*>(lp);
                SetWindowPos(hwnd, nullptr, box->left, box->top, box->right - box->left, box->bottom - box->top,
                    SWP_NOZORDER | SWP_NOACTIVATE);
                self->layout();
                return 0;
            }
            case WM_GETMINMAXINFO: {
                auto* limits = reinterpret_cast<MINMAXINFO*>(lp);
                limits->ptMinTrackSize = {self->px(350), self->px(self->server_ ? 420 : 192)};
                return 0;
            }
            case WM_DESTROY: PostQuitMessage(0); return 0;
            }
        } catch (const std::exception&) {
            if (message == WM_CREATE) return -1;
            MessageBoxW(hwnd, self->t(Text::StartFailed), self->t(Text::Brand), MB_OK | MB_ICONERROR);
        }
        return DefWindowProcW(hwnd, message, wp, lp);
    }

    static LRESULT CALLBACK cards_proc(HWND hwnd, UINT message, WPARAM wp, LPARAM lp) {
        auto self = reinterpret_cast<Window*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        if (message == WM_NCCREATE) {
            self = static_cast<Window*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        }
        if (!self) return DefWindowProcW(hwnd, message, wp, lp);
        try {
            switch (message) {
            case WM_ERASEBKGND: return 1;
            case WM_PAINT:
                if (self->panel_) { self->paint_cards(); return 0; }
                break;
            case WM_VSCROLL: self->scroll(wp); return 0;
            case WM_COMMAND:
                if (HIWORD(wp) == BN_CLICKED && LOWORD(wp) >= FirstCard) {
                    const size_t action = LOWORD(wp) - FirstCard;
                    const auto index = action / 2;
                    if (index < self->cards_.size()) {
                        if (action % 2) self->change_visibility(self->cards_[index].network, true);
                        else self->copy(index);
                    }
                }
                return 0;
            }
        } catch (const std::exception&) {
            if (self->status_) SetWindowTextW(self->status_, self->t(Text::ReadFailed));
        }
        return DefWindowProcW(hwnd, message, wp, lp);
    }
};
}

int run_window(HINSTANCE instance, Language language, std::unique_ptr<ShareServer> server) {
    Window window(instance, language, std::move(server));
    return window.run();
}
}
