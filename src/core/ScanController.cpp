#include "ScanController.h"

#include "CounterCalculator.h"
#include "IPinger.h"
#include "InterfaceWalk.h"
#include "Logger.h"
#include "SnmpClient.h"

#include <QHostInfo>
#include <QTimer>

namespace NetworkScanner::Core
{
	namespace
	{
		const Net::Oid SysUpTime{1, 3, 6, 1, 2, 1, 1, 3, 0};
		const Net::Oid SysName{1, 3, 6, 1, 2, 1, 1, 5, 0};

		constexpr int IntervalMs = 10'000;

		struct AddressRange
		{
			quint32 first;
			quint32 last;
		};

		std::expected<AddressRange, RequestError> parseSubnet(const QString& subnet)
		{
			const auto [network, prefix] = QHostAddress::parseSubnet(subnet);
			if (network.protocol() != QAbstractSocket::IPv4Protocol || prefix < 16 || prefix > 30)
				return std::unexpected(RequestError::InvalidSubnet);

			const quint32 mask = ~static_cast<quint32>(0) << (32 - prefix);
			const quint32 base = network.toIPv4Address() & mask;
			return AddressRange{base + 1, (base | ~mask) - 1};
		}
	}

	ScanController::ScanController(const QString& logFile, QObject* parent)
		: QObject(parent)
		, m_logFile(logFile)
	{
	}

	ScanController::~ScanController() = default;

	void ScanController::init()
	{
		m_log = std::make_unique<Logger>(m_logFile);
		if (!m_log->isOpen())
			emit errorOccurred(tr("Cannot write the log file %1").arg(m_logFile));

		m_tracker = new RequestTracker(this);
		m_pinger = Net::IPinger::create(this);
		m_snmp = new Net::SnmpClient(this);
		m_pollTimer = new QTimer(this);
		m_refreshTimer = new QTimer(this);
		m_clock.start();

		connect(m_pinger, &Net::IPinger::replyReceived, this, [this](quint16 id, int ms) { m_tracker->complete(id, ms); });
		connect(m_snmp, &Net::SnmpClient::responseReceived, this, [this](quint16 id, const RequestResult& result) {
			m_tracker->complete(id, result);
		});
		connect(m_snmp, &Net::SnmpClient::invalidResponse, this, [this](const QHostAddress& sender, const QString& reason) {
			const QString client = Logger::clientLabel(sender.toString(), m_devices.value(sender).name);
			m_log->write(client, "snmp answer", "INVALID: " + reason);
		});
		connect(m_pollTimer, &QTimer::timeout, this, &ScanController::pollAll);
		connect(m_refreshTimer, &QTimer::timeout, this, &ScanController::refresh);
	}

	void ScanController::startScan(const QString& subnet)
	{
		const auto range = parseSubnet(subnet);
		m_log->write(subnet, "scan", range);

		m_tracker->clear();
		m_devices.clear();
		m_polling.clear();
		m_openPings = 0;
		m_firstIp = 0;    // nothing to refresh
		if (!range)
		{
			emit errorOccurred(tr("Invalid subnet: %1").arg(subnet));
			return;
		}

		m_firstIp = range->first;
		m_lastIp = range->last;

		for (quint32 ip = m_firstIp; ip <= m_lastIp; ip++)
			ping(QHostAddress(ip));

		m_pollTimer->start(IntervalMs);
	}

	void ScanController::setAutoRefresh(bool on)
	{
		if (!on)
		{
			m_refreshTimer->stop();
			return;
		}
		m_refreshTimer->start(IntervalMs);
		refresh();
	}

	void ScanController::refresh()
	{
		if (m_firstIp == 0 || m_openPings > 0)
			return;    // nothing scanned yet, or the last round is still running

		const auto known = m_devices.keys();
		for (const QHostAddress& address : known)
			ping(address);
		// Unused addresses stay silent every time: do not fill the log with them.
		for (quint32 ip = m_firstIp; ip <= m_lastIp; ip++)
		{
			if (const QHostAddress address(ip); !m_devices.contains(address))
				ping(address, false);
		}
	}

	void ScanController::request(const QHostAddress& client,
								 const QString& command,
								 RequestTracker::SendFn send,
								 RequestTracker::DoneFn done,
								 bool logTimeout)
	{
		m_tracker->submit(std::move(send),
						  [this, client, command, logTimeout, done = std::move(done)](const RequestResult& result) {
							  if (result || logTimeout || result.error() != RequestError::Timeout)
							  {
								  const QString name = m_devices.value(client).name;
								  m_log->write(Logger::clientLabel(client.toString(), name), command, result);
							  }
							  done(result);
						  });
	}

	void ScanController::ping(const QHostAddress& address, bool logTimeout)
	{
		m_openPings++;
		request(
			address,
			"ping",
			[this, address](quint16 id) { return m_pinger->send(address, id); },
			[this, address](const RequestResult& result) {
				m_openPings--;
				if (!result)
				{
					if (result.error() == RequestError::NoPermission)
						emit errorOccurred(tr("No permission to open an ICMP socket"));
					setOffline(address);
					return;
				}
				DeviceInfo& device = m_devices[address];
				const bool cameOnline = !device.online;
				device.address = address;
				device.online = true;
				device.latencyMs = result->toInt();
				emit deviceUpdated(device);
				if (!cameOnline)
					return;    // the poll timer already reads it
				lookUpName(address);
				pollSystem(address);
			},
			logTimeout);
	}

	void ScanController::setOffline(const QHostAddress& address)
	{
		const auto device = m_devices.find(address);
		if (device == m_devices.end() || !device->online)
			return;
		device->online = false;
		device->uptimeTicks = 0;
		device->hasTraffic = false;
		device->interfaces.clear();
		emit deviceUpdated(*device);
	}

	// Asks DNS, for devices without SNMP. A name from SNMP has priority.
	void ScanController::lookUpName(const QHostAddress& address)
	{
		QHostInfo::lookupHost(address.toString(), this, [this, address](const QHostInfo& info) {
			const auto device = m_devices.find(address);
			if (device == m_devices.end() || !device->name.isEmpty() || info.error() != QHostInfo::NoError ||
				info.hostName() == address.toString())    // no name found
				return;
			device->name = info.hostName();
			emit deviceUpdated(*device);
		});
	}

	void ScanController::pollSystem(const QHostAddress& address)
	{
		if (m_polling.contains(address))
			return;    // the previous poll is still open
		m_polling.insert(address);

		request(
			address,
			"snmp get system",
			[this, address](quint16 id) { return m_snmp->get(address, id, {SysName, SysUpTime}); },
			[this, address](const RequestResult& result) {
				if (!result)
				{    // no SNMP: ping data only
					m_polling.remove(address);
					return;
				}
				DeviceInfo& device = m_devices[address];
				const auto values = result->value<QVector<Net::VarBind>>();
				for (const Net::VarBind& v : values)
				{
					if (v.oid == SysName)
					{
						if (const QString name = v.value.toString(); !name.isEmpty())
							device.name = name;
					}
					else if (v.oid == SysUpTime)
					{
						const quint32 uptime = v.value.toUInt();
						if (CounterCalculator::deviceRestarted(device.uptimeTicks, uptime))
						{
							device.interfaces.clear();    // counters began again at 0
							device.hasTraffic = false;
						}
						device.uptimeTicks = uptime;
					}
				}
				emit deviceUpdated(device);
				pollInterfaces(address, std::make_shared<InterfaceWalk>());
			});
	}

	void ScanController::pollInterfaces(const QHostAddress& address, const std::shared_ptr<InterfaceWalk>& walk)
	{
		request(
			address,
			"snmp getbulk interfaces",
			[this, address, walk](quint16 id) {
				return m_snmp->getBulk(address, id, walk->request(), InterfaceWalk::RowsPerRequest);
			},
			[this, address, walk](const RequestResult& result) {
				if (result)
				{
					walk->addResponse(result->value<QVector<Net::VarBind>>(), m_clock.elapsed());
					if (!walk->finished())
					{
						pollInterfaces(address, walk);    // next block of rows
						return;
					}
					updateInterfaces(address, walk->interfaces());
				}
				m_polling.remove(address);
			});
	}

	void ScanController::updateInterfaces(const QHostAddress& address, QVector<InterfaceInfo> interfaces)
	{
		DeviceInfo& device = m_devices[address];
		QHash<int, InterfaceInfo> previous;
		for (const InterfaceInfo& i : std::as_const(device.interfaces))
			previous.insert(i.index, i);

		device.hasTraffic = false;
		for (InterfaceInfo& now : interfaces)
		{
			const auto before = previous.constFind(now.index);
			if (before == previous.constEnd())
				continue;
			const double seconds = (now.readAtMs - before->readAtMs) / 1000.0;
			now.inBps = CounterCalculator::bitsPerSecond(before->inOctets, now.inOctets, seconds);
			now.outBps = CounterCalculator::bitsPerSecond(before->outOctets, now.outOctets, seconds);
			device.hasTraffic = true;
		}
		device.interfaces = interfaces;
		emit deviceUpdated(device);
	}

	void ScanController::pollAll()
	{
		const auto addresses = m_devices.keys();
		for (const QHostAddress& address : addresses)
		{
			if (m_devices.value(address).online)
				pollSystem(address);
		}
	}
}
