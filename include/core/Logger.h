#pragma once
#include "QueueThread.h"
#include "RequestResult.h"

#include <QDateTime>
#include <QString>

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace NetworkScanner::Core
{
	// Writes one line per command: [time] [client] command [status]
	// write() only puts the line in the queue and can be called from any thread.
	// The queue's own thread writes the lines to the file.
	class Logger : private QueueThread<std::string>
	{
	public:
		explicit Logger(const QString& filePath, std::uintmax_t maxBytes = 5 * 1024 * 1024);
		~Logger() override;    // writes the remaining lines first

		bool isOpen() const
		{
			return m_opened;
		}

		// The status is OK if result holds a value, otherwise the error.
		template <typename Value>
		void write(const QString& client, const QString& command, const std::expected<Value, RequestError>& result)
		{
			write(client, command, result ? QString("OK") : toString(result.error()));
		}

		void write(const QString& client, const QString& command, const QString& status)
		{
			enqueue(formatLine(QDateTime::currentDateTime(), client, command, status));
		}

		// "192.168.1.1 router", or only the address if the name is unknown
		static QString clientLabel(const QString& address, const QString& name);

		static QString formatLine(const QDateTime& time, const QString& client, const QString& command, const QString& status);

	private:
		void enqueue(const QString& line);
		void process(const std::vector<std::string>& lines) override;
		void writeLine(const std::string& line);

		bool m_opened = false;    // set before the thread starts

		// Used by the queue's thread only, once it has started
		std::filesystem::path m_path;
		std::ofstream m_file;
		std::uintmax_t m_size = 0;
		const std::uintmax_t m_maxBytes;    // then the file moves to <name>.1
	};
}
