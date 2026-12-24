#include "Logger.h"

#include "QtPrinters.h"

#include <QFile>
#include <QStringList>
#include <QTemporaryDir>

#include <gtest/gtest.h>

#include <thread>

namespace NetworkScanner::Core
{
	namespace
	{
		QStringList readLines(const QString& path)
		{
			QFile file(path);
			if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
				return {};
			return QString::fromUtf8(file.readAll()).split('\n', Qt::SkipEmptyParts);
		}
	}

	TEST(Logger, FormatsLine)
	{
		const QDateTime time(QDate(2026, 12, 23), QTime(20, 15, 3, 7));
		EXPECT_EQ(Logger::formatLine(time, "192.168.1.1", "ping", "OK"),
				  QString("[2026-12-23 20:15:03.007] [192.168.1.1] ping [OK]"));
	}

	TEST(Logger, LabelsClient)
	{
		EXPECT_EQ(Logger::clientLabel("192.168.1.1", "router"), QString("192.168.1.1 router"));
		EXPECT_EQ(Logger::clientLabel("192.168.1.1", ""), QString("192.168.1.1"));
		EXPECT_EQ(Logger::clientLabel("192.168.1.1", "a]\n[b"), QString("192.168.1.1 a) (b"));
	}

	TEST(Logger, WritesValueAndErrorAsStatus)
	{
		QTemporaryDir dir;
		const QString path = dir.filePath("new folder/scanner.log");
		{
			Logger log(path);
			EXPECT_TRUE(log.isOpen());
			log.write("192.168.1.1", "ping", RequestResult(2));
			log.write("192.168.1.9", "snmp get system", RequestResult(std::unexpected(RequestError::Timeout)));
		}    // the destructor writes what is left
		const QStringList lines = readLines(path);
		ASSERT_EQ(lines.size(), 2);
		EXPECT_TRUE(lines[0].endsWith("] [192.168.1.1] ping [OK]"));
		EXPECT_TRUE(lines[1].endsWith("] [192.168.1.9] snmp get system [TIMEOUT]"));
	}

	TEST(Logger, KeepsOneOldFile)
	{
		QTemporaryDir dir;
		const QString path = dir.filePath("scanner.log");
		{
			Logger log(path, 100);    // room for two lines per file
			for (int i = 1; i <= 5; i++)
				log.write("192.168.1.1", QString("command %1").arg(i), RequestResult(0));
		}
		EXPECT_EQ(readLines(path).size(), 1);
		EXPECT_EQ(readLines(path + ".1").size(), 2);
		EXPECT_TRUE(readLines(path)[0].contains("command 5"));
	}

	TEST(Logger, AcceptsLinesFromSeveralThreads)
	{
		QTemporaryDir dir;
		const QString path = dir.filePath("scanner.log");
		{
			Logger log(path);
			std::vector<std::thread> threads;
			for (int t = 0; t < 4; t++)
			{
				threads.emplace_back([&log, t] {
					for (int i = 0; i < 500; i++)
						log.write(QString::number(t), QString::number(i), RequestResult(0));
				});
			}
			for (std::thread& thread : threads)
				thread.join();
		}
		const QStringList lines = readLines(path);
		ASSERT_EQ(lines.size(), 2000);    // nothing lost
		QList<int> next(4, 0);            // and in order for each thread
		for (const QString& line : lines)
		{
			const QString text = line.section("] [", 1);    // "<t>] <i> [OK]"
			const int t = text.section("] ", 0, 0).toInt();
			EXPECT_EQ(text.section("] ", 1), QString("%1 [OK]").arg(next[t]++));
		}
	}

	TEST(Logger, SurvivesFileThatCannotBeOpened)
	{
		QTemporaryDir dir;    // a folder is not a file
		Logger log(dir.path());
		EXPECT_FALSE(log.isOpen());
		log.write("192.168.1.1", "ping", RequestResult(2));
	}
}
