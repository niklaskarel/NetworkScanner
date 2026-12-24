#pragma once
#include <condition_variable>
#include <mutex>
#include <stop_token>
#include <utility>
#include <vector>

namespace NetworkScanner::Core
{
	// Queue that several threads can fill while one thread empties it.
	template <typename T> class BlockingQueue
	{
	public:
		void push(T item)
		{
			{
				const std::lock_guard lock(m_mutex);
				m_items.push_back(std::move(item));
			}
			m_wakeUp.notify_one();
		}

		// Waits for items and moves all of them to the caller.
		// Returns false once a stop is requested and the queue is empty.
		bool popAll(std::vector<T>& items, std::stop_token stop)
		{
			items.clear();
			std::unique_lock lock(m_mutex);
			m_wakeUp.wait(lock, stop, [this] { return !m_items.empty(); });
			items.swap(m_items);
			return !items.empty();
		}

	private:
		std::mutex m_mutex;
		std::condition_variable_any m_wakeUp;    // can wait on a stop_token
		std::vector<T> m_items;
	};
}
