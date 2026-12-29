// SPDX-License-Identifier: GPL-3.0-or-later
// Small non-blocking UDP socket for Windows, Linux and macOS.
#pragma once
#include <cstdint>
#include <cstring>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#pragma comment(lib, "ws2_32.lib")
#else
#include <arpa/inet.h>
#include <cerrno>
#include <fcntl.h>
#include <netdb.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

class Udp
{
public:
	~Udp()
	{
		if (!m_open) return;
#ifdef _WIN32
		closesocket(m_socket);
#else
		close(m_socket);
#endif
	}
	bool open(uint16_t port)
	{
#ifdef _WIN32
		WSADATA data; if (WSAStartup(MAKEWORD(2, 2), &data)) return false;
		m_socket = socket(AF_INET, SOCK_DGRAM, 0); if (m_socket == INVALID_SOCKET) return false;
		u_long on = 1; ioctlsocket(m_socket, FIONBIO, &on);
		// Otherwise one player's closed port makes later reads fail with "connection reset".
		BOOL off = FALSE; DWORD got; WSAIoctl(m_socket, _WSAIOW(IOC_VENDOR, 12), &off, sizeof off, nullptr, 0, &got, nullptr, nullptr);
#else
		m_socket = socket(AF_INET, SOCK_DGRAM, 0); if (m_socket < 0) return false;
		fcntl(m_socket, F_SETFL, fcntl(m_socket, F_GETFL) | O_NONBLOCK);
#endif
		m_open = true;
		const int room = 1 << 20; // parts of a map arrive in bursts
		setsockopt(m_socket, SOL_SOCKET, SO_RCVBUF, (const char *)&room, sizeof room);
		sockaddr_in a{}; a.sin_family = AF_INET; a.sin_port = htons(port); a.sin_addr.s_addr = htonl(INADDR_ANY);
		return bind(m_socket, (sockaddr *)&a, sizeof a) == 0;
	}
	void send(const sockaddr_in &to, const uint8_t *data, size_t size) { sendto(m_socket, (const char *)data, (int)size, 0, (const sockaddr *)&to, sizeof to); }
	// -1: nothing is there. 0: something that is not worth reading, but more may follow.
	int receive(sockaddr_in &from, uint8_t *data, size_t size)
	{
		socklen_t n = sizeof from;
		const int got = (int)recvfrom(m_socket, (char *)data, (int)size, 0, (sockaddr *)&from, &n);
		if (got >= 0) return n == sizeof from ? got : 0;
#ifdef _WIN32
		return WSAGetLastError() == WSAEMSGSIZE ? 0 : -1;
#else
		return errno == EINTR ? 0 : -1;
#endif
	}
	void wait(int ms)
	{
		fd_set set; FD_ZERO(&set); FD_SET(m_socket, &set); timeval t{ms / 1000, (ms % 1000) * 1000};
		select((int)m_socket + 1, &set, nullptr, nullptr, &t);
	}
	static bool resolve(const char *host, const char *port, sockaddr_in &out)
	{
		addrinfo hint{}, *list = nullptr; hint.ai_family = AF_INET; hint.ai_socktype = SOCK_DGRAM;
		if (getaddrinfo(host, port, &hint, &list) || !list) return false;
		memcpy(&out, list->ai_addr, sizeof out); freeaddrinfo(list); return true;
	}

private:
#ifdef _WIN32
	SOCKET m_socket = INVALID_SOCKET;
#else
	int m_socket = -1;
#endif
	bool m_open = false;
};
