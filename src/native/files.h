#pragma once
#include "text.h"
#include <windows.h>
#include <cstdint>
#include <filesystem>
#include <stdexcept>
#include <vector>

namespace fq {
class ShareError : public std::runtime_error {
public:
    ShareError(int statusCode, Text message) : std::runtime_error("Share request failed"), status(statusCode), key(message) {}
    int status;
    Text key;
};

class Handle {
public:
    Handle() = default;
    explicit Handle(HANDLE native) : value_(native) {}
    ~Handle();
    Handle(Handle&& other) noexcept;
    Handle& operator=(Handle&& other) noexcept;
    Handle(const Handle&) = delete;
    Handle& operator=(const Handle&) = delete;
    HANDLE get() const { return value_; }
private:
    HANDLE value_ = INVALID_HANDLE_VALUE;
};

class File {
public:
    explicit File(Handle handle) : handle_(std::move(handle)) {}
    std::uint64_t size() const;
    void seek(std::uint64_t offset) const;
    size_t read(void* buffer, size_t size) const;
    size_t write(const void* buffer, size_t size) const;
private:
    Handle handle_;
};

struct Entry {
    std::wstring name;
    bool directory;
    std::uint64_t size;
};

class ShareTarget {
public:
    explicit ShareTarget(const std::filesystem::path& path);
    const std::filesystem::path& path() const { return labelPath_; }
    bool is_directory() const { return directory_; }
    std::wstring name(Language language) const;
    std::vector<Entry> list(std::wstring_view relative) const;
    File open_file(std::wstring_view relative) const;
private:
    struct LockedPath {
        std::filesystem::path path;
        std::vector<Handle> directories;
        Handle item;
        BY_HANDLE_FILE_INFORMATION info;
    };
    LockedPath open(std::wstring_view relative, bool read) const;
    std::filesystem::path labelPath_;
    std::filesystem::path root_;
    BY_HANDLE_FILE_INFORMATION rootInfo_{};
    bool directory_{};
};

File temporary_file();
std::wstring_view basename(std::wstring_view relative);
}
