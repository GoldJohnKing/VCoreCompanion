#pragma once

#include <string>
#include <filesystem>
#include <mutex>

#include <wininet.h>

class HTTPDownloader
{
public:
    HTTPDownloader(const HTTPDownloader&) = delete;
    HTTPDownloader& operator=(const HTTPDownloader&) = delete;
    HTTPDownloader(HTTPDownloader&&) = delete;
    HTTPDownloader& operator=(HTTPDownloader&&) = delete;

    static bool Download(const std::string& url, const std::filesystem::path& path);

private:
    explicit HTTPDownloader();
    ~HTTPDownloader();

    static HTTPDownloader& Instance();
    bool DownloadInternal(const std::string& url, const std::filesystem::path& path);

    HINTERNET m_hInternet;
    std::mutex m_mutex;
};
