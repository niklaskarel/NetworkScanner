#include "InterfaceWalk.h"

#include "QtPrinters.h"

#include <gtest/gtest.h>

namespace NetworkScanner::Core
{
	namespace
	{
		using Table = QMap<Net::Oid, QVariant>;    // sorted by OID, like a real device

		Net::Oid cell(quint32 column, quint32 index)
		{
			return {1, 3, 6, 1, 2, 1, 2, 2, 1, column, index};
		}

		Table tableWithInterfaces(quint32 count)
		{
			Table table;
			for (quint32 i = 1; i <= count; i++)
			{
				table[cell(2, i)] = QByteArray("port") + QByteArray::number(i);
				table[cell(8, i)] = i % 2 ? 1 : 2;    // odd ports are up
				table[cell(10, i)] = 1000 * i;
				table[cell(16, i)] = 2000 * i;
			}
			table[{1, 3, 6, 1, 2, 1, 3, 1}] = 0;    // something after it
			return table;
		}

		// Answers a getBulk request the way a device does.
		QVector<Net::VarBind> answer(const Table& table, QVector<Net::Oid> oids)
		{
			QVector<Net::VarBind> values;
			for (int row = 0; row < InterfaceWalk::RowsPerRequest; row++)
			{
				for (Net::Oid& oid : oids)
				{
					const auto next = table.upperBound(oid);
					if (next == table.end())
					{
						values.append(Net::VarBind{oid, {}});    // end of MIB
					}
					else
					{
						oid = next.key();
						values.append(Net::VarBind{oid, next.value()});
					}
				}
			}
			return values;
		}
	}

	TEST(InterfaceWalk, ReadsTableInBlocks)
	{
		const Table table = tableWithInterfaces(25);
		InterfaceWalk walk;
		int requests = 0;
		while (!walk.finished() && requests < 100)
		{
			walk.addResponse(answer(table, walk.request()), 500);
			requests++;
		}
		EXPECT_EQ(requests, 3);    // 10 + 10 + 5 rows
		const auto interfaces = walk.interfaces();
		ASSERT_EQ(interfaces.size(), 25);
		EXPECT_EQ(interfaces[24].index, 25);
		EXPECT_EQ(interfaces[24].name, QString("port25"));
		EXPECT_TRUE(interfaces[24].up);
		EXPECT_FALSE(interfaces[23].up);
		EXPECT_EQ(interfaces[24].inOctets, 25'000u);
		EXPECT_EQ(interfaces[24].outOctets, 50'000u);
		EXPECT_EQ(interfaces[24].readAtMs, 500);
	}

	TEST(InterfaceWalk, HandlesShortenedAnswers)
	{
		// A device may cut an answer at any point if it gets too large.
		const Table table = tableWithInterfaces(12);
		InterfaceWalk walk;
		int requests = 0;
		while (!walk.finished() && requests < 100)
		{
			walk.addResponse(answer(table, walk.request()).first(3), 0);
			requests++;
		}
		EXPECT_TRUE(walk.finished());
		const auto interfaces = walk.interfaces();
		ASSERT_EQ(interfaces.size(), 12);
		for (const InterfaceInfo& i : interfaces)
		{
			EXPECT_EQ(i.inOctets, static_cast<quint32>(1000 * i.index));
			EXPECT_EQ(i.outOctets, static_cast<quint32>(2000 * i.index));
		}
	}

	TEST(InterfaceWalk, StopsWithoutTable)
	{
		InterfaceWalk walk;
		walk.addResponse({}, 0);
		EXPECT_TRUE(walk.finished());
		EXPECT_TRUE(walk.interfaces().isEmpty());
	}

	TEST(InterfaceWalk, StopsIfDeviceRepeatsItself)
	{
		InterfaceWalk walk;
		const QVector<Net::VarBind> same{{cell(2, 1), "a"}, {cell(8, 1), 1}, {cell(10, 1), 1u}, {cell(16, 1), 1u}};
		walk.addResponse(same, 0);
		EXPECT_FALSE(walk.finished());
		walk.addResponse(same, 0);
		EXPECT_TRUE(walk.finished());
	}
}
