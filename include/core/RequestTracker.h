#pragma once
#include "RequestResult.h"

#include <QDeadlineTimer>
#include <QHash>
#include <QObject>
#include <QQueue>
#include <QTimer>

#include <functional>

namespace NetworkScanner::Core
{
	// Limits how many requests are open at once, and repeats those without an answer.
	class RequestTracker : public QObject
	{
		Q_OBJECT
	public:
		using SendFn = std::function<SendResult(quint16 id)>;
		using DoneFn = std::function<void(const RequestResult& result)>;

		explicit RequestTracker(QObject* parent = nullptr);

		// done is called once: with the answer, or with the error.
		void submit(SendFn send, DoneFn done);
		void complete(quint16 id, const RequestResult& result);
		void clear();

	private:
		struct Job
		{
			SendFn send;
			DoneFn done;
			int attempts = 0;
			QDeadlineTimer deadline{};
		};

		void pump();
		void checkTimeouts();
		void send(quint16 id);
		void finish(quint16 id, const RequestResult& result);
		quint16 nextId();

		static constexpr int MaxOpen = 100;
		static constexpr int TimeoutMs = 1000;
		static constexpr int MaxAttempts = 3;

		QQueue<Job> m_waiting;
		QHash<quint16, Job> m_open;
		QTimer m_timer;
		quint16 m_lastId = 0;
	};
}
