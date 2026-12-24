#include "CounterCalculator.h"

namespace NetworkScanner::Core
{
	double CounterCalculator::bitsPerSecond(quint32 before, quint32 now, double seconds)
	{
		if (seconds <= 0.0)
			return 0.0;
		const quint32 delta = now - before;    // correct across one wrap
		return delta * 8.0 / seconds;
	}

	bool CounterCalculator::deviceRestarted(quint32 uptimeBefore, quint32 uptimeNow)
	{
		return uptimeNow < uptimeBefore;
	}
}
