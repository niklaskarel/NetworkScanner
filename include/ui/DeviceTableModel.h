#pragma once
#include "Types.h"

#include <QAbstractTableModel>
#include <QHash>

namespace NetworkScanner::Ui
{
	// Provides the devices to the table in the window.
	class DeviceTableModel : public QAbstractTableModel
	{
		Q_OBJECT
	public:
		enum Column
		{
			Address,
			Latency,
			Name,
			Uptime,
			TrafficIn,
			TrafficOut,
			ColumnCount
		};

		static constexpr int SortRole = Qt::UserRole;    // numbers instead of the shown text

		using QAbstractTableModel::QAbstractTableModel;

		int rowCount(const QModelIndex& parent = {}) const override;
		int columnCount(const QModelIndex& parent = {}) const override;
		QVariant data(const QModelIndex& index, int role) const override;
		QVariant headerData(int section, Qt::Orientation orientation, int role) const override;

	public slots:
		void updateDevice(const Core::DeviceInfo& device);
		void clear();

	private:
		QVector<Core::DeviceInfo> m_devices;
		QHash<QHostAddress, int> m_rows;
	};
}
