#include "pch.h"

#include "TCPSocket.h"

#include "WSAManager.h"

#include <vector>
#include <string>
#include <stdexcept>

#include <winsock2.h>
#include <ws2tcpip.h>
#pragma comment(lib, "Ws2_32.lib")

TCPSocket::TCPSocket(const std::string& ip, const uint16_t port)
{
    WSAManager::Init();

    m_socket = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (INVALID_SOCKET == m_socket)
    {
        throw std::runtime_error("[TCPSocket] Socket Creation Failed");
    }

	u_long mode = 1; // 1 for non-blocking mode
    if (ioctlsocket(m_socket, FIONBIO, &mode) != NO_ERROR)
    {
        throw std::runtime_error("[TCPSocket] ioctlsocket failed to set non-blocking mode");
    }

    sockaddr_in server_address{};
    server_address.sin_family = AF_INET;
    server_address.sin_port = htons(port);
    if (inet_pton(AF_INET, ip.c_str(), &server_address.sin_addr) <= 0)
    {
        throw std::runtime_error("[TCPSocket] Invalid IP Address");
    }

    if (connect(m_socket, reinterpret_cast<sockaddr*>(&server_address), sizeof(server_address)) == SOCKET_ERROR)
    {
        if (WSAEWOULDBLOCK != WSAGetLastError())
        {
            closesocket(m_socket);
            m_socket = INVALID_SOCKET;

            throw std::runtime_error("[TCPSocket] Connect Failed");
        }

    	std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
}

TCPSocket::~TCPSocket()
{
    if (INVALID_SOCKET != m_socket)
    {
        closesocket(m_socket);
        m_socket = INVALID_SOCKET;
    }
}

bool TCPSocket::CheckAlive() const
{
    if (INVALID_SOCKET == m_socket)
        return false;

    char buffer;
    if (recv(m_socket, &buffer, 1, MSG_PEEK) == SOCKET_ERROR)
    {
        return WSAEWOULDBLOCK == WSAGetLastError(); // WSAEWOULDBLOCK: no data available in non-blocking mode
    }

    return true;
}

bool TCPSocket::IsValid() const
{
    return INVALID_SOCKET != m_socket;
}

int TCPSocket::Send(const std::vector<uint8_t>& data) const
{
    if (INVALID_SOCKET == m_socket) return -1;
    const int bytes_sent = send(m_socket, reinterpret_cast<const char*>(data.data()), static_cast<int>(data.size()), 0);
    return bytes_sent;
}

int TCPSocket::Receive(std::vector<uint8_t>& buffer) const
{
    if (INVALID_SOCKET == m_socket) return -1;

    const int bytes_received = recv(m_socket, reinterpret_cast<char*>(buffer.data()), static_cast<int>(buffer.size()), 0);
    return bytes_received;
}
