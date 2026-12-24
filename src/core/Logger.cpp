#include "Logger.h"

#include <system_error>

namespace NetworkScanner::Core
{
	Logger::Logger(const QString& filePath, std::uintmax_t maxBytes)
		: m_path(filePath.toStdU16String())
		, m_maxBytes(maxBytes)
	{
		std::error_code error;    // a failure shows up in open()
		std::filesystem::create_directories(m_path.parent_path(), error);
		m_file.open(m_path, std::ios::app);
		m_opened = m_file.is_open();
		if (!m_opened)
			return;    // nothing is logged

		m_size = std::filesystem::file_size(m_path, error);
		if (error)
			m_size = 0;
		start();
	}

	Logger::~Logger()
	{
		stop();    // writes the remaining lines first
	}

	QString Logger::clientLabel(const QString& address, const QString& name)
	{
		// Names come from the network: they must not break the line format.
		QString safeName = name.simplified();
		safeName.replace('[', '(').replace(']', ')');
		return safeName.isEmpty() ? address : address + ' ' + safeName;
	}

	QString Logger::formatLine(const QDateTime& time, const QString& client, const QString& command, const QString& status)
	{
		return QString("[%1] [%2] %3 [%4]").arg(time.toString("yyyy-MM-dd HH:mm:ss.zzz"), client, command, status);
	}

	void Logger::enqueue(const QString& line)
	{
		if (m_opened)
			push(line.toStdString());
	}

	void Logger::process(const std::vector<std::string>& lines)
	{
		for (const std::string& line : lines)
			writeLine(line);
		m_file.flush();
	}

	void Logger::writeLine(const std::string& line)
	{
		if (m_size >= m_maxBytes)
		{    // keep one old file
			std::filesystem::path oldFile = m_path;
			oldFile += ".1";
			std::error_code error;
			m_file.close();
			std::filesystem::rename(m_path, oldFile, error);    // replaces oldFile
			m_file.clear();
			m_file.open(m_path, std::ios::app);
			m_size = 0;
		}
		m_file << line << '\n';
		m_size += line.size() + 1;
	}
}
