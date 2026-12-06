#pragma once

#include <cstdint>

namespace SandCastle
{
	/// @brief How a quad material's sprites blend into their layer (RenderOptions::SetBlend).
	/// Like GpuParticleBlend's first two. Alpha is the default and today's behaviour.
	enum class BlendMode : uint8_t
	{
		Alpha,    // straight alpha (over): sprites occlude what's behind them
		Additive, // target += colour * alpha: light sums (a glow brightens what's behind it, the
		          // layers below included); dense overlap clamps to white
	};

	/// @brief Per-material GL pipeline state: depth test, and for quad materials the blend mode.
	/// The material binds its options before each draw to ensure consistent state.
	class RenderOptions
	{
	public:
		//todo stencil
		RenderOptions();
		/// @brief Apply the options to the current GL state (depth test; the blend mode is
		/// applied by the renderer's quad batches only, never by a layer composite).
		void Bind();
		/// @brief Toggle depth testing for this material.
		void SetDepthTest(bool active);
		/// @brief How this material's sprites blend into their layer (quad materials; a layer
		/// or post-process material ignores it). Default BlendMode::Alpha.
		/// Any non-Alpha mode: the layer's alpha is left as it is, so composited the colour
		/// adds to the layers below too; no depth is written (with the depth test on, sprites
		/// in front still hide it); and on each layer these batches are drawn after the
		/// Alpha ones. Set it at setup, before the material draws (read by the render thread).
		void SetBlend(BlendMode blend);
		BlendMode GetBlend() const;
		/// @brief Engine-side stable id (assigned once on creation).
		uint32_t GetID();
		bool GetDepthTest();
	private:
		bool m_depthTest = true;
		BlendMode m_blend = BlendMode::Alpha;
	};
}
