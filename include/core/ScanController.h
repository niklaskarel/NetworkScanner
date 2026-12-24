#pragma once
#include "RequestTracker.h"
#include "Types.h"

#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QSet>

#include <memory>

class QTimer;

namespace NetworkScanner::Net
{
	class IPinger;
	class SnmpClient;
}

namespace NetworkScanner::Core
{
	class InterfaceWalk;
	class Logger;

	// Runs the scan and the monitoring, in the network thread.
	class ScanController : public QObject
	{
		Q_OBJECT
	public:
		explicit ScanController(const QString& logFile, QObject* parent = nullptr);
		~ScanController() override;

	public slots:
		void init();    // runs in the network thread
		void startScan(const QString& subnet);
		void setAutoRefresh(bool on);    // pings the scanned network again every 10 s

	signals:
		void deviceUpdated(const DeviceInfo& device);
		void errorOccurred(const QString& message);

	private:
		// Submits a request and logs its result.
		void request(const QHostAddress& client,
					 const QString& command,
					 RequestTracker::SendFn send,
					 RequestTracker::DoneFn done,
					 bool logTimeout = true);
		void ping(const QHostAddress& address, bool logTimeout = true);
		void refresh();
		void setOffline(const QHostAddress& address);
		void lookUpName(const QHostAddress& address);
		void pollSystem(const QHostAddress& address);
		void pollInterfaces(const QHostAddress& address, const std::shared_ptr<InterfaceWalk>& walk);
		void updateInterfaces(const QHostAddress& address, QVector<InterfaceInfo> interfaces);
		void pollAll();

		QString m_logFile;
		std::unique_ptr<Logger> m_log;
		RequestTracker* m_tracker = nullptr;
		Net::IPinger* m_pinger = nullptr;
		Net::SnmpClient* m_snmp = nullptr;
		QTimer* m_pollTimer = nullptr;       // uptime and traffic
		QTimer* m_refreshTimer = nullptr;    // pings, if auto refresh is on
		QElapsedTimer m_clock;
		quint32 m_firstIp = 0;    // scanned range, 0 = no scan yet
		quint32 m_lastIp = 0;
		int m_openPings = 0;
		QHash<QHostAddress, DeviceInfo> m_devices;
		QSet<QHostAddress> m_polling;    // devices with an open SNMP poll
	};
}
