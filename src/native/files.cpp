#include "files.h"
#include "network.h"
#include <algorithm>
#include <utility>

namespace fs = std::filesystem;
namespace fq {
static ShareError filesystem_error(DWORD error = GetLastError()) {
    if (error == ERROR_ACCESS_DENIED) return {403, Text::AccessDenied};
    if (error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND || error == ERROR_INVALID_NAME)
        return {404, Text::MissingItem};
    return {500, Text::ReadFailed};
}

Handle::~Handle() {
    if (value_ != INVALID_HANDLE_VALUE) CloseHandle(value_);
}

Handle::Handle(Handle&& other) noexcept : value_(std::exchange(other.value_, INVALID_HANDLE_VALUE)) {}

Handle& Handle::operator=(Handle&& other) noexcept {
    if (this != &other) std::swap(value_, other.value_);
    return *this;
}

std::uint64_t File::size() const {
    LARGE_INTEGER length{};
    if (!GetFileSizeEx(handle_.get(), &length)) throw filesystem_error();
    return static_cast<std::uint64_t>(length.QuadPart);
}

void File::seek(std::uint64_t offset) const {
    LARGE_INTEGER position{};
    position.QuadPart = static_cast<LONGLONG>(offset);
    if (!SetFilePointerEx(handle_.get(), position, nullptr, FILE_BEGIN)) throw filesystem_error();
}

size_t File::read(void* buffer, size_t size) const {
    DWORD count{};
    if (!ReadFile(handle_.get(), buffer, static_cast<DWORD>(std::min<size_t>(size, MAXDWORD)), &count, nullptr))
        throw filesystem_error();
    return count;
}

size_t File::write(const void* buffer, size_t size) const {
    DWORD count{};
    if (!WriteFile(handle_.get(), buffer, static_cast<DWORD>(std::min<size_t>(size, MAXDWORD)), &count, nullptr))
        throw filesystem_error();
    return count;
}

static fs::path extended(const fs::path& path) {
    const auto& name = path.native();
    if (name.starts_with(LR"(\\?\)")) return path;
    if (name.starts_with(LR"(\\)")) return LR"(\\?\UNC\)" + name.substr(2);
    return LR"(\\?\)" + name;
}

static Handle open_item(const fs::path& path, bool read) {
    const DWORD access = read ? GENERIC_READ : FILE_READ_ATTRIBUTES;
    const DWORD share = read ? FILE_SHARE_READ : FILE_SHARE_READ | FILE_SHARE_WRITE;
    auto handle = CreateFileW(path.c_str(), access, share, nullptr, OPEN_EXISTING,
                              FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_BACKUP_SEMANTICS, nullptr);
    if (handle == INVALID_HANDLE_VALUE) throw filesystem_error();
    return Handle(handle);
}

static BY_HANDLE_FILE_INFORMATION attributes(const Handle& file) {
    BY_HANDLE_FILE_INFORMATION info{};
    if (!GetFileInformationByHandle(file.get(), &info)) throw filesystem_error();
    if (info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) throw ShareError(404, Text::MissingItem);
    return info;
}

static fs::path final_path(const Handle& file) {
    const DWORD count = GetFinalPathNameByHandleW(file.get(), nullptr, 0, FILE_NAME_NORMALIZED);
    if (!count) throw filesystem_error();
    std::wstring result(count, L'\0');
    const DWORD written = GetFinalPathNameByHandleW(file.get(), result.data(), count, FILE_NAME_NORMALIZED);
    if (!written || written >= count) throw filesystem_error();
    result.resize(written);
    return result;
}

static const fs::path& working_directory() {
    static const auto path = extended(fs::temp_directory_path() / L"FileQlick");
    return path;
}

static bool working_path(const fs::path& path) {
    const auto& root = working_directory().native();
    const auto& candidate = path.native();
    const auto length = root.size();
    return candidate.size() >= length &&
        (candidate.size() == length || candidate[length] == L'\\') &&
        CompareStringOrdinal(candidate.data(), static_cast<int>(length), root.data(),
                             static_cast<int>(length), TRUE) == CSTR_EQUAL;
}

static bool valid_name(std::wstring_view name) {
    return !name.empty() && name.back() != L'.' && name.back() != L' ' &&
        name.find_first_of(LR"(\/:*?"<>|)") == std::wstring_view::npos &&
        std::ranges::none_of(name, [](wchar_t c) { return c < 32; });
}

ShareTarget::ShareTarget(const fs::path& path) : labelPath_(fs::absolute(path).lexically_normal()) {
    while (!labelPath_.has_filename() && labelPath_.has_relative_path()) labelPath_ = labelPath_.parent_path();
    auto handle = open_item(extended(labelPath_), false);
    rootInfo_ = attributes(handle);
    root_ = final_path(handle);
    if (working_path(root_)) throw ShareError(404, Text::MissingItem);
    directory_ = (rootInfo_.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
}

std::wstring ShareTarget::name(Language language) const {
    const auto path = labelPath_.native();
    if (path.size() == 3 && path[1] == L':') return format(language, Text::Drive, path.substr(0, 1));
    if (labelPath_.has_filename()) return labelPath_.filename().native();
    return labelPath_.root_name().filename().native();
}

ShareTarget::LockedPath ShareTarget::open(std::wstring_view relative, bool read) const {
    LockedPath result{};
    result.path = root_;
    result.item = open_item(result.path, read && relative.empty());
    result.info = attributes(result.item);
    if (result.info.dwVolumeSerialNumber != rootInfo_.dwVolumeSerialNumber ||
        result.info.nFileIndexHigh != rootInfo_.nFileIndexHigh || result.info.nFileIndexLow != rootInfo_.nFileIndexLow)
        throw ShareError(404, Text::MissingItem);
    while (!relative.empty()) {
        if (!(result.info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) throw ShareError(404, Text::MissingItem);
        const auto slash = relative.find(L'/');
        const auto segment = relative.substr(0, slash);
        if (!valid_name(segment) || slash == relative.size() - 1) throw ShareError(404, Text::MissingItem);
        result.path /= segment;
        if (working_path(result.path)) throw ShareError(404, Text::MissingItem);
        result.directories.push_back(std::move(result.item));
        result.item = open_item(result.path, read && slash == std::wstring_view::npos);
        result.info = attributes(result.item);
        if (slash == std::wstring_view::npos) break;
        relative.remove_prefix(slash + 1);
    }
    return result;
}

File ShareTarget::open_file(std::wstring_view relative) const {
    auto opened = open(relative, true);
    if (opened.info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) throw ShareError(404, Text::MissingItem);
    return File(std::move(opened.item));
}

std::vector<Entry> ShareTarget::list(std::wstring_view relative) const {
    auto opened = open(relative, false);
    if (!(opened.info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) throw ShareError(404, Text::MissingItem);
    WIN32_FIND_DATAW data{};
    const auto search = FindFirstFileW((opened.path / L"*").c_str(), &data);
    if (search == INVALID_HANDLE_VALUE) {
        if (GetLastError() == ERROR_FILE_NOT_FOUND) return {};
        throw filesystem_error();
    }
    struct SearchCloser { HANDLE handle; ~SearchCloser() { FindClose(handle); } } closer{search};
    std::vector<Entry> entries;
    do {
        if (data.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) continue;
        const std::wstring_view name = data.cFileName;
        // libarchive stages 7z data in the system temp directory with this prefix and the temporary flag.
        if ((data.dwFileAttributes & FILE_ATTRIBUTE_TEMPORARY) && name.starts_with(L"libarchive_")) continue;
        if (!valid_name(name) || working_path(opened.path / name)) continue;
        entries.push_back({std::wstring(name), (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0,
            (static_cast<std::uint64_t>(data.nFileSizeHigh) << 32) | data.nFileSizeLow});
    } while (FindNextFileW(search, &data));
    if (GetLastError() != ERROR_NO_MORE_FILES) throw filesystem_error();
    std::ranges::sort(entries, [](const Entry& lhs, const Entry& rhs) {
        if (lhs.directory != rhs.directory) return lhs.directory;
        return CompareStringOrdinal(lhs.name.c_str(), -1, rhs.name.c_str(), -1, TRUE) == CSTR_LESS_THAN;
    });
    return entries;
}

File temporary_file() {
    const auto& directory = working_directory();
    if (!CreateDirectoryW(directory.c_str(), nullptr) && GetLastError() != ERROR_ALREADY_EXISTS)
        throw filesystem_error();
    const auto lock = open_item(directory, false);
    if (!(attributes(lock).dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) throw ShareError(500, Text::ReadFailed);
    const auto path = directory / wide(token());
    const auto handle = CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, CREATE_NEW,
        FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
    if (handle == INVALID_HANDLE_VALUE) throw filesystem_error();
    return File(Handle(handle));
}

std::wstring_view basename(std::wstring_view relative) {
    const auto position = relative.rfind(L'/');
    return position == std::wstring_view::npos ? relative : relative.substr(position + 1);
}
}
