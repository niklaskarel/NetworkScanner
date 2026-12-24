#include "DeviceTableModel.h"

#include <QColor>
#include <QTime>

namespace NetworkScanner::Ui
{
	namespace
	{
		// SNMP reports the uptime in 1/100 seconds
		QString uptimeText(quint32 ticks)
		{
			constexpr quint32 SecondsPerDay = 24 * 60 * 60;
			const quint32 seconds = ticks / 100;
			const quint32 days = seconds / SecondsPerDay;
			const QString time = QTime(0, 0).addSecs(static_cast<int>(seconds % SecondsPerDay)).toString("HH:mm:ss");
			return days > 0 ? QString("%1 d %2").arg(days).arg(time) : time;
		}
	}

	int DeviceTableModel::rowCount(const QModelIndex& parent) const
	{
		return parent.isValid() ? 0 : static_cast<int>(m_devices.size());
	}

	int DeviceTableModel::columnCount(const QModelIndex& parent) const
	{
		return parent.isValid() ? 0 : ColumnCount;
	}

	QVariant DeviceTableModel::data(const QModelIndex& index, int role) const
	{
		if (!index.isValid())
			return {};
		const Core::DeviceInfo& device = m_devices.at(index.row());

		if (role == Qt::ForegroundRole && index.column() == Address)
			return QColor(device.online ? Qt::darkGreen : Qt::red);
		if (role != Qt::DisplayRole && role != SortRole)
			return {};

		double in = 0.0, out = 0.0;
		for (const Core::InterfaceInfo& i : device.interfaces)
		{
			in += i.inBps;
			out += i.outBps;
		}
		if (role == SortRole)
		{
			switch (index.column())
			{
			case Address:
				return device.address.toIPv4Address();
			case Latency:
				return device.online ? device.latencyMs : -1;
			case Name:
				return device.name;
			case Uptime:
				return device.uptimeTicks;
			case TrafficIn:
				return device.hasTraffic ? in : -1.0;
			case TrafficOut:
				return device.hasTraffic ? out : -1.0;
			}
			return {};
		}

		switch (index.column())
		{
		case Address:
			return device.address.toString();
		case Latency:
			return device.online ? tr("%1 ms").arg(device.latencyMs) : QString("-");
		case Name:
			return device.name;
		case Uptime:
			return device.uptimeTicks > 0 ? uptimeText(device.uptimeTicks) : QString("-");
		case TrafficIn:
			return device.hasTraffic ? tr("%1 Mbit/s").arg(in / 1e6, 0, 'f', 2) : QString("-");
		case TrafficOut:
			return device.hasTraffic ? tr("%1 Mbit/s").arg(out / 1e6, 0, 'f', 2) : QString("-");
		}
		return {};
	}

	QVariant DeviceTableModel::headerData(int section, Qt::Orientation orientation, int role) const
	{
		if (role != Qt::DisplayRole || orientation != Qt::Horizontal)
			return {};
		switch (section)
		{
		case Address:
			return tr("Address");
		case Latency:
			return tr("Latency");
		case Name:
			return tr("Name");
		case Uptime:
			return tr("Uptime");
		case TrafficIn:
			return tr("Traffic in");
		case TrafficOut:
			return tr("Traffic out");
		}
		return {};
	}

	void DeviceTableModel::updateDevice(const Core::DeviceInfo& device)
	{
		const auto it = m_rows.constFind(device.address);
		if (it == m_rows.constEnd())
		{
			const int row = static_cast<int>(m_devices.size());
			beginInsertRows({}, row, row);
			m_devices.append(device);
			m_rows.insert(device.address, row);
			endInsertRows();
			return;
		}
		const int row = it.value();
		m_devices[row] = device;
		emit dataChanged(index(row, 0), index(row, ColumnCount - 1));
	}

	void DeviceTableModel::clear()
	{
		beginResetModel();
		m_devices.clear();
		m_rows.clear();
		endResetModel();
	}
}
