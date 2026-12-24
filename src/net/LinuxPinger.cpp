#include "LinuxPinger.h"

#include <QSocketNotifier>

#include <arpa/inet.h>
#include <netinet/in.h>
#include <netinet/ip_icmp.h>
#include <sys/socket.h>
#include <unistd.h>

namespace NetworkScanner::Net
{
	IPinger* IPinger::create(QObject* parent)
	{
		return new LinuxPinger(parent);
	}

	LinuxPinger::LinuxPinger(QObject* parent)
		: IPinger(parent)
	{
		// Requires net.ipv4.ping_group_range to include the user's group.
		m_socket = ::socket(AF_INET, SOCK_DGRAM | SOCK_NONBLOCK, IPPROTO_ICMP);
		if (m_socket < 0)
			return;    // reported in send()
		auto* notifier = new QSocketNotifier(m_socket, QSocketNotifier::Read, this);
		connect(notifier, &QSocketNotifier::activated, this, &LinuxPinger::readReplies);
	}

	LinuxPinger::~LinuxPinger()
	{
		if (m_socket >= 0)
			::close(m_socket);
	}

	Core::SendResult LinuxPinger::send(const QHostAddress& address, quint16 id)
	{
		if (m_socket < 0)
			return std::unexpected(Core::RequestError::NoPermission);

		icmphdr packet{};
		packet.type = ICMP_ECHO;
		packet.un.echo.sequence = htons(id);

		sockaddr_in target{};
		target.sin_family = AF_INET;
		target.sin_addr.s_addr = htonl(address.toIPv4Address());

		m_sent[id].start();
		const auto sent = ::sendto(m_socket, &packet, sizeof(packet), 0, reinterpret_cast<sockaddr*>(&target), sizeof(target));
		if (sent < 0)
			return std::unexpected(Core::RequestError::NotSent);
		return {};
	}

	void LinuxPinger::readReplies()
	{
		icmphdr reply{};
		while (::recv(m_socket, &reply, sizeof(reply), 0) >= static_cast<ssize_t>(sizeof(reply)))
		{
			const quint16 id = ntohs(reply.un.echo.sequence);
			if (reply.type == ICMP_ECHOREPLY && m_sent.contains(id))
				emit replyReceived(id, static_cast<int>(m_sent.take(id).elapsed()));
		}
	}
}
