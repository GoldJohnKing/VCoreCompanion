#pragma once

#include <mutex>
#include <deque>
#include <string>
#include <thread>


class DownloadManager
{
public:
    DownloadManager(std::string download_path, const std::string& file_extension);
    ~DownloadManager();

    DownloadManager(const DownloadManager&) = delete;
    DownloadManager& operator=(const DownloadManager&) = delete;
    DownloadManager(DownloadManager&&) = delete;
    DownloadManager& operator=(DownloadManager&&) = delete;

    void CreateTask(const std::string& url);

private:
    void ThreadFunc();
    void InitUnfinishedMarkDirectory();
    void LoadUnfinishedTasks();

    bool m_is_running = false;
    std::thread m_download_thread;

    std::mutex m_mutex; // Lock is needed when modifying and accessing m_download_tasks and m_is_busy
    bool m_is_busy = false;
    std::deque<std::string> m_download_tasks;

    std::string m_download_path;
	std::vector<std::string> m_file_extension;
    std::filesystem::path m_unfinished_mark_path;

    const std::string TEMP_DIR_NAME = "VCoreUnfinishedTasks";
};
