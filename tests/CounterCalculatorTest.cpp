#include "CounterCalculator.h"

#include "QtPrinters.h"

#include <gtest/gtest.h>

namespace NetworkScanner::Core
{
	TEST(CounterCalculator, NormalReading)
	{
		EXPECT_EQ(CounterCalculator::bitsPerSecond(1'000'000, 3'500'000, 10.0), 2'000'000.0);
	}

	TEST(CounterCalculator, Wraparound)
	{
		// 1000 bytes across the 32-bit limit
		EXPECT_EQ(CounterCalculator::bitsPerSecond(4'294'967'000u, 704u, 10.0), 800.0);
	}

	TEST(CounterCalculator, Restart)
	{
		EXPECT_TRUE(CounterCalculator::deviceRestarted(5000, 100));
		EXPECT_FALSE(CounterCalculator::deviceRestarted(100, 5000));
	}
}
