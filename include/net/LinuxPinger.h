#pragma once
#include "IPinger.h"

#include <QElapsedTimer>
#include <QHash>

namespace NetworkScanner::Net
{
	// Ping with an ICMP socket.
	class LinuxPinger : public IPinger
	{
		Q_OBJECT
	public:
		explicit LinuxPinger(QObject* parent = nullptr);
		~LinuxPinger() override;
		Core::SendResult send(const QHostAddress& address, quint16 id) override;

	private:
		void readReplies();

		int m_socket = -1;
		QHash<quint16, QElapsedTimer> m_sent;
	};
}
