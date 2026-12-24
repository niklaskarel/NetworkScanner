#pragma once
#include <QByteArray>
#include <QMetaType>
#include <QString>
#include <QVariant>
#include <QVector>

#include <expected>

namespace NetworkScanner::Net
{
	// Object identifier: the address of one value in a device,
	// for example 1.3.6.1.2.1.1.5.0 for its name
	using Oid = QVector<quint32>;

	// "Variable binding": an OID with its value
	struct VarBind
	{
		Oid oid;
		QVariant value;
	};

	// One complete answer of a device
	struct SnmpResponse
	{
		qint32 requestId = 0;
		int errorStatus = 0;
		QVector<VarBind> values;
	};

	// Translates between C++ values and SNMP bytes. No network access.
	namespace SnmpCodec
	{
		// Request: "give me these values"
		QByteArray encodeGet(const QByteArray& community, qint32 requestId, const QVector<Oid>& oids);
		// Request: "give me the next maxRepetitions rows after each of these OIDs"
		QByteArray encodeGetBulk(const QByteArray& community, qint32 requestId, const QVector<Oid>& oids, int maxRepetitions);
		// The answer, or a message that says why the bytes are not valid
		std::expected<SnmpResponse, QString> decode(const QByteArray& datagram);
	}
}

Q_DECLARE_METATYPE(NetworkScanner::Net::VarBind)
