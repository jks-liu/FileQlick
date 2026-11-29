#include <httplib.h>
#include "server.h"
#include "pack.h"
#include "page.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <format>
#include <mutex>
#include <thread>

namespace fq {
namespace {
void error(httplib::Response& response, int status, Language language, Text message) {
    response.status = status;
    response.set_content(utf8(text(language, message)), "text/plain; charset=utf-8");
}

class ArchiveSlot {
public:
    explicit ArchiveSlot(std::atomic_bool& busy) : busy_(busy), acquired_(!busy.exchange(true)) {}
    ~ArchiveSlot() { if (acquired_) busy_.store(false); }
    bool acquired() const { return acquired_; }
private:
    std::atomic_bool& busy_;
    bool acquired_;
};
}

struct ShareServer::Impl {
    ShareTarget target;
    Language defaultLanguage;
    const std::string route = "/" + token();
    std::mutex networkMutex;
    std::vector<Network> available;
    std::atomic_bool stopping = false;
    std::atomic_bool archiveBusy = false;
    httplib::Server server;
    std::thread listener;
    int port = -1;

    Impl(const std::filesystem::path& path, Language language) : target(path), defaultLanguage(language) {
        refresh();
        server.new_task_queue = [] { return new httplib::ThreadPool(8, 32); };
        server.set_keep_alive_max_count(1).set_read_timeout(3).set_write_timeout(2).set_payload_max_length(4096);
        server.set_pre_routing_handler([this](const auto& request, auto& response) {
            handle(request, response);
            return httplib::Server::HandlerResponse::Handled;
        });
        port = server.bind_to_any_port("0.0.0.0");
        if (port < 1) throw std::runtime_error("Could not bind HTTP listener");
        listener = std::thread([this] { server.listen_after_bind(); });
        server.wait_until_ready();
        if (!server.is_running()) {
            listener.join();
            throw std::runtime_error("Could not start HTTP listener");
        }
    }

    ~Impl() {
        stopping.store(true);
        server.stop();
        if (listener.joinable()) listener.join();
    }

    std::vector<Network> refresh() {
        auto current = networks();
        std::scoped_lock lock(networkMutex);
        available = current;
        return current;
    }

    bool local(const httplib::Request& request) {
        if (request.local_addr == "127.0.0.1" && request.remote_addr == "127.0.0.1") return true;
        std::scoped_lock lock(networkMutex);
        return std::ranges::any_of(available, [&](const auto& adapter) {
            return adapter.address == request.local_addr && adapter.contains(request.remote_addr);
        });
    }

    void handle(const httplib::Request& request, httplib::Response& response) {
        const auto language = request_language(request.get_param_value("lang"),
            request.get_header_value("Accept-Language"), defaultLanguage);
        response.set_header("Content-Language", std::string(language_tag(language)));
        response.set_header("Cache-Control", "no-store");
        response.set_header("Referrer-Policy", "no-referrer");
        response.set_header("X-Content-Type-Options", "nosniff");
        response.set_header("Content-Security-Policy", "default-src 'none'; style-src 'unsafe-inline'; base-uri 'none'; frame-ancestors 'none'");
        try {
            const std::string_view path = request.path;
            if (stopping.load() || !local(request) ||
                (path != route && !path.starts_with(route + "/"))) {
                error(response, 404, language, Text::InvalidLink);
                return;
            }
            if (request.method != "GET" && request.method != "HEAD") {
                response.set_header("Allow", "GET, HEAD");
                error(response, 405, language, Text::UnsupportedMethod);
                return;
            }

            const auto endpoint = path.substr(route.size());
            const bool index = endpoint.empty() || endpoint == "/";
            const auto relative = target.is_directory() ? wide(request.get_param_value("p")) : L"";
            if (index && target.is_directory()) {
                response.set_content(folder_page(route, target.name(language), relative, target.list(relative), language),
                    "text/html; charset=utf-8");
            } else if ((index && !target.is_directory()) || (endpoint == "/file" && target.is_directory())) {
                if (target.is_directory() && relative.empty()) throw ShareError(404, Text::MissingItem);
                auto file = target.open_file(relative);
                const auto name = target.is_directory() ? std::wstring(basename(relative)) : target.name(language);
                send(response, name, "application/octet-stream", std::move(file));
            } else if (endpoint == "/archive" && target.is_directory()) {
                archive(request, response, relative, language);
            } else {
                error(response, 404, language, Text::InvalidLink);
            }
        } catch (const ShareError& failure) {
            error(response, failure.status, language, failure.key);
        } catch (const std::invalid_argument&) {
            error(response, 404, language, Text::MissingItem);
        } catch (const std::exception&) {
            error(response, 500, language, Text::ReadFailed);
        }
    }

    void archive(const httplib::Request& request, httplib::Response& response, const std::wstring& relative, Language language) {
        const auto format = request.get_param_value("format");
        if (format != "zip" && format != "7z") {
            error(response, 400, language, Text::InvalidFormat);
            return;
        }
        if (request.method == "HEAD") {
            response.set_header("Allow", "GET");
            error(response, 405, language, Text::OpenDownload);
            return;
        }
        const auto slot = std::make_shared<ArchiveSlot>(archiveBusy);
        if (!slot->acquired()) {
            error(response, 409, language, Text::ArchiveBusy);
            return;
        }
        auto output = temporary_file();
        const auto name = relative.empty() ? target.name(language) : std::wstring(basename(relative));
        const bool sevenZip = format == "7z";
        build_archive(target, relative, name, sevenZip, output,
            [&] { return stopping.load() || request.is_connection_closed(); });
        send(response, name + (sevenZip ? L".7z" : L".zip"),
            sevenZip ? "application/x-7z-compressed" : "application/zip", std::move(output), slot);
    }

    void send(httplib::Response& response, const std::wstring& name, const char* type, File file,
              std::shared_ptr<ArchiveSlot> slot = {}) {
        auto source = std::make_shared<File>(std::move(file));
        const auto size = static_cast<size_t>(source->size());
        response.set_header("Content-Disposition", "attachment; filename=\"download\"; filename*=UTF-8''" + url_encode(utf8(name)));
        response.set_header("Accept-Ranges", "bytes");
        response.set_content_provider(size, type,
            [this, source](size_t offset, size_t length, httplib::DataSink& sink) {
                if (stopping.load()) return false;
                try {
                    std::array<char, 64 * 1024> buffer;
                    source->seek(offset);
                    const auto n = source->read(buffer.data(), std::min(length, buffer.size()));
                    return n != 0 && sink.write(buffer.data(), n);
                } catch (const std::exception&) {
                    return false;
                }
            },
            [slot = std::move(slot)](bool) {});
    }
};

ShareServer::ShareServer(const std::filesystem::path& path, Language language) : impl_(std::make_unique<Impl>(path, language)) {}
ShareServer::~ShareServer() = default;
const ShareTarget& ShareServer::target() const { return impl_->target; }
std::vector<Network> ShareServer::refresh_networks() { return impl_->refresh(); }
std::string ShareServer::link(std::string_view address) const {
    return std::format("http://{}:{}{}", address, impl_->port, impl_->route);
}
}
