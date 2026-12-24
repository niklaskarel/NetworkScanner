#pragma once
#include <QtGlobal>

namespace NetworkScanner::Core
{
	// Calculates speed and detects restarts from the counters of a device.
	namespace CounterCalculator
	{
		double bitsPerSecond(quint32 before, quint32 now, double seconds);
		bool deviceRestarted(quint32 uptimeBefore, quint32 uptimeNow);
	}
}
