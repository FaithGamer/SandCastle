#include "pch.h"
#include "EcsChecks.h"

#ifdef SC_ECS_CHECKS
#include "SandCastle/ECS/Entity.h"
#include "SandCastle/Core/Jobs.h"
#include <atomic>
#include <cstdlib>
#include <format>
#include <mutex>
#include <string>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <dbghelp.h>
#pragma comment(lib, "dbghelp.lib")
#endif

namespace SandCastle
{
	namespace
	{
		std::atomic<void (*)(const char*)> g_failHandler{ nullptr };
		std::mutex g_failMutex; // one report at a time (DbgHelp is single-threaded)

		std::string ShortFile(const char* file)
		{
			std::string_view f = file ? file : "?";
			const size_t slash = f.find_last_of("/\\");
			return std::string(slash == std::string_view::npos ? f : f.substr(slash + 1));
		}

		std::string Describe(const std::source_location& at)
		{
			return std::format("{}:{} ({})", ShortFile(at.file_name()), at.line(), at.function_name());
		}

#ifdef _WIN32
		// file:line (function) of a code address, through the debug symbols. Called under g_failMutex.
		std::string Describe(void* address)
		{
			HANDLE process = GetCurrentProcess();
			static bool symbolsReady = false;
			if (!symbolsReady)
			{
				SymSetOptions(SYMOPT_LOAD_LINES | SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS);
				SymInitialize(process, nullptr, TRUE); // fails harmlessly if the game initialized DbgHelp already
				symbolsReady = true;
			}
			// A return address points after the call: step back into it.
			const DWORD64 addr = (DWORD64)(uintptr_t)address - 1;
			alignas(SYMBOL_INFO) char buffer[sizeof(SYMBOL_INFO) + 512] = {};
			auto* symbol = reinterpret_cast<SYMBOL_INFO*>(buffer);
			symbol->SizeOfStruct = sizeof(SYMBOL_INFO);
			symbol->MaxNameLen = 511;
			DWORD64 symbolOffset = 0;
			const char* function = SymFromAddr(process, addr, &symbolOffset, symbol) ? symbol->Name : "?";
			IMAGEHLP_LINE64 line = {};
			line.SizeOfStruct = sizeof(line);
			DWORD lineOffset = 0;
			if (SymGetLineFromAddr64(process, addr, &lineOffset, &line))
				return std::format("{}:{} ({})", ShortFile(line.FileName), line.LineNumber, function);
			return std::format("0x{:x} ({})", (uintptr_t)address, function);
		}

		// The stack from the checked call: up to 8 frames, without the check's own (EcsChecks.cpp, Entity.h).
		__declspec(noinline) std::string Stack()
		{
			void* frames[24];
			const USHORT count = CaptureStackBackTrace(2, 24, frames, nullptr); // skip Stack and Fail
			std::string out;
			int shown = 0;
			bool leading = true;
			for (USHORT i = 0; i < count && shown < 8; i++)
			{
				std::string frame = Describe(frames[i]);
				if (leading && (frame.starts_with("EcsChecks.cpp:") || frame.starts_with("Entity.h:")))
					continue;
				leading = false;
				out += "\n    " + frame;
				shown++;
			}
			return out;
		}

		unsigned long ThreadId() { return GetCurrentThreadId(); }
		bool DebuggerAttached() { return IsDebuggerPresent() != FALSE; }
#else
		std::string Describe(void* address) { return std::format("{}", address); }
		std::string Stack() { return {}; }
		unsigned long ThreadId() { return 0; }
		bool DebuggerAttached() { return false; }
#endif

		__declspec(noinline) void Fail(const char* what, const std::source_location* at, void* caller, bool offMain)
		{
			std::string message;
			{
				std::lock_guard lock(g_failMutex);
				std::string where = at && at->line() != 0 ? Describe(*at)
					: caller ? Describe(caller) : std::string("an unknown call site (see the stack)");
				message = std::format("ECS check failed: {} at {}.", what, where);
				if (offMain)
					message += std::format("\n  It runs off the main thread (thread {}). An ECS job only reads the "
						"registry: it writes its own output, and the main thread applies it after the wait.", ThreadId());
				JobInfo reader;
				const int live = Jobs::LiveEcsReaders();
				if (offMain && live == 0)
					message += "\n  No EcsReader job is waiting to be waited: is this System::OnImGui (or other render-thread code)? "
						"OnImGui runs on the render thread, not the main one. Queue the request and apply it in Update.";
				if (live > 0 && Jobs::FirstLiveEcsReader(reader))
				{
					message += std::format("\n  EcsReader job \"{}\" is live (run at {}:{} ({}); {} live in all). "
						"Call Jobs::WaitEcsReaders() or its handle's Wait() before changing the registry.",
						reader.name ? reader.name : "?", ShortFile(reader.file), reader.line,
						reader.function ? reader.function : "?", live);
				}
				message += "\n  Stack:" + Stack();
			}
			LOG_ERROR("{}", message);

			if (auto handler = g_failHandler.load(std::memory_order_acquire))
			{
				handler(message.c_str());
				return;
			}
			if (DebuggerAttached())
				__debugbreak();
			else
				std::abort();
		}
	}

	void EcsChecks::Check(const char* what, const std::source_location* at, void* caller)
	{
		const bool offMain = !Entity::IsMainThread();
		if (!offMain && Jobs::LiveEcsReaders() == 0)
			return;
		Fail(what, at, caller, offMain);
	}

	void Entity::CheckMutation(const char* what, const std::source_location& at)
	{
		EcsChecks::Check(what, &at, nullptr);
	}

	void Entity::SetEcsCheckFailHandler(void (*handler)(const char* message))
	{
		g_failHandler.store(handler, std::memory_order_release);
	}
}
#endif
