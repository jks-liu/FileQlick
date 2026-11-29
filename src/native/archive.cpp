#include "pack.h"
#include <archive.h>
#include <archive_entry.h>
#include <algorithm>
#include <array>
#include <memory>

namespace fq {
namespace {
struct Output {
    const File& file;
    const std::function<bool()>& cancelled;
};

la_ssize_t write_archive(archive*, void* context, const void* buffer, size_t length) {
    const auto& output = *static_cast<Output*>(context);
    try {
        if (!output.cancelled() && output.file.write(buffer, length) == length)
            return static_cast<la_ssize_t>(length);
    } catch (const std::exception&) {
        // libarchive's C callbacks must return errors without propagating exceptions.
    }
    return -1;
}

void check(archive* writer, int status) {
    if (status < ARCHIVE_OK) {
        const auto error = archive_error_string(writer);
        throw std::runtime_error(error ? error : "Could not create archive");
    }
}

void add_entry(archive* writer, const std::wstring& name, bool directory, const File* input,
               const std::function<bool()>& cancelled) {
    const std::unique_ptr<archive_entry, decltype(&archive_entry_free)> entry(archive_entry_new(), archive_entry_free);
    if (!entry) throw std::bad_alloc();
    archive_entry_copy_pathname_w(entry.get(), name.c_str());
    archive_entry_set_filetype(entry.get(), directory ? AE_IFDIR : AE_IFREG);
    archive_entry_set_perm(entry.get(), directory ? 0755 : 0644);
    const auto size = input ? input->size() : 0;
    archive_entry_set_size(entry.get(), static_cast<la_int64_t>(size));
    check(writer, archive_write_header(writer, entry.get()));
    if (input) {
        std::array<char, 64 * 1024> buffer{};
        std::uint64_t remaining = size;
        while (remaining) {
            if (cancelled()) throw ShareError(500, Text::ReadFailed);
            const auto count = input->read(buffer.data(), static_cast<size_t>(std::min<std::uint64_t>(remaining, buffer.size())));
            if (!count || archive_write_data(writer, buffer.data(), count) != static_cast<la_ssize_t>(count))
                throw ShareError(500, Text::ReadFailed);
            remaining -= count;
        }
    }
    check(writer, archive_write_finish_entry(writer));
}
}

void build_archive(const ShareTarget& target, std::wstring directory, std::wstring name, bool sevenZip,
                   const File& output, const std::function<bool()>& cancelled) {
    Output sink{output, cancelled};
    const std::unique_ptr<archive, decltype(&archive_write_free)> writer(archive_write_new(), archive_write_free);
    if (!writer) throw std::bad_alloc();
    if (sevenZip) {
        check(writer.get(), archive_write_set_format_7zip(writer.get()));
        check(writer.get(), archive_write_set_format_option(writer.get(), nullptr, "compression", "lzma2"));
    } else {
        check(writer.get(), archive_write_set_format_zip(writer.get()));
        check(writer.get(), archive_write_set_format_option(writer.get(), nullptr, "compression", "deflate"));
        check(writer.get(), archive_write_set_format_option(writer.get(), nullptr, "hdrcharset", "UTF-8"));
    }
    check(writer.get(), archive_write_set_bytes_per_block(writer.get(), 0));
    check(writer.get(), archive_write_open(writer.get(), &sink, nullptr, write_archive, nullptr));

    std::vector<std::pair<std::wstring, std::wstring>> pending;
    pending.emplace_back(std::move(directory), std::move(name));
    while (!pending.empty()) {
        if (cancelled()) throw ShareError(500, Text::ReadFailed);
        auto [current, archivePath] = std::move(pending.back());
        pending.pop_back();
        const auto entries = target.list(current);
        add_entry(writer.get(), archivePath, true, nullptr, cancelled);
        for (const auto& entry : entries) {
            if (cancelled()) throw ShareError(500, Text::ReadFailed);
            const auto relative = current.empty() ? entry.name : current + L'/' + entry.name;
            auto destination = archivePath + L'/' + entry.name;
            if (entry.directory) {
                pending.emplace_back(relative, std::move(destination));
            } else {
                const auto file = target.open_file(relative);
                add_entry(writer.get(), destination, false, &file, cancelled);
            }
        }
    }
    check(writer.get(), archive_write_close(writer.get()));
}
}
