#pragma once

#include <condition_variable>
#include <cstddef>
#include <deque>
#include <future>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
#include <vector>

// Поток соединения отдаёт строку в общую очередь и ждёт свой ответ.
class Processor
{
public:
	explicit Processor(std::size_t count)
	{
		for (std::size_t i = 0; i < count; ++i)
		{
			m_workers.emplace_back([this](std::stop_token stop) { run(stop); });
		}
	}

	std::string process(std::string line)
	{
		Task task([line = std::move(line)]() mutable {
			// Меняем только латинские буквы ASCII. Остальные байты сохраняем.
			for (char& ch : line)
			{
				if (ch >= 'a' && ch <= 'z')
				{
					ch = static_cast<char>(ch - 'a' + 'A');
				}
			}
			return std::move(line);
		});
		auto result = task.get_future();
		{
			std::lock_guard lock(m_mutex);
			m_tasks.push_back(std::move(task));
		}
		m_ready.notify_one();
		return result.get();
	}

private:
	using Task = std::packaged_task<std::string()>;

	void run(std::stop_token stop)
	{
		for (;;)
		{
			Task task;
			{
				std::unique_lock lock(m_mutex);
				if (!m_ready.wait(lock, stop, [this] { return !m_tasks.empty(); }))
				{
					return;
				}
				task = std::move(m_tasks.front());
				m_tasks.pop_front();
			}
			// Освободили мьютекс. Теперь другие потоки могут забирать задания.
			task();
		}
	}

	std::mutex m_mutex;
	std::condition_variable_any m_ready;
	std::deque<Task> m_tasks;
	// Объявлен последним, чтобы потоки завершились до уничтожения очереди.
	std::vector<std::jthread> m_workers;
};
