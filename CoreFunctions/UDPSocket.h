#pragma once

#include <winsock2.h>

class UDPSocket
{
public:
    UDPSocket();
    ~UDPSocket();

    UDPSocket(const UDPSocket&) = delete;
    UDPSocket& operator=(const UDPSocket&) = delete;
    UDPSocket(UDPSocket&&) = delete;
    UDPSocket& operator=(UDPSocket&&) = delete;

    int SendTo(const std::string& ip, const uint16_t port, const std::vector<char>& data) const;
    int ReceiveFrom(std::vector<char>& buffer, std::string& remote_address, uint16_t& remote_port, const DWORD timeout_ms) const;

private:
    SOCKET m_socket;
};
