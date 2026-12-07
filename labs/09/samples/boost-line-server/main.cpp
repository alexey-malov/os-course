#include "processor.hpp"

#include <boost/asio.hpp>
#include <iostream>
#include <mutex>
#include <string>
#include <string_view>
#include <syncstream>
#include <thread>
#include <utility>
#include <vector>

namespace asio = boost::asio;
using tcp = asio::ip::tcp;

void serve(tcp::socket& socket, Processor& processor)
{
	// Буфер живёт всё время соединения: один read_until может прочитать
	// сразу несколько строк. Необработанный остаток нужен на следующем шаге.
	constexpr std::size_t maxLineBytes = 8192; // Вместе с переводом строки.
	std::string pending;
	for (;;)
	{
		boost::system::error_code error;
		auto count = asio::read_until(socket, asio::dynamic_buffer(pending, maxLineBytes),
			'\n', error);
		if (error == asio::error::eof)
		{
			return;
		}
		if (error == asio::error::not_found)
		{
			asio::write(socket, asio::buffer(std::string_view("ERR line too long\n")));
			return;
		}
		if (error)
		{
			throw boost::system::system_error(error);
		}

		// Сохраняем разделитель строки и отправляем ровно один ответ на запрос.
		auto line = pending.substr(0, count);
		pending.erase(0, count);
		auto reply = processor.process(std::move(line));
		asio::write(socket, asio::buffer(reply));
	}
}

int main(int argc, char* argv[])
{
	if (argc > 3)
	{
		std::cerr << "Usage: " << argv[0] << " [IPv4 address [port]]\n";
		return 1;
	}

	try
	{
		auto address = argc >= 2 ? asio::ip::make_address_v4(argv[1])
								 : asio::ip::address_v4::loopback();
		unsigned short port = 5555;
		if (argc == 3)
		{
			std::string_view argument(argv[2]);
			unsigned int parsedPort = 0;
			auto [end, error] = std::from_chars(argument.data(),
				argument.data() + argument.size(),
				parsedPort);
			if (error != std::errc{} || end != argument.data() + argument.size() || parsedPort == 0 || parsedPort > 65535)
			{
				std::cerr << "Port must be an integer from 1 to 65535\n";
				return 1;
			}
			port = static_cast<unsigned short>(parsedPort);
		}

		constexpr int sessionThreads = 4;
		asio::io_context context;
		tcp::acceptor acceptor(context, { address, port });
		Processor processor(/*numWorkers*/ 2);
		std::mutex acceptMutex;
		std::cout << "Listening on " << address.to_string() << ':' << port << std::endl;

		auto sessionWorker = [&] {
			for (;;)
			{
				tcp::socket socket(context);
				{
					// Один общий acceptor. В каждый момент accept вызывает один поток.
					std::lock_guard lock(acceptMutex);
					acceptor.accept(socket);
				}
				try
				{
					serve(socket, processor);
				}
				catch (const boost::system::system_error& error)
				{
					std::osyncstream(std::cerr) << "Connection: " << error.what() << '\n';
				}
			}
		};

		// Все потоки создаются один раз и переиспользуются для новых клиентов.
		std::vector<std::jthread> sessions;
		for (int i = 0; i < sessionThreads; ++i)
		{
			sessions.emplace_back([&] {
				try
				{
					sessionWorker();
				}
				catch (const std::exception& error)
				{
					std::osyncstream(std::cerr) << "Worker stopped: " << error.what() << '\n';
				}
			});
		}
	}
	catch (const std::exception& error)
	{
		std::cerr << error.what() << '\n';
		return 1;
	}
}