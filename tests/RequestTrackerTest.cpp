#include "RequestTracker.h"

#include "QtPrinters.h"

#include <QCoreApplication>
#include <QElapsedTimer>

#include <gtest/gtest.h>

namespace NetworkScanner::Core
{
	TEST(RequestTracker, PassesTheAnswerOn)
	{
		RequestTracker tracker;
		quint16 sentId = 0;
		QList<RequestResult> results;
		tracker.submit(
			[&](quint16 id) {
				sentId = id;
				return SendResult();
			},
			[&](const RequestResult& r) { results.append(r); });
		tracker.complete(sentId, 42);
		tracker.complete(sentId, 43);    // a second answer is ignored
		ASSERT_EQ(results.size(), 1);
		EXPECT_EQ(results[0].value().toInt(), 42);
	}

	TEST(RequestTracker, ReportsFailedSendAtOnce)
	{
		RequestTracker tracker;
		QList<RequestResult> results;
		tracker.submit([](quint16) -> SendResult { return std::unexpected(RequestError::NotSent); },
					   [&](const RequestResult& r) { results.append(r); });
		ASSERT_EQ(results.size(), 1);
		EXPECT_TRUE(results[0].error() == RequestError::NotSent);
	}

	TEST(RequestTracker, ReportsTimeoutAfterThreeAttempts)
	{
		int argc = 1;
		char name[] = "scanner_tests";
		char* argv[] = {name, nullptr};
		QCoreApplication app(argc, argv);    // timers need an event loop

		RequestTracker tracker;
		int attempts = 0;
		QList<RequestResult> results;
		tracker.submit(
			[&](quint16) {
				attempts++;
				return SendResult();
			},
			[&](const RequestResult& r) { results.append(r); });
		QElapsedTimer clock;
		clock.start();
		while (results.isEmpty() && clock.elapsed() < 6000)
			QCoreApplication::processEvents(QEventLoop::WaitForMoreEvents);
		ASSERT_EQ(results.size(), 1);
		EXPECT_EQ(attempts, 3);
		EXPECT_TRUE(results[0].error() == RequestError::Timeout);
	}
}
