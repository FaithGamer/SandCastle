#pragma once

#include "SandCastle/Core/std_macros.h"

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

		/// @brief Read every pending glGetError (at most 32) and log each one as an error, tagged
		/// with where (the pass or phase that just ran). Each distinct (error, where) pair is logged
		/// once. Render thread only. Distrib never calls it (see Renderer2D::SetGlErrorCheck).
		/// Returns true when there was an error.
		bool CheckErrors(const char* where);
		/// @brief Same, for a where built at run time (a compute dispatch's label or shader).
		bool CheckErrors(const String& where);

		/// @brief Log the driver's limits the engine depends on (texture size, compute work groups,
		/// image units, SSBOs, shared memory, uniform blocks, ...), one line each. glad must be loaded.
		void LogLimits();
	}
}
