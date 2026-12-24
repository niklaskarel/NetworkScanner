#include "InterfaceWalk.h"

#include <algorithm>

namespace NetworkScanner::Core
{
	namespace
	{

		const Net::Oid IfEntry{1, 3, 6, 1, 2, 1, 2, 2, 1};

		enum IfColumn : quint32
		{
			Name = 2,
			Status = 8,
			BytesIn = 10,
			BytesOut = 16
		};

		constexpr int StatusUp = 1;
		constexpr int MaxInterfaces = 4096;    // stops a device that never ends

		// Table cells have the OID IfEntry.column.interfaceIndex
		bool isCellOf(const Net::Oid& oid, quint32 column)
		{
			return oid.size() == IfEntry.size() + 2 && std::equal(IfEntry.begin(), IfEntry.end(), oid.begin()) &&
				   oid[IfEntry.size()] == column;
		}

	}

	InterfaceWalk::InterfaceWalk()
	{
		for (quint32 number : {Name, Status, BytesIn, BytesOut})
			m_columns.append(Column{number, IfEntry + Net::Oid{number}});
	}

	QVector<Net::Oid> InterfaceWalk::request() const
	{
		QVector<Net::Oid> oids;
		for (const Column& column : m_columns)
			oids.append(column.last);
		return oids;
	}

	void InterfaceWalk::addResponse(const QVector<Net::VarBind>& values, qint64 nowMs)
	{
		if (values.isEmpty())    // error or no interface table
			m_columns.clear();
		if (m_columns.isEmpty())
			return;

		// The answer repeats the requested columns in order:
		// name 1, status 1, in 1, out 1, name 2, status 2, ...
		const qsizetype count = m_columns.size();
		QVector<bool> ended(count, false);
		for (qsizetype i = 0; i < values.size(); i++)
		{
			const Net::VarBind& cell = values[i];
			Column& column = m_columns[i % count];
			if (ended[i % count])
				continue;
			if (!isCellOf(cell.oid, column.number) || !(column.last < cell.oid))
			{
				ended[i % count] = true;    // left the column or not moving on
				continue;
			}
			column.last = cell.oid;

			InterfaceInfo& row = m_rows[static_cast<int>(cell.oid.last())];
			row.index = static_cast<int>(cell.oid.last());
			switch (column.number)
			{
			case Name:
				row.name = cell.value.toString();
				break;
			case Status:
				row.up = cell.value.toInt() == StatusUp;
				break;
			case BytesIn:
				row.inOctets = cell.value.toUInt();
				break;
			case BytesOut:
				row.outOctets = cell.value.toUInt();
				row.readAtMs = nowMs;
				break;
			}
		}

		for (qsizetype i = count - 1; i >= 0; i--)
		{
			if (ended[i])
				m_columns.removeAt(i);
		}
		if (m_rows.size() >= MaxInterfaces)
			m_columns.clear();
	}
}
