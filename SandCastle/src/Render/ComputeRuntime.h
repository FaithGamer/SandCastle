#pragma once

#include <cstdint>
#include "SandCastle/Core/std_macros.h"
#include "SandCastle/Core/Vec.h"
#include "SandCastle/Render/Compute.h"

namespace SandCastle
{
	class ComputeShader;
	class ComputeDispatch;

	/// @brief Engine-private side of Compute (Compute.h): the command lists the game records
	/// into, the render thread's GL objects, the readbacks in flight and the snapshots.
	/// Renderer2D drives it: Swap in Process (render thread idle), RunPass at the start of
	/// each render-thread frame (or a compute-only pass when the frame isn't drawn).
	struct ComputeRuntime
	{
		//Main thread.

		/// @brief Something for a pass: commands recorded, readbacks in flight or results to publish.
		static bool NeedsPass();
		/// @brief Render thread idle: hand the recorded commands to the next pass, publish the
		/// finished readbacks, count the pass. True when that pass has GPU work to do.
		static bool Swap();
		/// @brief Free every compute GL object on the render thread (and wait), before
		/// Renderer2D::Kill. Later Compute calls do nothing.
		static void Shutdown();
		/// @brief Compile a compute program (a GL context current). Logs the error and
		/// returns false when it doesn't compile or link.
		static bool CompileProgram(const String& source, const String& name, uint32_t& program, Vec3u& localSize);
		/// @brief Assets' shaders, so shutdown frees their programs.
		static void RegisterShader(ComputeShader* shader);
		/// @brief A hot reload: the render thread swaps the program in queue order.
		static void QueueShaderSwap(ComputeShader* shader, uint32_t program, Vec3u localSize);

		//Render thread.

		/// @brief Pick up finished readbacks, then run the commands Swap handed over. True when
		/// it ran any (the GPU profiler's "compute" stamp). CheckErrors (Renderer2D::SetGlErrorCheck,
		/// never in Distrib): glGetError after the uploads, each command and the end of the pass,
		/// logged with the command (a dispatch by its label and shader).
		template<bool CheckErrors = false>
		static bool RunPass();
		/// @brief Pick up the readbacks the GPU has finished (never waits). RunPass does it
		/// first; the renderer does it again at the end of its frame, after drawing, when this
		/// frame's copies are usually done: they're then published at the next Process.
		static void PollReadbacks();
		static void ShutdownThread();
		/// @brief One dispatch (a friend of ComputeDispatch and ComputeShader). False when skipped.
		static bool RunDispatch(const ComputeDispatch& dispatch);
		/// @brief The GL name of a compute texture, 0 when it doesn't exist (yet, or any more).
		/// What Material::SetTexture and the GPU particles' sim wind bind when they draw.
		static uint32_t TextureGL(uint32_t id);
		/// @brief A compute texture's GL name, size and format. False when it doesn't exist.
		static bool TextureInfo(uint32_t id, uint32_t& gl, uint32_t& width, uint32_t& height, ComputeFormat& format);
		/// @brief The GL name of an offscreen layer's colour texture, 0 when the layer isn't
		/// an offscreen one (ComputeDispatch::Layer).
		static uint32_t LayerTextureGL(LayerID layer);
		/// @brief ComputeDebug.cpp: frees the debug views' GL objects (from ShutdownThread).
		static void ShutdownDebugThread();
	};
}
