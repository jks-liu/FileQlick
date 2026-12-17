#include <httplib.h>
#include <archive.h>
#include <archive_entry.h>
#include "server.h"
#include <array>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <future>
#include <iostream>
#include <map>
#include <random>
#include <set>
#include <thread>

namespace fs = std::filesystem;
using namespace fq;
using namespace std::chrono_literals;

namespace {
void require(bool condition, std::string_view context) {
    if (!condition) throw std::runtime_error(std::string(context));
}

struct Fixture {
    const fs::path path = fs::temp_directory_path() / wide("FileQlick-test-" + token());
    Fixture() { fs::create_directory(path); }
    ~Fixture() { std::error_code ignored; fs::remove_all(path, ignored); }
};

struct Connection {
    std::string route;
    httplib::Client client;
    explicit Connection(const std::string& url)
        : route(url.substr(url.find('/', 7))), client(url.substr(0, url.find('/', 7))) {
        client.set_connection_timeout(3);
        client.set_read_timeout(30);
    }
};

std::wstring archive_name(archive_entry* entry) {
    if (const auto name = archive_entry_pathname_utf8(entry)) return wide(name);
    const auto name = archive_entry_pathname_w(entry);
    require(name != nullptr, "archive entry name");
    return name;
}

void check_archive(const std::string& body, std::wstring root, const std::wstring& file, std::string_view expected) {
    const std::unique_ptr<archive, decltype(&archive_read_free)> reader(archive_read_new(), archive_read_free);
    archive_read_support_format_zip(reader.get());
    archive_read_support_format_7zip(reader.get());
    require(archive_read_open_memory(reader.get(), body.data(), body.size()) == ARCHIVE_OK, "open downloaded archive");
    archive_entry* entry{};
    std::set<std::wstring> directories;
    std::map<std::wstring, std::string> files;
    int status;
    while ((status = archive_read_next_header(reader.get(), &entry)) == ARCHIVE_OK || status == ARCHIVE_WARN) {
        auto name = archive_name(entry);
        if (archive_entry_filetype(entry) == AE_IFDIR) {
            if (name.ends_with(L'/')) name.pop_back();
            directories.insert(name);
            continue;
        }
        std::string& content = files[name];
        std::array<char, 4096> block{};
        la_ssize_t amount;
        while ((amount = archive_read_data(reader.get(), block.data(), block.size())) > 0)
            content.append(block.data(), static_cast<size_t>(amount));
        require(amount == 0, "archive entry content");
    }
    require(status == ARCHIVE_EOF, "end of archive");
    require(directories.contains(root + L"/空目录"), "empty directory in archive");
    require(files.contains(root + L"/空文件") && files.at(root + L"/空文件").empty(), "empty file in archive");
    require(files.contains(root + L"/" + file) && files.at(root + L"/" + file) == expected, "archived file bytes");
    require(files.size() == 2, "archive contains only selected files");
}

void check_with_7zip(const fs::path& fixture, std::string_view extension, const std::string& body,
                     const std::wstring& file, std::string_view expected) {
    wchar_t programFiles[MAX_PATH]{};
    const auto length = GetEnvironmentVariableW(L"ProgramFiles", programFiles, MAX_PATH);
    if (!length || length >= MAX_PATH) return;
    const fs::path tool = fs::path(programFiles) / L"7-Zip" / L"7z.exe";
    if (!fs::exists(tool)) return;
    const auto archive = fixture / (L"independent." + wide(extension));
    const auto output = fixture / (L"independent-" + wide(extension));
    std::ofstream(archive, std::ios::binary).write(body.data(), static_cast<std::streamsize>(body.size()));
    auto command = L"\"" + tool.native() + L"\" x -y -bso0 -bsp0 -bse0 -o\"" + output.native() + L"\" \"" + archive.native() + L"\"";
    STARTUPINFOW startup{sizeof(startup)};
    PROCESS_INFORMATION child{};
    require(CreateProcessW(tool.c_str(), command.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW,
        nullptr, nullptr, &startup, &child) != FALSE, "start independent 7-Zip reader");
    Handle process(child.hProcess);
    Handle thread(child.hThread);
    require(WaitForSingleObject(process.get(), 30000) == WAIT_OBJECT_0, "7-Zip extraction completes");
    DWORD status{};
    require(GetExitCodeProcess(process.get(), &status) && status == 0, "7-Zip accepts the generated archive");
    const auto folder = output / L"共享目录" / L"子目录 +";
    std::ifstream data(folder / file, std::ios::binary);
    const std::string extracted{std::istreambuf_iterator<char>(data), {}};
    require(extracted == expected && fs::is_directory(folder / L"空目录"), "independent Unicode archive extraction");
}

std::set<fs::path> temp_archives() {
    const auto directory = fs::temp_directory_path() / L"FileQlick";
    std::set<fs::path> result;
    if (fs::exists(directory)) {
        for (const auto& item : fs::directory_iterator(directory)) result.insert(item.path());
    }
    return result;
}

bool wait_for(const std::function<bool()>& check) {
    const auto deadline = std::chrono::steady_clock::now() + 8s;
    while (std::chrono::steady_clock::now() < deadline) {
        if (check()) return true;
        std::this_thread::sleep_for(20ms);
    }
    return false;
}
}

int main() try {
    Network first{L"Wi-Fi", "192.168.1.20", 0xc0a80114, 24, token()};
    Network other = first;
    other.visibilityKey = token();
    require(!first.qr_hidden() && first.set_qr_hidden(true), "hide a network");
    auto renewed = first;
    renewed.address = "192.168.1.21";
    ++renewed.ip;
    require(renewed.qr_hidden() && !other.qr_hidden(), "persist per network across address changes");
    require(renewed.set_qr_hidden(false) && !first.qr_hidden(), "restore a network");
    Fixture fixture;
    const std::wstring folderName = L"共享目录";
    const std::wstring nestedName = L"子目录 +";
    const std::wstring fileName = L"码递 [#&+] 示例.txt";
    const std::string sample = "FileQlick native integration";
    const auto directory = fixture.path / folderName;
    const auto nested = directory / nestedName;
    const auto file = nested / fileName;
    fs::create_directories(nested / L"空目录");
    std::ofstream(nested / L"空文件", std::ios::binary);
    std::ofstream(file, std::ios::binary) << sample;
    fs::create_directory(fixture.path / L"outside");
    const auto junction = directory / L"联接";
    const bool hasLink = CreateSymbolicLinkW(junction.c_str(), (fixture.path / L"outside").c_str(),
        SYMBOLIC_LINK_FLAG_DIRECTORY | SYMBOLIC_LINK_FLAG_ALLOW_UNPRIVILEGED_CREATE) != FALSE;

    ShareServer sharedFile(file, Language::zh);
    Connection fileClient(sharedFile.link("127.0.0.1"));
    {
        const auto response = fileClient.client.Get(fileClient.route);
        require(response && response->status == 200 && response->body == sample, "direct file download");
        require(response->get_header_value("Content-Disposition").ends_with(url_encode(utf8(fileName))), "UTF-8 attachment name");
        const auto range = fileClient.client.Get(fileClient.route, httplib::Headers{{"Range", "bytes=0-3"}});
        require(range && range->status == 206 && range->body == "File", "file range response");
        const auto head = fileClient.client.Head(fileClient.route);
        require(head && head->status == 200 && head->get_header_value("Content-Length") == std::to_string(sample.size()), "file HEAD response");
    }
    for (const auto& network : sharedFile.refresh_networks()) {
        Connection adapter(sharedFile.link(network.address));
        const auto response = adapter.client.Get(adapter.route);
        require(response && response->status == 200 && response->body == sample, "adapter endpoint");
    }

    auto folder = std::make_unique<ShareServer>(directory, Language::zh);
    Connection browser(folder->link("127.0.0.1"));
    const auto base = browser.route;
    const auto nestedQuery = "?p=" + url_encode(utf8(nestedName));
    auto response = browser.client.Get(base + nestedQuery, httplib::Headers{{"Accept-Language", "fr, zh-CN;q=0.4, en-US;q=0.9"}});
    require(response && response->status == 200 && response->body.find("Download ZIP") != std::string::npos &&
        response->get_header_value("Content-Language") == "en", "English response from browser preferences");
    response = browser.client.Get(base + nestedQuery + "&lang=zh-CN", httplib::Headers{{"Accept-Language", "en-US"}});
    require(response && response->status == 200 && response->body.find("下载 ZIP") != std::string::npos &&
        response->body.find(nestedQuery + "&amp;lang=en") != std::string::npos, "Chinese override and language switch link");
    response = browser.client.Get(base + "/file?p=" + url_encode(utf8(nestedName + L'/' + fileName)));
    require(response && response->status == 200 && response->body == sample, "download Unicode path");
    response = browser.client.Get(base + "/file?p=missing&lang=en");
    require(response && response->status == 404 && response->body.find("outside the share") != std::string::npos, "localized missing file");
    response = browser.client.Get("/missing");
    require(response && response->status == 404, "token required");
    if (hasLink) {
        response = browser.client.Get(base + "?p=" + url_encode(utf8(L"联接")));
        require(response && response->status == 404, "no browsing through reparse point");
    }
    const auto baseline = temp_archives();
    for (const auto* extension : {"zip", "7z"}) {
        for (const bool subdirectory : {false, true}) {
            const std::string link = base + "/archive?format=" + extension +
                (subdirectory ? "&p=" + url_encode(utf8(nestedName)) : "");
            response = browser.client.Get(link);
            if (!response || response->status != 200)
                throw std::runtime_error(std::string("download ") + extension + (response ? ": " + response->body : ""));
            check_archive(response->body, subdirectory ? nestedName : folderName + L'/' + nestedName, fileName, sample);
            if (!subdirectory) check_with_7zip(fixture.path, extension, response->body, fileName, sample);
        }
    }
    require(wait_for([&] { return temp_archives() == baseline; }), "finished archive cleanup");

    {
        std::ofstream data(directory / L"large.bin", std::ios::binary);
        std::mt19937 random(42);
        std::array<std::uint32_t, 16384> block{};
        for (int i = 0; i < 512; ++i) {
            for (auto& unit : block) unit = random();
            data.write(reinterpret_cast<const char*>(block.data()), sizeof(block));
        }
    }
    Connection download(folder->link("127.0.0.1"));
    const auto archiveUrl = download.route + "/archive?format=7z";
    auto packing = std::async(std::launch::async, [&] { return download.client.Get(archiveUrl); });
    require(wait_for([&] { return temp_archives() != baseline; }), "archive in progress");
    response = browser.client.Get(archiveUrl);
    require(response && response->status == 409, "one archive per session");
    download.client.stop();
    require(!packing.get(), "client cancellation");
    require(wait_for([&] { return temp_archives() == baseline; }), "cancelled archive cleanup");

    auto closing = std::async(std::launch::async, [&] { return download.client.Get(archiveUrl); });
    require(wait_for([&] { return temp_archives() != baseline; }), "archive active before shutdown");
    folder.reset();
    const auto stopped = closing.get();
    require(!stopped || stopped->status != 200, "closing stops the archive");
    require(temp_archives() == baseline, "closing cleans archives");
    require(!browser.client.Get(base), "closed HTTP listener");
    response = fileClient.client.Get(fileClient.route);
    require(response && response->status == 200 && response->body == sample, "independent session remains live");
    std::cout << "Native HTTP integration checks passed.\n";
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
