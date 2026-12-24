#pragma once
#include <QByteArray>
#include <QString>

#include <ostream>

// Lets GoogleTest show readable text when a comparison fails
inline void PrintTo(const QString& text, std::ostream* os)
{
	*os << '"' << text.toStdString() << '"';
}

inline void PrintTo(const QByteArray& bytes, std::ostream* os)
{
	*os << bytes.toHex(' ').toStdString();
}
