#include "SnmpClient.h"

#include <QNetworkDatagram>

namespace NetworkScanner::Net
{
	SnmpClient::SnmpClient(QObject* parent)
		: QObject(parent)
		, m_socket(this)
	{
		m_socket.bind(QHostAddress(QHostAddress::AnyIPv4), 0);
		m_socket.setSocketOption(QAbstractSocket::ReceiveBufferSizeSocketOption, ReceiveBufferBytes);
		connect(&m_socket, &QUdpSocket::readyRead, this, &SnmpClient::readDatagrams);
	}

	Core::SendResult SnmpClient::get(const QHostAddress& address, quint16 id, const QVector<Oid>& oids)
	{
		return send(address, id, SnmpCodec::encodeGet(m_community, id, oids));
	}

	Core::SendResult SnmpClient::getBulk(const QHostAddress& address, quint16 id, const QVector<Oid>& oids, int maxRepetitions)
	{
		return send(address, id, SnmpCodec::encodeGetBulk(m_community, id, oids, maxRepetitions));
	}

	Core::SendResult SnmpClient::send(const QHostAddress& address, quint16 id, const QByteArray& request)
	{
		m_targets.insert(id, address);
		if (m_socket.writeDatagram(request, address, SnmpPort) < 0)
			return std::unexpected(Core::RequestError::NotSent);
		return {};
	}

	void SnmpClient::readDatagrams()
	{
		do
		{
			// Read at least once and with a fixed size: otherwise Qt may not report new data
			// after a device has refused a request (Windows).
			const QNetworkDatagram datagram = m_socket.receiveDatagram(MaxDatagramBytes);
			if (!datagram.isValid())
				continue;    // a refusal, not an answer
			const auto response = SnmpCodec::decode(datagram.data());
			if (!response)
			{
				emit invalidResponse(datagram.senderAddress(), response.error());
				continue;
			}
			const quint16 id = static_cast<quint16>(response->requestId);
			const auto target = m_targets.constFind(id);
			if (response->requestId != id || target == m_targets.constEnd() || *target != datagram.senderAddress())
				continue;    // not an answer to our request
			m_targets.erase(target);
			if (response->errorStatus == 0)
				emit responseReceived(id, QVariant::fromValue(response->values));
			else
				emit responseReceived(id, std::unexpected(Core::RequestError::DeviceError));
		} while (m_socket.hasPendingDatagrams());
	}
}
