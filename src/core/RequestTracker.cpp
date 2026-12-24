#include "RequestTracker.h"

namespace NetworkScanner::Core
{
	RequestTracker::RequestTracker(QObject* parent)
		: QObject(parent)
		, m_timer(this)
	{
		connect(&m_timer, &QTimer::timeout, this, &RequestTracker::checkTimeouts);
		m_timer.start(50);
	}

	void RequestTracker::submit(SendFn send, DoneFn done)
	{
		m_waiting.enqueue(Job{std::move(send), std::move(done)});
		pump();
	}

	void RequestTracker::complete(quint16 id, const RequestResult& result)
	{
		finish(id, result);
		pump();
	}

	void RequestTracker::clear()
	{
		m_waiting.clear();
		m_open.clear();
	}

	void RequestTracker::pump()
	{
		while (m_open.size() < MaxOpen && !m_waiting.isEmpty())
		{
			const quint16 id = nextId();
			m_open.insert(id, m_waiting.dequeue());
			send(id);
		}
	}

	void RequestTracker::send(quint16 id)
	{
		Job& job = m_open[id];
		job.attempts++;
		job.deadline = QDeadlineTimer(TimeoutMs);
		const SendFn sendRequest = job.send;
		if (const SendResult sent = sendRequest(id); !sent)
			finish(id, std::unexpected(sent.error()));
	}

	void RequestTracker::finish(quint16 id, const RequestResult& result)
	{
		if (!m_open.contains(id))
			return;    // late or unknown reply
		const Job job = m_open.take(id);
		job.done(result);
	}

	void RequestTracker::checkTimeouts()
	{
		const auto ids = m_open.keys();
		for (quint16 id : ids)
		{
			const auto it = m_open.constFind(id);
			if (it == m_open.constEnd() || !it->deadline.hasExpired())
				continue;
			if (it->attempts < MaxAttempts)
				send(id);
			else
				finish(id, std::unexpected(RequestError::Timeout));
		}
		pump();
	}

	quint16 RequestTracker::nextId()
	{
		do
		{
			m_lastId++;
		} while (m_lastId == 0 || m_open.contains(m_lastId));
		return m_lastId;
	}
}
