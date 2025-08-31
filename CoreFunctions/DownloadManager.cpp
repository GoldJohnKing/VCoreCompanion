#include "pch.h"

#include "DownloadManager.h"

#include <mutex>
#include <deque>
#include <string>
#include <thread>
#include <filesystem>
#include <chrono>
#include <iostream>
#include <fstream>

#include "HTTPDownloader.h"
#include "Log.h"

DownloadManager::DownloadManager(std::wstring download_path, const std::wstring& file_extension) :
    m_download_path(std::move(download_path))
{
    std::wstringstream iss(file_extension);
    std::wstring ext;

    while (iss >> ext)
    {
        if (ext[0] != '.')
            ext = L"." + ext;

        std::ranges::transform(ext, ext.begin(), ::tolower);
        m_file_extension.push_back(ext);
    }

    InitUnfinishedMarkDirectory();

    LOG_INFO("[DownloadManager] Starting Download Thread");

    m_is_running = true;
    m_download_thread = std::thread(&DownloadManager::ThreadFunc, this);
}

DownloadManager::~DownloadManager()
{
    m_is_running = false;

    if (m_download_thread.joinable())
    {
        m_download_thread.join();
    }

    LOG_INFO("[DownloadManager] Download Thread Joined");
}

void DownloadManager::CreateTask(const std::string& url)
{
	// Get Filename from URL
    size_t pos = url.find_last_of('/');
    if (std::string::npos == pos)
    {
        LOG_INFO("[DownloadManager] Invalid URL, no '/' found: " << url);
        return;
	}

    const std::string filename = url.substr(pos + 1);

	// Check File Extension
    if (!m_file_extension.empty())
    {
        pos = url.find_last_of('.');
        if (std::string::npos == pos)
        {
            LOG_INFO("[DownloadManager] File extension not found in filename: " << filename);
            return;
		}

        std::string temp_file_extension = url.substr(pos);
        std::wstring file_extension(temp_file_extension.begin(), temp_file_extension.end());
    	std::ranges::transform(file_extension, file_extension.begin(), ::tolower);
        if (m_file_extension.end() == std::ranges::find(m_file_extension, file_extension))
        {
            LOG_INFO("[DownloadManager] File extension not match: ");
            return;
        }
    }

    // Create Unfinished Mark File
    const auto mark_file_path = m_unfinished_mark_path / filename;
    std::ofstream file(mark_file_path, std::ios::out);
    file << url;
    file.close();

    std::lock_guard<std::mutex> lock(m_mutex);
    m_download_tasks.push_back(url);

    LOG_INFO("[DownloadManager] Added url to download list, url = " << url << ", list size = " << m_download_tasks.size());
}

void DownloadManager::ThreadFunc()
{
    while (m_is_running)
    {
        std::string url; // New task url

        { // Scope for lock_guard
            std::lock_guard<std::mutex> lock(m_mutex);

            if (!m_is_busy && !m_download_tasks.empty())
            {
                url = m_download_tasks.front();
                m_download_tasks.pop_front();

                m_is_busy = true;
            }
        }

        if (url.empty())
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
            continue;
        }

        try {
            LOG_INFO("[DownloadThread] Starting download for url = " << url);

            std::filesystem::create_directories(m_download_path);

            const std::string file_name = url.substr(url.find_last_of('/') + 1);
            const auto file_path = std::filesystem::path(m_download_path) / file_name;

            if (!HTTPDownloader::Download(url, file_path))
            {
                LOG_ERROR("[DownloadThread] Download Failed for url = " << url);
            }
            else
            {
                LOG_INFO("[DownloadThread] Download Finished, path = " << file_path.string());

                // Delete Unfinished Mark File
                const auto mark_file_path = m_unfinished_mark_path / file_name;
                if (std::filesystem::exists(mark_file_path))
                {
                    std::filesystem::remove(mark_file_path);
                    LOG_INFO("[DownloadThread] Unfinished Mark File Deleted, path = " << mark_file_path.string());
                }
            }
        }
        catch (const std::exception& e)
        {
            LOG_ERROR("[DownloadThread] Exception Caught for url = " << url << ", reason: " << e.what());
        }
        catch (...)
        {
            LOG_ERROR("[DownloadThread] Unknown Exception Caught for url = " << url);
        }

        { // Scope for lock_guard
            std::lock_guard<std::mutex> lock(m_mutex);
            m_is_busy = false;
        }
    }
}

void DownloadManager::InitUnfinishedMarkDirectory()
{
    // Get Current User's Temp Path
    char buffer[MAX_PATH];
    DWORD len = GetTempPathA(MAX_PATH, buffer);
    m_unfinished_mark_path = std::filesystem::path(buffer) / TEMP_DIR_NAME;

    if (!std::filesystem::exists(m_unfinished_mark_path))
    {
        std::filesystem::create_directories(m_unfinished_mark_path);
        LOG_INFO("[DownloadManager] Created unfinished mark directory: " << m_unfinished_mark_path.string());
    }
    else
    {
        for (const auto& entry : std::filesystem::directory_iterator(m_unfinished_mark_path))
        {
            try {
                std::filesystem::remove_all(entry.path());
                LOG_INFO("[DownloadManager] Cleared previous unfinished mark directory: " << m_unfinished_mark_path.string());
            }
            catch (const std::exception& e)
            {
                LOG_ERROR("[DownloadThread] Clear Previous unfinished mark directory Failed, path = " << m_unfinished_mark_path.string() << ", reason: " << e.what());
            }
            catch (...)
            {
                LOG_ERROR("[DownloadThread] Unknown Exception Caught when cleaning previous unfinished mark directory: " << m_unfinished_mark_path.string());
            }
        }
    }
}

void DownloadManager::LoadUnfinishedTasks()
{
    if (!std::filesystem::exists(m_unfinished_mark_path)) return;

    for (const auto& entry : std::filesystem::directory_iterator(m_unfinished_mark_path))
    {
        if (entry.is_regular_file())
        {
            std::ifstream file(entry.path());
            std::string url((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
            CreateTask(url);

            LOG_INFO("[DownloadManager] Resume Unfinished Task from File " << entry.path().string() << ", url = " << url);
        }
    }
}
