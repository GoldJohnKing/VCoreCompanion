#pragma once

#include <mutex>

class WSAManager
{
public:
    static void Init();

    WSAManager(const WSAManager&) = delete;
    WSAManager& operator=(const WSAManager&) = delete;
    WSAManager(WSAManager&&) = delete;
    WSAManager& operator=(WSAManager&&) = delete;

private:
    WSAManager();
    ~WSAManager();

    static inline std::mutex m_mutex;
};
