#include "pch.h"

#include "WSAManager.h"

#include "Log.h"

#include <mutex>
#include <stdexcept>

#include <winsock2.h>
#pragma comment(lib, "Ws2_32.lib")

void WSAManager::Init()
{
    static WSAManager instance;
}

WSAManager::WSAManager()
{
    std::lock_guard<std::mutex> lock(m_mutex);
    WSADATA wsaData;
    if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0)
    {
        throw std::runtime_error("[WSAManager] WSAStartup Failed");
    }
    LOG_INFO("[WSAManager] WSAStartup");
}

WSAManager::~WSAManager()
{
    std::lock_guard<std::mutex> lock(m_mutex);
    WSACleanup();
    LOG_INFO("[WSAManager] WSACleanup");
}
