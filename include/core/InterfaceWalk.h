#pragma once
#include "SnmpCodec.h"
#include "Types.h"

#include <QMap>

namespace NetworkScanner::Core
{
	// Reads the SNMP interface table (ifTable) block by block.
	// No network access: the caller sends request() with getBulk and passes the
	// answer to addResponse() until finished() is true.
	class InterfaceWalk
	{
	public:
		static constexpr int RowsPerRequest = 10;

		InterfaceWalk();

		bool finished() const
		{
			return m_columns.isEmpty();
		}

		QVector<Net::Oid> request() const;
		void addResponse(const QVector<Net::VarBind>& values, qint64 nowMs);

		QVector<InterfaceInfo> interfaces() const
		{
			return m_rows.values();
		}

	private:
		struct Column
		{
			quint32 number = 0;
			Net::Oid last;    // last OID received
		};

		QVector<Column> m_columns;          // columns not read to the end yet
		QMap<int, InterfaceInfo> m_rows;    // by interface index
	};
}
