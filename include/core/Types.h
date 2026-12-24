#pragma once
#include <QHostAddress>
#include <QMetaType>
#include <QString>
#include <QVector>

namespace NetworkScanner::Core
{
	// One network interface of a device, with its traffic.
	struct InterfaceInfo
	{
		int index = 0;
		QString name;
		bool up = false;
		quint32 inOctets = 0;
		quint32 outOctets = 0;
		qint64 readAtMs = 0;    // when the counters were read
		double inBps = 0.0;
		double outBps = 0.0;
	};

	// Everything known about one device; one row in the table.
	struct DeviceInfo
	{
		QHostAddress address;
		bool online = false;
		int latencyMs = -1;
		QString name;
		quint32 uptimeTicks = 0;    // 1/100 s, 0 = unknown
		bool hasTraffic = false;    // true after two counter readings
		QVector<InterfaceInfo> interfaces;
	};
}

Q_DECLARE_METATYPE(NetworkScanner::Core::DeviceInfo)
