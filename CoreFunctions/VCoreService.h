#pragma once

#include <string>
#include <thread>
#include <atomic>
#include <memory>
#include <mutex>

#include "TCPSocket.h"
#include "DownloadManager.h"

class VCoreService
{
public:
    explicit VCoreService(std::wstring download_path, std::wstring file_extension);
    ~VCoreService();

    void Restart();

    bool IsConnecting();
    bool IsRunning();
    bool IsDisconnected();

private:
    void StartMainThread();
    bool Connect();
    void Disconnect();
    bool FindDevice(std::string& device_id, std::string& device_ip, std::string& firmware_version) const;
    bool ConnectDevice(const std::string& ip);
    bool SendLoginRequest(const std::string& ip, const std::string& device_id);
    void SyncLocalTime();
    void StartKeepaliveThread();
    void EnterPicTransferMode();
    void ReceiveMessages();

    std::wstring m_download_path;
    std::wstring m_file_extension;
    std::unique_ptr<TCPSocket> m_tcp_socket = nullptr;
    std::unique_ptr<DownloadManager> m_download_manager = nullptr;
    std::thread m_main_thread;
    std::thread m_tcp_receive_thread;
    std::thread m_keepalive_thread;
    std::atomic<int64_t> m_last_received_keepalive_time = 0;
    std::mutex m_mutex;

    enum class Status
    {
        Connecting,
        Connected,
        Running,
        Disconnecting,
        Disconnected,
    };

    std::atomic<Status> m_status = Status::Disconnected;
    std::atomic<bool> m_stop = false;

    const int HEADER_LENGTH = 19;
};
