#pragma once

#include <glad/glad.h>
#include <vector>
#include <deque>
#include <atomic>
#include "SandCastle/Core/std_macros.h"
#include "SandCastle/Core/Vec.h"
#include "SandCastle/Render/Color.h"
#include "SandCastle/Render/Compute.h"
#include "SandCastle/Render/Layer.h"
#include "SandCastle/Render/Rect.h"
#include "SandCastle/Render/RenderTarget.h"

namespace SandCastle
{
	class Shader;
	class Sprite;

	/// @brief Opaque handle to a GpuParticleSystem owned by Renderer2D.
	using GpuParticleSystemId = uint32_t;
	/// @brief Returned by CreateGpuParticleSystem on failure / used as a null handle.
	constexpr GpuParticleSystemId GpuParticleSystemInvalid = (GpuParticleSystemId)-1;

	/// @brief One particle to inject into a GpuParticleSystem (main-thread side).
	/// After spawn the CPU never touches it again: the GPU advances `pos` by
	/// `velocity`, and `velocity` by the system's gravity/drag, every frame. Color
	/// lerps colorStart -> colorEnd across [0, life]. `seed` is a free per-particle
	/// random the shaders may use. Positions/sizes are world units; angles degrees.
	struct GpuParticleSpawn
	{
		Vec3f pos = { 0.f, 0.f, 0.f };
		Vec2f velocity = { 0.f, 0.f };
		float life = 1.f;             // seconds; <= 0 spawns nothing
		float sizeStart = 1.f;        // world-space quad size at spawn
		float sizeEnd = 1.f;          // world-space quad size at death (lerped via the system's sizeEase)
		float rotation = 0.f;         // degrees
		float rotationSpeed = 0.f;    // degrees / second
		float seed = 0.f;             // free per-particle random (jitter phase, etc.)
		Color colorStart = Color(255, 255, 255, 255);
		Color colorEnd = Color(255, 255, 255, 0);
	};

	/// @brief How a GpuParticleSystem's particles blend into their layer.
	enum class GpuParticleBlend
	{
		Alpha,        // straight alpha (over): particles occlude, no glow, no white-out
		Additive,     // dst += srcAlpha*src: light SUMS; dense overlap clamps hard to white (harsh glow)
		SoftAdditive, // additive that rolls off toward white (dst *= 1-src as it brightens) instead of
		              // clamping — keeps the fiery colour in dense regions. Best for fire / embers / glow.
	};

	/// @brief Easing applied to a particle's size as it lerps sizeStart -> sizeEnd over its life.
	enum class GpuParticleSizeEase
	{
		Linear,   // constant rate
		QuadIn,   // slow then fast (t*t)
		QuadOut,  // fast then slow (1-(1-t)^2)
	};

	/// @brief Creation parameters for a GpuParticleSystem.
	struct GpuParticleSystemDesc
	{
		uint32_t capacity = 8192;       // max concurrent particles (ring-allocated)
		LayerID layer = 0;              // render layer the particles composite onto (use a real layer >= 1)
		const Sprite* sprite = nullptr; // atlas region + texture shared by every particle
		Vec2f gravity = { 0.f, 0.f };   // world units / s^2 added to velocity each second
		float drag = 0.f;               // per-second velocity damping (0 = none)
		GpuParticleBlend blend = GpuParticleBlend::Alpha;        // how particles composite (see GpuParticleBlend)
		GpuParticleSizeEase sizeEase = GpuParticleSizeEase::Linear; // easing for the sizeStart->sizeEnd lerp
		float jitterAmplitude = 0.f;    // world units of perpendicular wobble (0 = none)
		float jitterFrequency = 0.f;    // wobble speed in radians/second
		float windFactor = 1.f;         // multiplies the wind texture's velocity (see GpuParticleSystem::SetWind)
	};

	/// @brief The GLSL programs shared by every GpuParticleSystem. Compiled once,
	/// lazily, on the render thread the first time a system is created (so games that
	/// never use GPU particles pay nothing). Owned by Renderer2D.
	struct GpuParticleShaders
	{
		Shader* update = nullptr;   // transform-feedback simulation program
		Shader* render = nullptr;   // instanced camera-facing quads, one instance per particle slot (#73)
		GLint uDt = -1, uGravity = -1, uDrag = -1;            // update-program uniforms
		GLint uAtlas = -1, uTexture = -1;                     // render-program uniforms
		GLint uSizeEase = -1, uJitterAmp = -1, uJitterFreq = -1; // render-program uniforms
		// The update program with wind sampling, used only by pools that have a wind
		// texture. Compiled lazily (CompileWindShader) the first time one draws.
		Shader* updateWind = nullptr;
		GLint wDt = -1, wGravity = -1, wDrag = -1;             // its copies of the update uniforms
		GLint wTexture = -1, wRect = -1, wFactor = -1;         // wind sampler, rect, factor
		// The render program before #73: points expanded into quads by a geometry shader.
		// Only for measuring (GpuParticleSystem::SetGeometryShader); compiled lazily
		// (CompileGeometryShader) the first frame the switch is on.
		Shader* renderGs = nullptr;
		GLint gAtlas = -1, gTexture = -1, gSizeEase = -1, gJitterAmp = -1, gJitterFreq = -1; // its uniforms
		GLuint sceneBinding = 0;   // the scene UBO's binding point (for the lazily compiled programs)
		bool ready = false;
	};

	/// @brief A GPU-resident particle pool simulated with transform feedback.
	///
	/// Particle state (position, velocity, age, life, colors) lives entirely in two
	/// ping-pong VBOs. Each frame the GPU advances every particle in an update pass
	/// (vertex shader + transform feedback, rasterizer discarded) and draws the
	/// survivors as camera-facing quads in a render pass: one instance of a 4-vertex
	/// triangle strip per particle slot, the vertex shader reading the slot's state as
	/// instanced attributes (#73; dead slots become a degenerate quad, culled). Before
	/// #73 a geometry shader expanded each point into its quad: slow on AMD GPUs such
	/// as the Steam Deck's (SetGeometryShader brings it back, for measuring). The CPU only injects spawns (ring-allocated into the buffer) and never
	/// reads or writes per-particle state afterwards -- so there are no ECS entities
	/// and no global particle cap. Purely cosmetic: no CPU readback, no per-particle
	/// destroy callbacks.
	///
	/// Both passes cover only the pool's live span: the ring slots from the oldest
	/// spawn that may still be alive up to the newest. Spawns are written in ring
	/// order, so every live particle is in it; the CPU keeps each frame's spawns as a
	/// batch with the time its longest-lived particle dies, and drops the oldest
	/// batches once that time is past (plus a margin covering the rounding of the
	/// GPU's float ages). So a pool costs about its live count: with one life for all
	/// its particles the span is the live count exactly, with mixed lives it is the
	/// slots spawned since the oldest live one (never more than the capacity). Slots
	/// outside the span are neither updated nor drawn; a wrapped span is drawn in slot
	/// order, as the whole buffer was, so overlapping particles blend as before. Once
	/// every batch is dead the pool is neither updated nor drawn until the next spawn.
	/// A frame where no time passes (dt 0, the game paused) skips the update pass,
	/// which would only copy every slot. SetLiveSpan(false) goes back to covering the
	/// whole capacity (for measuring the difference).
	///
	/// Wind (optional, SetWind): a 2D velocity texture over a world-space rect. Each
	/// update step a particle inside the rect moves by the texture's velocity there
	/// times the pool's wind factor, on top of its own velocity (advection: the wind
	/// carries it, it doesn't change its velocity). Outside the rect it gets no wind.
	/// A pool with no wind texture runs the exact same program as before wind existed.
	///
	/// Created and owned by Renderer2D. Every GL method runs on the render thread;
	/// Emit()/SwapSpawns()/DropSpawns() are the only main-thread entry points and use a
	/// double-buffered spawn queue drained on the render thread (same pattern as the
	/// quad RenderQueue), so no locking is needed.
	class GpuParticleSystem
	{
	public:
		GpuParticleSystem(const GpuParticleSystemDesc& desc);

		/// @brief Compile the shared update/render programs (render thread). Returns a
		/// fully-populated GpuParticleShaders (uniform locations cached, scene UBO bound).
		static GpuParticleShaders CompileShaders(GLuint sceneUniformBinding);
		/// @brief Compile the wind variant of the update program into `shaders` (render
		/// thread), if it isn't yet. Called the first time a pool with wind updates.
		static void CompileWindShader(GpuParticleShaders& shaders);
		/// @brief Compile the geometry-shader render program (before #73) into `shaders`
		/// (render thread), if it isn't yet. Called the first frame SetGeometryShader is on.
		static void CompileGeometryShader(GpuParticleShaders& shaders);

		// ---- main thread ----
		/// @brief Queue a particle for the next frame. Cheap; thread-safe vs the render thread.
		void Emit(const GpuParticleSpawn& spawn);
		/// @brief Flip the double-buffered spawn queue. Called by Renderer2D::Process while the render thread is idle.
		void SwapSpawns();
		/// @brief Discard the spawns queued since the last flip. Called by Renderer2D::Process for a frame it doesn't draw.
		void DropSpawns();
		LayerID GetLayer() const { return m_layer; }
		uint32_t GetCapacity() const { return m_capacity; }

		/// @brief Every pool's update and draw cover only its live span (on, the default) or
		/// the whole capacity, as before #72 (off: kept for measuring the difference,
		/// Tests/src/WeakGpuBench.h). Same particles and the same picture either way. Any
		/// thread; read by the render thread each frame.
		static void SetLiveSpan(bool on);
		/// @brief True when the pools cover only their live span (SetLiveSpan).
		static bool IsLiveSpanOn();
		/// @brief Every pool draws its particles as instanced quads (off, the default, #73)
		/// or, as before #73, as points a geometry shader expands into quads (on: kept for
		/// measuring the difference, Tests/src/WeakGpuBench.h; its program is compiled the
		/// first frame it's on). The same picture either way. Any thread; read by the render
		/// thread each frame.
		static void SetGeometryShader(bool on);
		/// @brief True when the pools draw through the geometry shader (SetGeometryShader).
		static bool IsGeometryShaderOn();

		// Live tweaks (main thread). These members are read by the render thread each
		// frame; the writes are unsynchronised on purpose — fine for debug/tuning (a
		// torn vec2 gravity is at worst one cosmetically-off frame).
		void SetGravity(const Vec2f& gravity) { m_gravity = gravity; }
		void SetDrag(float drag) { m_drag = drag; }
		void SetBlend(GpuParticleBlend blend) { m_blend = blend; }
		void SetSizeEase(GpuParticleSizeEase ease) { m_sizeEase = ease; }
		void SetJitter(float amplitude, float frequency) { m_jitterAmp = amplitude; m_jitterFreq = frequency; }
		void SetWindFactor(float factor) { m_windFactor = factor; }

		/// @brief Give the pool a wind texture, or replace it (main thread; any rate, e.g.
		/// each air tick). `velocities` is width*height RG pairs of floats, the velocity in
		/// world units/s, row by row from the BOTTOM row (lowest Y) up, left to right:
		/// texel (x, y) at velocities[2 * (y * width + x)]. It is copied, so the caller's
		/// buffer can change right after. The grid covers `worldRect` (Y+ up: top is its
		/// larger Y): texel (x, y) is the velocity at the centre of cell (x, y) of the rect
		/// cut into width x height cells, sampled with linear filtering between centres
		/// (and the edge cell's value in the half cell along the rect's edges). Uploaded by
		/// the render thread at the next drawn frame: the latest call before it wins.
		/// A null `velocities` or a zero size clears the wind (ClearWind).
		void SetWind(const Rect& worldRect, const float* velocities, uint32_t width, uint32_t height);
		/// @brief Take the wind straight from a compute storage texture (a GPU air sim), with
		/// no CPU round trip (main thread). The texture's R and G channels are the velocity in
		/// world units/s, texel (x, y) from the bottom-left, covering `worldRect` exactly as
		/// SetWind's grid does; create it with ComputeFilter::Linear for SetWind's gliding
		/// (Nearest steps from cell to cell). Read each update step, after the frame's compute
		/// pass: particles ride what this frame's dispatches wrote. Replaces a SetWind texture
		/// (and the other way round); a destroyed texture gives no wind. Applied at the next
		/// drawn frame. An invalid handle or an empty rect clears the wind.
		void SetWindTexture(const Rect& worldRect, ComputeTexture texture);
		/// @brief Remove the pool's wind texture (main thread): it moves as it did without one.
		void ClearWind();

		// ---- render thread ----
		void InitGL();                                                 // allocate buffers/VAOs (zeroed => all slots dead)
		void ApplySpawns();                                            // upload drained spawns (and a new wind texture) into the current state
		bool HasWind() const { return m_windOn; }                      // a wind texture is uploaded (render thread)
		void Update(const GpuParticleShaders& shaders, float dt);      // transform-feedback simulation step
		bool HasLiveParticles() const;                                 // false once every particle spawned so far is dead
		uint32_t GetLiveSpan() const { return m_span; }                // slots the passes cover (render thread)
		void Render(const GpuParticleShaders& shaders);                // draw into the bound framebuffer (Renderer2D binds the layer)
		void DestroyGL();

	private:
		// Matches the interleaved attribute layout consumed by both programs:
		// 5 * vec4, tightly packed (80 bytes). Order is load-bearing.
		struct GpuParticle
		{
			Vec4f posAge;       // pos.xyz, age
			Vec4f velLifeSize;  // vel.xy, life, size
			Vec4f colorStart;   // rgba 0..1
			Vec4f colorEnd;     // rgba 0..1
			Vec4f rot;          // rotation(deg), rotationSpeed(deg/s), seed, sizeEnd
		};

		uint32_t m_capacity;
		LayerID m_layer;
		GLuint m_textureID = 0;
		Vec4f m_atlas = { 0.f, 0.f, 1.f, 1.f }; // (uMin, vMin, uMax, vMax)
		Vec2f m_gravity = { 0.f, 0.f };
		float m_drag = 0.f;
		GpuParticleBlend m_blend = GpuParticleBlend::Alpha;
		GpuParticleSizeEase m_sizeEase = GpuParticleSizeEase::Linear;
		float m_jitterAmp = 0.f;
		float m_jitterFreq = 0.f;
		float m_windFactor = 1.f;

		GLuint m_vbo[2] = { 0, 0 };
		GLuint m_vao[2] = { 0, 0 };     // per-vertex layout: the update pass (and the geometry-shader draw)
		GLuint m_drawVao[2] = { 0, 0 }; // the same buffers, one particle per instance: the draw (#73)
		int m_front = 0;        // index of the buffer holding the current state
		uint32_t m_cursor = 0;  // ring write head for spawns
		bool m_glReady = false;
		double m_clock = 0.;       // seconds simulated so far (the sum of every Update's dt)
		double m_lastDeath = -1.;  // latest m_clock at which a particle spawned so far dies
		uint64_t m_steps = 0;      // simulation steps since the pool was last idle
		float m_longestLife = 0.f; // longest life spawned since the pool was last idle

		// Live span (render thread): one batch per frame's spawns, oldest first, each with
		// its slot count and the clock time its longest-lived particle dies. The span is
		// the batches' slots, ending at m_cursor (capped at the capacity).
		struct SpawnBatch
		{
			uint32_t count;
			double death;
		};
		std::deque<SpawnBatch> m_batches;
		uint32_t m_batchSlots = 0; // sum of m_batches' counts (may pass the capacity)
		uint32_t m_span = 0;       // min(m_batchSlots, m_capacity)
		void PruneBatches();       // drop the dead batches and the overwritten ones
		double RoundingMargin() const;
		// The span as at most two slot ranges, in slot order (first, count); returns how many.
		int SpanRanges(uint32_t first[2], uint32_t count[2]) const;

		// Double-buffered spawn queue: Emit() writes the back buffer, the render
		// thread drains the front in ApplySpawns(), SwapSpawns() flips them, and
		// DropSpawns() empties the back for a frame that isn't drawn.
		std::vector<GpuParticle> m_spawns[2];
		std::atomic<int> m_spawnCurrent{ 0 };

		// Wind: SetWind/ClearWind fill m_windBack (main thread); SwapSpawns, while the
		// render thread is idle, swaps a pending one into m_windFront; ApplySpawns
		// uploads it (render thread). A frame that isn't drawn keeps the pending wind.
		struct WindData
		{
			bool pending = false;     // set since the last swap / upload
			bool on = false;          // false: clear the wind
			Rect rect;
			uint32_t width = 0, height = 0;
			std::vector<float> velocities; // RG pairs, bottom row first
			uint32_t sim = 0;              // a compute texture's id (SetWindTexture), else 0
		};
		WindData m_windBack;
		WindData m_windFront;
		GLuint m_windTexture = 0;
		uint32_t m_windTexW = 0, m_windTexH = 0;
		Vec4f m_windRect = { 0.f, 0.f, 1.f, 1.f }; // (left, bottom, 1/width, 1/height)
		bool m_windOn = false;
		uint32_t m_windSim = 0;   // the compute texture the wind reads (0: m_windTexture)
	};
}
