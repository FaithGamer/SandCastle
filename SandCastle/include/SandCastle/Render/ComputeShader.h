#pragma once

#include <cstdint>
#include <unordered_map>
#include "SandCastle/Core/std_macros.h"
#include "SandCastle/Core/Vec.h"

namespace SandCastle
{
	class Assets;
	class ComputeDispatch;
	struct ComputeRuntime;

	/// @brief A GPU compute program, loaded from a `.comp` file of the asset folder (plain GLSL,
	/// `#version 430`, one `layout(local_size_x = ..., local_size_y = ..., local_size_z = ...) in;`).
	/// Get it with `Assets::Get<ComputeShader>("name.comp")` and run it with Compute::Dispatch
	/// (ComputeDispatch). Bind resources with `layout(binding = N)` in the GLSL: SSBOs
	/// (`buffer`), images (`image2D`, with the texture's format qualifier, e.g. `rg32f`) and
	/// samplers (`sampler2D`). Compiled at load by Assets; a compile or link error is logged
	/// (file, "compute" type) and the shader stays not compiled: its dispatches are skipped.
	/// Dev builds: F5 (Assets::HotReload) recompiles every `.comp` from disk; a version that
	/// fails to compile is logged and the previous one keeps running. Owned by Assets; never
	/// copied. No GL type in this header.
	class ComputeShader
	{
	public:
		/// @brief Load and compile `path` (a GL context must be current: Assets does it at load).
		ComputeShader(const String& path, const String& name);
		ComputeShader(const ComputeShader&) = delete;
		ComputeShader& operator=(const ComputeShader&) = delete;

		/// @brief The asset name, e.g. "diffuse.comp".
		const String& GetName() const { return m_name; }
		/// @brief The source file it was loaded from.
		const String& GetPath() const { return m_path; }
		/// @brief False when the last compile of the source failed (and none worked before):
		/// dispatches of it are skipped. Main thread.
		bool IsCompiled() const { return m_compiled; }
		/// @brief The work group size its GLSL declares (local_size_x/y/z). Main thread.
		Vec3u GetLocalSize() const { return m_localSize; }

		/// @brief Re-read the source and recompile it (Assets::HotReload). On success the new
		/// program replaces the old one in queue order (the next compute pass); on failure the
		/// error is logged and the old one keeps running. Main thread, a GL context current.
		void Reload();

	private:
		friend Assets;
		friend ComputeDispatch;
		friend ComputeRuntime;

		//Main thread's view.
		String m_name;
		String m_path;
		bool m_compiled = false;
		Vec3u m_localSize = { 1, 1, 1 };

		//Render thread's view (a reload swaps them in queue order).
		uint32_t m_program = 0;
		Vec3u m_renderLocalSize = { 1, 1, 1 };
		//Uniform name -> location, filled on first use (-1: not in the program, warned once).
		std::unordered_map<String, int> m_uniforms;
	};
}
