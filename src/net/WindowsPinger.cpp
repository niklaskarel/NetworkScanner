// clang-format off: Windows needs this order
#include <winsock2.h>
#include <iphlpapi.h>
#include <icmpapi.h>
// clang-format on

#include "WindowsPinger.h"

#include <QWinEventNotifier>
#include <QtEndian>

#include <array>
#include <memory>

namespace NetworkScanner::Net
{
	IPinger* IPinger::create(QObject* parent)
	{
		return new WindowsPinger(parent);
	}

	WindowsPinger::WindowsPinger(QObject* parent)
		: IPinger(parent)
		, m_icmp(IcmpCreateFile())
	{
	}

	WindowsPinger::~WindowsPinger()
	{
		// TODO: wait for or cancel open requests before their buffers are freed.
		if (m_icmp != INVALID_HANDLE_VALUE)
			IcmpCloseHandle(m_icmp);
	}

	Core::SendResult WindowsPinger::send(const QHostAddress& address, quint16 id)
	{
		using Buffer = std::array<char, 256>;
		auto buffer = std::make_shared<Buffer>();    // must live until the reply
		HANDLE event = CreateEventW(nullptr, FALSE, FALSE, nullptr);
		auto* notifier = new QWinEventNotifier(event, this);

		connect(notifier, &QWinEventNotifier::activated, this, [this, id, buffer, event, notifier] {
			if (IcmpParseReplies(buffer->data(), static_cast<DWORD>(buffer->size())) > 0)
			{
				const auto* reply = reinterpret_cast<const ICMP_ECHO_REPLY*>(buffer->data());
				if (reply->Status == IP_SUCCESS)
					emit replyReceived(id, static_cast<int>(reply->RoundTripTime));
			}
			notifier->setEnabled(false);
			notifier->deleteLater();
			CloseHandle(event);
		});

		char payload[] = "scan";
		const IPAddr target = qToBigEndian(address.toIPv4Address());
		const DWORD replies = IcmpSendEcho2(m_icmp,
											event,
											nullptr,
											nullptr,
											target,
											payload,
											sizeof(payload),
											nullptr,
											buffer->data(),
											static_cast<DWORD>(buffer->size()),
											1000);
		if (replies == 0 && GetLastError() != ERROR_IO_PENDING)
		{
			delete notifier;
			CloseHandle(event);
			return std::unexpected(Core::RequestError::NotSent);
		}
		return {};
	}
}
