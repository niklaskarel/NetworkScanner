#pragma once
#include "RequestResult.h"

#include <QHostAddress>
#include <QObject>

namespace NetworkScanner::Net
{
	// Common interface for ping, because Windows and Linux need different system calls.
	class IPinger : public QObject
	{
		Q_OBJECT
	public:
		using QObject::QObject;
		virtual Core::SendResult send(const QHostAddress& address, quint16 id) = 0;

		// Defined in WindowsPinger.cpp or LinuxPinger.cpp
		static IPinger* create(QObject* parent);

	signals:
		void replyReceived(quint16 id, int latencyMs);
	};
}
