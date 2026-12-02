#include "pch.h"
#include <SDL3/SDL.h>
#include <spdlog/sinks/stdout_color_sinks.h>
#include <spdlog/sinks/rotating_file_sink.h>
#include <spdlog/sinks/base_sink.h>
#include <spdlog/details/null_mutex.h>
#include <atomic>

#include "SandCastle/Core/Log.h"

namespace SandCastle
{
#ifndef SANDCASTLE_DISTRIB
	namespace
	{
		//Errors logged since launch, read by Renderer2D's on-screen counter.
		std::atomic<int> s_errorCount = 0;

		//Counts the error and critical messages; writes nothing. Lock-free (one atomic),
		//so it needs no mutex of its own.
		class ErrorCountSink : public spdlog::sinks::base_sink<spdlog::details::null_mutex>
		{
		protected:
			void sink_it_(const spdlog::details::log_msg& msg) override
			{
				if (msg.level >= spdlog::level::err && msg.level != spdlog::level::off)
					s_errorCount.fetch_add(1, std::memory_order_relaxed);
			}
			void flush_() override {}
		};
	}
#endif

	int Log::ErrorCount()
	{
#ifndef SANDCASTLE_DISTRIB
		return s_errorCount.load(std::memory_order_relaxed);
#else
		return 0;
#endif
	}

	std::string LogSDLError(std::string str)
	{
		return std::string("SDL error: " + str + " " + SDL_GetError());
	}

	void Log::Init()
	{
		spdlog::set_pattern("%^[%T] %n: %v%$");
		std::vector<spdlog::sink_ptr> sinks;
		sinks.push_back(makesptr<spdlog::sinks::stdout_color_sink_mt>());
		sinks.push_back(makesptr<spdlog::sinks::rotating_file_sink_mt>("logfile.txt", 5000000, 0));
#ifndef SANDCASTLE_DISTRIB
		sinks.push_back(makesptr<ErrorCountSink>());
#endif
		m_logger = makesptr<spdlog::logger>("SANDCASTLE", begin(sinks), end(sinks));
		m_logger->set_level(spdlog::level::trace);
	}

	std::shared_ptr<spdlog::logger> Log::GetLogger()
	{
		//Logging can happen before Engine::Init (e.g. Steam::Init): boot the sinks lazily.
		if (m_logger == nullptr)
			Init();
		return m_logger;
	}
}


