#include "pch.h"

#include "HTTPDownloader.h"
#include "Log.h"

#include <fstream>

#include <wininet.h>
#pragma comment(lib, "wininet.lib")

HTTPDownloader::HTTPDownloader()
{
    m_hInternet = InternetOpenA("HTTPDownloader", INTERNET_OPEN_TYPE_PRECONFIG,
        nullptr, nullptr, 0);

    if (!m_hInternet)
    {
        throw std::runtime_error("InternetOpenA failed");
    }
}

HTTPDownloader::~HTTPDownloader()
{
    if (m_hInternet)
    {
        InternetCloseHandle(m_hInternet);
        m_hInternet = nullptr;
    }
}

bool HTTPDownloader::Download(const std::string& url, const std::filesystem::path& path)
{
    return Instance().DownloadInternal(url, path);
}

HTTPDownloader& HTTPDownloader::Instance()
{
    static HTTPDownloader instance;
    return instance;
}

bool HTTPDownloader::DownloadInternal(const std::string& url, const std::filesystem::path& path)
{
    if (!m_hInternet)
    {
        LOG_ERROR("[HTTPDownloader] Invalid Internet Handle");
        return false;
    }

    HINTERNET hUrl = nullptr;

    { // Scope for lock_guard
        std::lock_guard<std::mutex> lock(m_mutex);

        hUrl = InternetOpenUrlA(m_hInternet, url.c_str(), nullptr, 0,
            INTERNET_FLAG_RELOAD | INTERNET_FLAG_NO_CACHE_WRITE, 0);
    }

    if (!hUrl)
    {
        LOG_ERROR("[HTTPDownloader] InternetOpenUrlA Failed for " << url);
        return false;
    }

    std::ofstream ofs(path, std::ios::binary);

    if (!ofs)
    {
        LOG_ERROR("[HTTPDownloader] File Operation Failed for " << path);
        InternetCloseHandle(hUrl);
        return false;
    }

    char buffer[8192];
    DWORD bytes_read = 0;

    while (InternetReadFile(hUrl, buffer, sizeof(buffer), &bytes_read) && bytes_read > 0)
    {
        ofs.write(buffer, bytes_read);
    }

    ofs.close();
    InternetCloseHandle(hUrl);

    return true;
}
