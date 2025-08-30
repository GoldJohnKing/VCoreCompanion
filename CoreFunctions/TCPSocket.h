#pragma once

#include <vector>
#include <string>

#include <winsock2.h>

class TCPSocket
{
public:
    TCPSocket(const std::string& ip, const uint16_t port);
    ~TCPSocket();

    bool CheckAlive() const;
    bool IsValid() const;

    int Send(const std::vector<uint8_t>& data) const;
    int Receive(std::vector<uint8_t>& buffer) const;

private:
    SOCKET m_socket = INVALID_SOCKET;
};
