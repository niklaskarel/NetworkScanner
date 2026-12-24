#pragma once
#include "RequestResult.h"
#include "SnmpCodec.h"

#include <QHash>
#include <QHostAddress>
#include <QObject>
#include <QUdpSocket>

namespace NetworkScanner::Net
{
	// Sends SNMP requests over UDP and receives the answers.
	class SnmpClient : public QObject
	{
		Q_OBJECT
	public:
		explicit SnmpClient(QObject* parent = nullptr);

		void setCommunity(const QByteArray& community)
		{
			m_community = community;
		}

		Core::SendResult get(const QHostAddress& address, quint16 id, const QVector<Oid>& oids);
		Core::SendResult getBulk(const QHostAddress& address, quint16 id, const QVector<Oid>& oids, int maxRepetitions);

	signals:
		// result holds a QVector<VarBind>, or DeviceError
		void responseReceived(quint16 id, const Core::RequestResult& result);
		void invalidResponse(const QHostAddress& sender, const QString& reason);

	private:
		Core::SendResult send(const QHostAddress& address, quint16 id, const QByteArray& request);
		void readDatagrams();

		static constexpr quint16 SnmpPort = 161;
		// Holds the replies to all open requests, so that none is dropped while we are busy
		static constexpr int ReceiveBufferBytes = 1024 * 1024;
		static constexpr qint64 MaxDatagramBytes = 65535;    // largest possible UDP packet
		QUdpSocket m_socket;
		QByteArray m_community = "public";
		QHash<quint16, QHostAddress> m_targets;    // request id -> asked device
	};
}
