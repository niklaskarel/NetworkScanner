#pragma once
#include "BlockingQueue.h"

#include <cassert>
#include <thread>

namespace NetworkScanner::Core
{
	// Blocking queue with its own thread, which passes the items to process().
	// The derived class calls start() at the end of its constructor and stop() in
	// its destructor, so that process() never runs on a half-built object.
	template <typename T> class QueueThread : private BlockingQueue<T>
	{
	public:
		QueueThread() = default;
		QueueThread(const QueueThread&) = delete;
		QueueThread& operator=(const QueueThread&) = delete;

		using BlockingQueue<T>::push;

	protected:
		virtual ~QueueThread()
		{
			assert(!m_thread.joinable() && "the derived destructor must call stop()");
		}

		void start()
		{
			m_thread = std::jthread([this](std::stop_token stop) {
				std::vector<T> items;
				while (this->popAll(items, stop))
					process(items);
			});
		}

		// Processes the remaining items, then ends the thread.
		void stop()
		{
			m_thread.request_stop();
			if (m_thread.joinable())
				m_thread.join();
		}

		virtual void process(const std::vector<T>& items) = 0;

	private:
		std::jthread m_thread;
	};
}
