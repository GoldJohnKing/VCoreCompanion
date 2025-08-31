#include "pch.h"

#include "VCoreService.h"

#include "Log.h"
#include "UDPSocket.h"
#include "TCPSocket.h"
#include "DownloadManager.h"

#include <string>
#include <vector>
#include <thread>
#include <atomic>
#include <chrono>
#include <iostream>
#include <algorithm>
#include <windows.h>

#include "json/include/json.hpp"

VCoreService::VCoreService(std::wstring download_path, std::wstring file_extension)
{
	m_download_path = std::move(download_path);
	m_file_extension = std::move(file_extension);

    LOG_INFO("[VCoreService] Download path = " << m_download_path << ", file extension = " << file_extension);

    StartMainThread();
}

VCoreService::~VCoreService()
{
    m_stop = true;

    if (m_main_thread.joinable())
        m_main_thread.join();
}

void VCoreService::Restart()
{
    if (Status::Disconnected == m_status)
    {
        if (m_main_thread.joinable())
            m_main_thread.join();

        StartMainThread();
    }
}

bool VCoreService::IsConnecting()
{
    return Status::Connecting == m_status;
}

bool VCoreService::IsRunning()
{
    return Status::Connected == m_status || Status::Running == m_status;
}

bool VCoreService::IsDisconnected()
{
    return Status::Disconnected == m_status;
}

void VCoreService::StartMainThread()
{
	m_main_thread = std::thread([this]()
	{
        m_status = Status::Connecting;

		while (Status::Disconnected != m_status)
		{
            switch (m_status)
            {
            case Status::Connecting:
                LOG_INFO("[VCoreService] Connecting");
                if (!Connect()) std::this_thread::sleep_for(std::chrono::seconds(1));
                break;
            case Status::Connected:
                m_status = Status::Running;
                SyncLocalTime();
                EnterPicTransferMode();
                StartKeepaliveThread();
                m_download_manager = std::make_unique<DownloadManager>(m_download_path, m_file_extension);
                break;
            case Status::Running:
                if (m_stop)
                {
                    m_status = Status::Disconnecting;
                    break;
				}
                std::this_thread::sleep_for(std::chrono::seconds(1));
                break;
            case Status::Disconnecting:
                LOG_INFO("[VCoreService] Disconnecting");
                Disconnect();
                break;
            case Status::Disconnected:
            default:
                break;
            }
		}
	});
}

bool VCoreService::Connect()
{
    std::string device_id, device_ip, device_version;

    if (!FindDevice(device_id, device_ip, device_version))
    {
        return false;
    }

    if (!ConnectDevice(device_ip))
    {
        return false;
	}

	// If Login Succeed, this thread will mark m_status as Status::Connected
    std::thread tcp_receive_thread(&VCoreService::ReceiveMessages, this);

    if (!SendLoginRequest(device_ip, device_id))
    {
        m_tcp_socket.reset();
        return false;
    }

    int retry_times = 0;

	while (Status::Connected != m_status)
	{
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        retry_times++;

        // Retry timeout, login failed
        if (50 <= retry_times)
        {
            m_tcp_socket.reset();

            if (tcp_receive_thread.joinable())
                tcp_receive_thread.join();

	        return false;
        }
	}

    m_tcp_receive_thread = std::move(tcp_receive_thread);

    LOG_INFO("[VCoreService] Connected");
    return true;
}

void VCoreService::Disconnect()
{
    m_stop = true;

    m_download_manager.reset();

    if (m_keepalive_thread.joinable()) m_keepalive_thread.join();
    if (m_tcp_receive_thread.joinable()) m_tcp_receive_thread.join();

    m_tcp_socket.reset();

    m_status = Status::Disconnected;

    LOG_INFO("[VCoreService] Disconnected");
}

bool VCoreService::FindDevice(std::string& device_id, std::string& device_ip, std::string& firmware_version) const
{
    try {
        const UDPSocket udp_socket;
        const std::string broadcast_ip = "192.168.218.255";
        constexpr uint16_t port = 60006;

        const std::vector<char> data = {
	        1, 0x30, 0, 0, 0, 0, 1,
	        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0
        };

        // Send Broadcast
        const int bytes_sent = udp_socket.SendTo(broadcast_ip, port, data);
        LOG_INFO("[VCoreService] Broadcasting " << bytes_sent << " bytes to port " << port);

        // Receive Response
        std::vector<char> buffer(1024, 0);
        std::string remote_address;
        uint16_t remote_port = 0;
        const int bytes_received = udp_socket.ReceiveFrom(buffer, remote_address, remote_port, 1000);
        if (SOCKET_ERROR == bytes_received)
        {
            LOG_INFO("[VCoreService] Receiving Data Timeout");
			return false;
        }

        LOG_INFO("[VCoreService] Received " << bytes_received << " bytes from " << remote_address << ":" << remote_port);

        // Extract Contents after header
        if (std::cmp_greater_equal(HEADER_LENGTH, bytes_received))
        {
            LOG_ERROR("[VCoreService] Received Data Invalid");
            return false;
        }

        std::string contents(buffer.begin() + HEADER_LENGTH, buffer.begin() + bytes_received);
        LOG_INFO("[VCoreService] Received Contents: " << contents);

        // Parse JSON
        nlohmann::json jsonObj = nlohmann::json::parse(contents);
        device_id = jsonObj["strDevID"].get<std::string>();
        device_ip = jsonObj["strDevIP"].get<std::string>();
        firmware_version = jsonObj["strDevVersion"].get<std::string>();

        // Remove 'v'/'V' from firmware_version
        if (!firmware_version.empty() && 'v' == std::tolower(firmware_version[0]))
        {
            firmware_version = firmware_version.substr(1);
        }

        LOG_INFO("[VCoreService] Device Discovered, ip = " << remote_address << ", port = " << remote_port << ", firmware version = " << firmware_version);

        return true;
    }
    catch (const std::exception& e)
    {
        LOG_ERROR("[VCoreService] Exception Caught, reason: " << e.what());
        return false;
    }
    catch (...)
    {
        LOG_ERROR("[VCoreService] Unknown Exception Caught");
        return false;
    }
}

bool VCoreService::ConnectDevice(const std::string& ip)
{
    constexpr uint16_t port = 60007;
    std::unique_ptr<TCPSocket> tcp_socket;

    try {
        tcp_socket = std::make_unique<TCPSocket>(ip, port);
	}
	catch (const std::exception& e)
	{
		LOG_ERROR("[VCoreService] Exception Caught, reason: " << e.what());
		return false;
	}
	catch (...)
	{
		LOG_ERROR("[VCoreService] Unknown Exception Caught");
		return false;
	}

    m_tcp_socket = std::move(tcp_socket);

    LOG_INFO("[VCoreService] Connected to " << ip << ":" << port);
    return true;
}

bool VCoreService::SendLoginRequest(const std::string& ip, const std::string& device_id)
{
    std::vector<uint8_t> buffer = { // size = 80
        1, 60, 61, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0,
        72, 76, 68, 95, 51, 55, 53, 49, 68, 53, 48, 0,
        1, 72, 76, 68, 95, 51, 55, 53, 49, 68, 53, 48,
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0
    };

    // Insert device_id
    std::copy_n(device_id.begin(), (std::min)(device_id.size(), static_cast<size_t>(12)), buffer.begin() + HEADER_LENGTH);

    if (!m_tcp_socket || 0 >= m_tcp_socket->Send(buffer))
    {
        LOG_ERROR("[VCoreService] SendLoginRequest Failed");
		return false;
    }

    return true;
}

void VCoreService::SyncLocalTime()
{
    std::vector<uint8_t> buffer(27, 0);
    buffer[0] = 1;
    buffer[1] = 64;
    buffer[2] = 8;
    buffer[6] = 1;
    buffer[15] = 1;

    const auto now = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
    const auto epoch_ms = static_cast<uint64_t>(now);

    for (int i = 0; i < 8; ++i)
    {
        buffer[19 + i] = (epoch_ms >> (i * 8)) & 0xFF;
    }

    if (!m_tcp_socket || 0 >= m_tcp_socket->Send(buffer))
    {
        LOG_ERROR("[VCoreService] SyncLocalTime Failed, closing connection");
	    m_stop = true;
    }
}

void VCoreService::StartKeepaliveThread()
{
    m_keepalive_thread = std::thread([this]()
    {
        m_last_received_keepalive_time = 0;

        while (Status::Running == m_status)
        {
            if (!m_tcp_socket || !m_tcp_socket->CheckAlive())
            {
                LOG_ERROR("[VCoreService] TCP Socket Dead, closing connection");
                m_stop = true;
                break;
            }

            const auto now = std::chrono::duration_cast<std::chrono::seconds>(
                std::chrono::system_clock::now().time_since_epoch()).count();
            if (m_last_received_keepalive_time > 0 && now - m_last_received_keepalive_time > 10)
            {
                LOG_INFO("[VCoreService] Keepalive Timeout, closing connection");
				m_stop = true;
                break;
            }

			// Send Keepalive Message
            std::vector<uint8_t> buffer(19, 0);
            buffer[0] = 1;
            buffer[1] = 63;

            if (!m_tcp_socket || 0 >= m_tcp_socket->Send(buffer))
            {
                LOG_ERROR("[VCoreService] Keepalive Send Failed, closing connection");
                m_stop = true;
                break;
            }

            // Check keepalive every 3 seconds
            std::this_thread::sleep_for(std::chrono::seconds(3));
        }
    });
}

void VCoreService::EnterPicTransferMode()
{
    const std::vector<uint8_t> buffer = {
        1, 104, 1, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 1
    };

    if (!m_tcp_socket || 0 >= m_tcp_socket->Send(buffer))
    {
        LOG_ERROR("[VCoreService] EnterPicTransferMode Failed, closing connection");
        m_stop = true;
    }
}

void VCoreService::ReceiveMessages()
{
    std::vector<uint8_t> buffer(1024, 0);
    int destination_index = 0;
    int message_length = 0;

    while (Status::Disconnecting != m_status)
    {
        if (!m_tcp_socket)
        {
            LOG_ERROR("[VCoreService] TCP Socket Dead, closing connection");
            m_stop = true;
            break;
        }

        std::vector<uint8_t> temp_buffer(1024);
        const int bytes_received = m_tcp_socket->Receive(temp_buffer);
        if (0 >= bytes_received)
        {
            if (WSAEWOULDBLOCK == WSAGetLastError()) // No data available in non-blocking mode
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(50));
                continue;
            }

            LOG_INFO("[VCoreService] Connection closed by remote");
            m_stop = true;
            break;
        }

        std::copy_n(temp_buffer.begin(), bytes_received, buffer.begin() + destination_index);
        destination_index += bytes_received;

        while (destination_index > HEADER_LENGTH)
        {
	        message_length = (buffer[2] | (buffer[3] << 8) | (buffer[4] << 16) | (buffer[5] << 24)) + HEADER_LENGTH;
	        if (destination_index >= message_length)
	        {
		        std::vector<uint8_t> message(buffer.begin(), buffer.begin() + message_length);
		        int notify_value = 0;
		        switch (message[1])
		        {
		        case 60: // Login response
			        if (message[2] > 0)
			        {
				        uint8_t status = message[19];
				        LOG_INFO("[VCoreService] Received login response, status = " << static_cast<int>(status));
				        if (status == 0)
				        {
                            if (Status::Connecting == m_status)
                            {
	                            m_status = Status::Connected;
                                LOG_INFO("[VCoreService] Device connected successfully");
                            }
				        }
				        else
				        {
					        switch (status)
					        {
					        case 1:
						        LOG_ERROR("[VCoreService] Login failed");
						        break;
					        case 2:
						        LOG_ERROR("[VCoreService] PC connection limit exceeded");
						        break;
					        case 3:
						        LOG_ERROR("[VCoreService] Device is recording, cannot transfer images, login failed");
						        break;
					        }
				        }
			        }
			        break;
		        case 63: // Keepalive
			        m_last_received_keepalive_time = std::chrono::duration_cast<std::chrono::seconds>(
				        std::chrono::system_clock::now().time_since_epoch()).count();
			        LOG_INFO("[VCoreService] Received Keepalive Message, time = " << m_last_received_keepalive_time);
			        break;
		        case 96: // Notification
			        notify_value = (message[19] | (message[20] << 8) | (message[21] << 16) | (message[22] << 24));
			        LOG_INFO("[VCoreService] Received notification, value = " << notify_value);
			        if (notify_value == 16)
			        {
				        uint8_t count = message[23];
				        std::string contents(message.begin() + 24, message.begin() + 24 + count);
				        LOG_INFO("[VCoreService] Received image URL: " << contents);
				        m_download_manager->CreateTask(contents);
			        }
			        if (notify_value == 101 && message[23] == 1)
			        {
				        uint8_t status = message[24];
				        std::string text;
				        switch (status)
				        {
				        case 0: text = "Camera not connected";
					        break;
				        case 1: text = "Camera connecting";
					        break;
				        case 2:
					        text = "Camera connected successfully";
					        EnterPicTransferMode();
					        break;
				        case 3: text = "Camera connection failed";
					        break;
				        case 4: text = "Camera disconnected";
					        break;
				        case 5: text = "Camera connection error";
					        break;
				        }
				        LOG_INFO("[VCoreService] Camera notification: " << text);
			        }
			        if (notify_value == 102 && message[23] == 1)
			        {
				        uint8_t status = message[24];
				        std::string text;
				        switch (status)
				        {
				        case 0: text = "Camera control mode";
					        break;
				        case 1: text = "Image transfer mode";
					        break;
				        case 2: text = "Exiting image mode";
					        break;
				        }
				        LOG_INFO("[VCoreService] Image transfer mode notification: " << text);
			        }
			        if (notify_value == 105 && message[23] == 1)
			        {
				        uint8_t status = message[24];
				        std::string text;
				        switch (status)
				        {
				        case 0: text = "Device has no SD, cannot capture";
					        break;
				        case 1: text = "Device SD full, cannot capture";
					        break;
				        case 2: text = "Device SD error, cannot capture";
					        break;
				        case 3: text = "Device memory insufficient, cannot capture";
					        break;
				        case 4: text = "Burst capture exceeds device limit";
					        break;
				        case 5: text = "Image transfer device busy";
					        break;
				        case 6: text = "Camera busy";
					        break;
				        case 7: text = "Mode switch failed";
					        break;
				        case 8: text = "Camera needs to switch to recording mode";
					        break;
				        }
				        LOG_ERROR("[VCoreService] Camera error notification: " << text);
			        }
			        break;
		        case 104: // Image transfer mode response
			        LOG_INFO("[VCoreService] Received image transfer mode response");
			        break;
		        default:
			        break;
		        }

		        int remaining = destination_index - message_length;
		        if (remaining > 0)
		        {
			        std::vector<uint8_t> temp(1024, 0);
			        std::copy(buffer.begin() + message_length, buffer.begin() + destination_index, temp.begin());
			        buffer = temp;
		        }
		        else
		        {
			        buffer.assign(1024, 0);
		        }
		        destination_index = remaining;
	        }
	        else
	        {
		        break;
	        }
        }
    }
}
