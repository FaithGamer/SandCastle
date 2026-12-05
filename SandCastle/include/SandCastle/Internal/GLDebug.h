#pragma once

namespace SandCastle
{
	/// @brief Engine-private OpenGL context helpers: the version floor and debug output.
	namespace GLDebug
	{
		/// @brief Lowest OpenGL version the engine runs on (compute, SSBOs, image load/store, KHR_debug are core there).
		constexpr int MinMajor = 4;
		constexpr int MinMinor = 3;

		/// @brief True when the current context's version (read through glad) is at least MinMajor.MinMinor.
		/// glad must be loaded.
		bool IsVersionSupported();

		/// @brief Debug builds (_DEBUG): turn on GL debug output on the current context and log its
		/// messages through the engine's Log, tagged with contextName. Does nothing in other builds or
		/// when the context isn't a debug context. glad must be loaded.
		void EnableDebugOutput(const char* contextName);
	}
}
