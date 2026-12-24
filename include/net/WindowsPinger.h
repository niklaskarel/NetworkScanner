#pragma once
#include "IPinger.h"

namespace NetworkScanner::Net
{
	// Ping with the Windows function IcmpSendEcho2.
	class WindowsPinger : public IPinger
	{
		Q_OBJECT
	public:
		explicit WindowsPinger(QObject* parent = nullptr);
		~WindowsPinger() override;
		Core::SendResult send(const QHostAddress& address, quint16 id) override;

	private:
		void* m_icmp = nullptr;    // HANDLE
	};
}
