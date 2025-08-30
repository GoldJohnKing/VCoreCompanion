#include "pch.h"

#include "UDPSocket.h"

#include "Log.h"
#include "WSAManager.h"

#include <string>
#include <vector>
#include <cstdint>

#include <winsock2.h>
#include <ws2tcpip.h>
#include <wininet.h>
#pragma comment(lib, "Ws2_32.lib")

UDPSocket::UDPSocket()
{
    // Initialize Winsock
    WSAManager::Init();

    // Create UDP Socket
    m_socket = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (INVALID_SOCKET == m_socket)
    {
        WSACleanup();
        throw std::runtime_error("[UDPSocket] Socket Creation Failed");
    }

    // Enable Broadcast
    constexpr BOOL broadcast = TRUE;
    if (SOCKET_ERROR == setsockopt(m_socket, SOL_SOCKET, SO_BROADCAST,
        reinterpret_cast<const char*>(&broadcast), sizeof(broadcast)))
    {
        throw std::runtime_error("[UDPSocket] Enable Broadcast Failed");
    }
}

UDPSocket::~UDPSocket()
{
    if (INVALID_SOCKET == m_socket)
    {
        closesocket(m_socket);
    }
}

int UDPSocket::SendTo(const std::string& ip, const uint16_t port, const std::vector<char>& data) const
{
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    if (inet_pton(AF_INET, ip.c_str(), &address.sin_addr) <= 0)
    {
        LOG_ERROR("[UDPSocket] Invalid IP Address " << ip);
    }

    const int bytes_sent = sendto(m_socket, data.data(), data.size(), 0,
        reinterpret_cast<const sockaddr*>(&address), sizeof(address));
    if (SOCKET_ERROR == bytes_sent)
    {
        LOG_ERROR("[UDPSocket] SendTo Failed");
    }

    return bytes_sent;
}

int UDPSocket::ReceiveFrom(std::vector<char>& buffer, std::string& remote_address, uint16_t& remote_port,
    const DWORD timeout_ms) const
{
    if (SOCKET_ERROR == setsockopt(m_socket, SOL_SOCKET, SO_RCVTIMEO,
        reinterpret_cast<const char*>(&timeout_ms), sizeof(timeout_ms)))
    {
        LOG_ERROR("[UDPSocket] Set Receive Timeout Failed");
        return false;
    }

    sockaddr_in address;
    int address_size = sizeof(address);

    const int bytes_received = recvfrom(m_socket, buffer.data(), static_cast<int>(buffer.size()),
        0, reinterpret_cast<sockaddr*>(&address), &address_size);
    if (SOCKET_ERROR == bytes_received)
    {
        LOG_ERROR("[UDPSocket] ReceiveFrom Failed");
    }

    remote_address.resize(INET_ADDRSTRLEN);
    inet_ntop(AF_INET, &(address.sin_addr), remote_address.data(), INET_ADDRSTRLEN);
    remote_port = ntohs(address.sin_port);

    return bytes_received;
}
