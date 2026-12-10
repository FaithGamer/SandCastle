#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>
#include "SandCastle/Core/std_macros.h"
#include "SandCastle/Core/Vec.h"
#include "SandCastle/Render/ComputeShader.h"
#include "SandCastle/Render/Layer.h"

/// @file Compute.h
/// @brief GPU compute for game simulations (grids: air, heat, fire...): buffers and storage
/// textures as handles, uploads, dispatches of `.comp` shaders and asynchronous, tagged
/// readbacks. Everything is recorded on the calling thread and run by the render thread, in
/// the order recorded, at the start of the next frame, before any drawing. Dispatches can
/// also sample offscreen layers (ComputeDispatch::Layer), as the previous frame drew them,
/// and write or sample an engine Texture in place (ComputeDispatch::Image / Sampler with a
/// Texture*), e.g. paint a sprite atlas page that the sprite batcher then draws.
/// See docs/RENDERING.md#compute. No GL type in this header.

namespace SandCastle
{
	class Texture;

	/// @brief Texel format of a compute texture. Data given to Compute::WriteTexture and read
	/// back by Compute::ReadTexture is tightly packed, row 0 = the BOTTOM row, in the format's
	/// client type: 32-bit floats per channel for every float format (16F ones included: they
	/// are converted), int32 for R32I, uint32 for R32UI, 4 bytes per texel for RGBA8.
	/// The GLSL image qualifier is the name in lower case (r32f, rg16f, rgba8, r32i...).
	enum class ComputeFormat : uint8_t
	{
		R32F, RG32F, RGBA32F,
		R16F, RG16F, RGBA16F,
		R32I, R32UI,
		RGBA8
	};

	/// @brief How a dispatch uses a texture bound as an image (must match the GLSL's
	/// readonly / writeonly qualifier, or be ReadWrite).
	enum class ComputeAccess : uint8_t { Read, Write, ReadWrite };

	/// @brief How a texture is filtered when a dispatch samples it (ComputeDispatch::Sampler).
	/// Integer formats are always Nearest. Edges clamp.
	enum class ComputeFilter : uint8_t { Nearest, Linear };

	/// @brief A GPU buffer (an SSBO in GLSL). Made by Compute::CreateBuffer; 0 = none.
	struct ComputeBuffer
	{
		uint32_t id = 0;
		bool IsValid() const { return id != 0; }
		bool operator==(const ComputeBuffer& other) const { return id == other.id; }
	};

	/// @brief A storage texture (an image2D or sampler2D in GLSL). Made by
	/// Compute::CreateTexture; 0 = none.
	struct ComputeTexture
	{
		uint32_t id = 0;
		bool IsValid() const { return id != 0; }
		bool operator==(const ComputeTexture& other) const { return id == other.id; }
	};

	/// @brief The newest finished readback of a buffer or texture (Compute::GetReadback).
	/// Stable until the next Renderer2D::Process (the end of the frame): readers, jobs
	/// included, may keep the pointer and read the data until then, never after.
	struct ComputeReadback
	{
		/// @brief The bytes read: a buffer's range, or a texture's rect (the whole texture, or
		/// the rect given to Compute::ReadTexture) in its format's client type (see
		/// ComputeFormat), tightly packed, the rect's bottom row first.
		const void* data = nullptr;
		size_t bytes = 0;
		/// @brief The tag the game gave Compute::ReadBuffer / ReadTexture (e.g. the step number
		/// and the grid's revision), to know exactly which state this is.
		uint64_t tag = 0;
		/// @brief The compute pass the copy ran in (Compute::GetFrame when it was asked):
		/// Compute::GetFrame() - frame is how many passes old it is (usually 2 or 3).
		uint64_t frame = 0;
		/// @brief For a texture: the size of what was read (the whole texture's, or the rect's)
		/// and the format. 0 x 0 for a buffer.
		uint32_t width = 0;
		uint32_t height = 0;
		ComputeFormat format = ComputeFormat::R32F;
		/// @brief For a texture: the read rect's bottom-left texel in the texture (0, 0 for a
		/// whole texture). Texel (x + i, y + j) of the texture is (i, j) of the data.
		uint32_t x = 0;
		uint32_t y = 0;

		/// @brief The data as an array of T, and how many T it holds.
		template<class T> const T* As() const { return static_cast<const T*>(data); }
		template<class T> size_t Count() const { return bytes / sizeof(T); }
	};

	/// @brief One compute dispatch: the shader, the work group count, the resources it binds
	/// and its uniforms. Build it, then hand it to Compute::Dispatch (copied at once):
	///   Compute::Dispatch(ComputeDispatch(shader).Threads(w, h)
	///       .Image(0, velocity, ComputeAccess::ReadWrite).Buffer(1, sources).Set("uDt", dt));
	/// Slots are the GLSL `layout(binding = N)` numbers: buffers and images and samplers each
	/// have their own (GL guarantees at least 8 of each in compute).
	class ComputeDispatch
	{
	public:
		explicit ComputeDispatch(ComputeShader* shader) : m_shader(shader) {}

		/// @brief Dispatch exactly x * y * z work groups.
		ComputeDispatch& Groups(uint32_t x, uint32_t y = 1, uint32_t z = 1);
		/// @brief Dispatch enough work groups to cover x * y * z invocations (rounded up to the
		/// shader's local size: guard the edges in the GLSL). The default is 1 x 1 x 1 groups.
		ComputeDispatch& Threads(uint32_t x, uint32_t y = 1, uint32_t z = 1);
		/// @brief An indirect dispatch: the work group counts are read on the GPU, when the
		/// dispatch runs, from `buffer` at byte `offset`: three uint32 (x, y, z) in a row, as
		/// `uint x, y, z;` in a GLSL buffer block (glDispatchComputeIndirect). Use it when only
		/// the GPU knows how much work there is (a live particle count): an earlier dispatch in
		/// the same frame writes the counts (e.g. (count + 63) / 64, 1, 1), this one runs on
		/// them, no readback, no stall. A barrier for command reads (GL_COMMAND_BARRIER_BIT) is
		/// put before it, so the writer may even use NoBarrier. `offset` must be a multiple of
		/// 4, and offset + 12 fit the buffer: else Compute::Dispatch logs an error and records
		/// nothing. Counts of 0 run nothing; counts past GL_MAX_COMPUTE_WORK_GROUP_COUNT are
		/// undefined (guard them in the writer). The shader's local size is NOT applied: the
		/// buffer holds groups, not threads. Replaces Groups / Threads (the last one set wins).
		/// The buffer may also be bound to the same dispatch (Buffer) to read the count back.
		/// Labels and the GPU profiler work as for any dispatch.
		ComputeDispatch& Indirect(ComputeBuffer buffer, size_t offset = 0);

		/// @brief Bind a buffer to SSBO `binding`.
		ComputeDispatch& Buffer(uint32_t binding, ComputeBuffer buffer);
		/// @brief Bind a texture to image unit `unit` (imageLoad / imageStore).
		ComputeDispatch& Image(uint32_t unit, ComputeTexture texture, ComputeAccess access = ComputeAccess::ReadWrite);
		/// @brief Bind a texture to texture unit `unit` for sampling (texture / texelFetch),
		/// filtered as it was created. Units are reset after the compute pass.
		ComputeDispatch& Sampler(uint32_t unit, ComputeTexture texture);
		/// @brief Bind an engine Texture (a sprite's atlas page, a loaded image, an empty
		/// Texture(w, h)...) to image unit `unit`, in place, no copy: a
		/// `layout(rgba8) uniform image2D` in the GLSL (imageLoad / imageStore, 0..1 RGBA, row 0
		/// = the texture's first row as uploaded: GetPixels' row 0, UpdateRegion's y). What the
		/// dispatch writes is what the frame's sprites draw from that texture: the pass runs
		/// before drawing and ends with a barrier. A texture with mipmaps gets its chain
		/// regenerated after each dispatch that writes it (cheaper: mipmaps off on a page
		/// you paint). The Texture must live until the dispatch has run (the next frame);
		/// a texture without a GL id is an error (logged, the dispatch isn't recorded).
		/// An UpdateRegion done before the dispatch is recorded lands before it runs.
		/// See docs/RENDERING.md#textures-written-by-compute.
		ComputeDispatch& Image(uint32_t unit, const Texture* texture, ComputeAccess access = ComputeAccess::ReadWrite);
		/// @brief Bind an engine Texture to texture unit `unit` for sampling (a `sampler2D`,
		/// RGBA 0..1), with the texture's own filter and wrapping. Same rules as Image.
		ComputeDispatch& Sampler(uint32_t unit, const Texture* texture);
		/// @brief Bind an offscreen layer's colour (Renderer2D::AddOffscreenLayer) to texture
		/// unit `unit` for sampling: a `sampler2D` of RGBA8 texels, 0..1, premultiplied alpha
		/// as the layer was drawn, row 0 = the bottom; textureSize() gives its size.
		/// The dispatch sees the layer as the PREVIOUS frame drew it (compute runs before this
		/// frame draws): what the game pushed into the layer one update before the dispatch
		/// was recorded. A layer nothing drew into that frame reads 0 everywhere. See
		/// docs/RENDERING.md#offscreen-layers-in-compute. Not a visible layer, nor the window
		/// (0): the dispatch is skipped, with an error logged once.
		ComputeDispatch& Layer(uint32_t unit, LayerID layer, ComputeFilter filter = ComputeFilter::Nearest);

		/// @brief Set a uniform by name for this dispatch (the program keeps it until set again).
		/// A name the program doesn't have is warned about once.
		ComputeDispatch& Set(const String& name, float value);
		ComputeDispatch& Set(const String& name, int value);
		ComputeDispatch& Set(const String& name, uint32_t value);
		ComputeDispatch& Set(const String& name, Vec2f value);
		ComputeDispatch& Set(const String& name, Vec2i value);
		ComputeDispatch& Set(const String& name, Vec3f value);
		ComputeDispatch& Set(const String& name, Vec4f value);

		/// @brief Skip the memory barrier after this dispatch: only when the next dispatch
		/// doesn't read what this one wrote (independent passes). Uploads, readbacks and the
		/// drawing after the pass are always protected by a barrier of their own.
		ComputeDispatch& NoBarrier();

		/// @brief Time this dispatch on the GPU, in the profile's "compute <label>" section
		/// (Renderer2D::GetGpuProfile), e.g. "air" or "gas" to see each sim's cost apart.
		/// Dispatches sharing a label in a frame are summed; consecutive ones share one pair
		/// of timestamps. The section is part of "compute" (the whole pass, which stays) and
		/// marked GpuProfiler::Section::within. No label (the default) costs nothing.
		/// Measured outside Distrib builds only, like the rest of the profile.
		ComputeDispatch& Label(const String& label);

	private:
		friend class Compute;
		friend ComputeRuntime;

		enum class BindKind : uint8_t { Buffer, Image, Sampler, Layer, TextureImage, TextureSampler };
		struct Binding
		{
			BindKind kind = BindKind::Buffer;
			uint32_t slot = 0;
			uint32_t id = 0; //a LayerID for BindKind::Layer, the GL name for the Texture kinds
			ComputeAccess access = ComputeAccess::ReadWrite;
			ComputeFilter filter = ComputeFilter::Nearest; //BindKind::Layer
			const Texture* texture = nullptr; //the Texture kinds
		};
		static bool IsEngineTexture(BindKind kind) { return kind == BindKind::TextureImage || kind == BindKind::TextureSampler; }
		enum class UniformKind : uint8_t { Float, Int, UInt, Vec2f, Vec2i, Vec3f, Vec4f };
		struct Uniform
		{
			String name;
			UniformKind kind = UniformKind::Float;
			float f[4] = {};
			int32_t i[2] = {};
			uint32_t u = 0;
		};

		Uniform& AddUniform(const String& name, UniformKind kind);

		ComputeShader* m_shader = nullptr;
		Vec3u m_count = { 1, 1, 1 };
		bool m_threads = false;
		bool m_barrier = true;
		bool m_isIndirect = false; //Indirect: the group counts come from m_indirect
		uint32_t m_indirect = 0; //a ComputeBuffer id
		size_t m_indirectOffset = 0;
		String m_label;
		std::vector<Binding> m_bindings;
		std::vector<Uniform> m_uniforms;
	};

	/// @brief The GPU compute tool. Create buffers and textures, upload to them, dispatch
	/// `.comp` shaders over them and read results back, all as commands: recorded now (any
	/// thread, though the main thread is the usual one), run by the render thread in the
	/// order recorded, at the start of the next frame, before it draws. A frame the renderer
	/// doesn't draw (minimized window, no Camera::main) still runs a compute-only pass:
	/// nothing recorded is ever dropped.
	///
	/// Handles are made at once (the GL object comes in queue order, so record uploads and
	/// dispatches of a new handle right away). Uploads are copied when recorded. Readbacks
	/// never stall: a copy is queued on the GPU and picked up when it's done, usually 1 or 2
	/// frames later; GetReadback gives the newest finished one, with the game's tag.
	/// Writes are dense uploads; no float atomics are offered.
	///
	/// GL objects are labelled with their names (RenderDoc). The GPU profiler shows the pass
	/// as its "compute" section, and labelled dispatches (ComputeDispatch::Label) apart in
	/// "compute <label>" sections. Engine shutdown frees everything before the renderer goes.
	class Compute
	{
	public:
		/// @brief A GPU buffer of `bytes` bytes, zeroed. `name` labels it in RenderDoc.
		static ComputeBuffer CreateBuffer(size_t bytes, const String& name = "");
		/// @brief A width x height storage texture, zeroed. `filter` is used when a dispatch
		/// samples it. `name` labels it in RenderDoc.
		static ComputeTexture CreateTexture(uint32_t width, uint32_t height, ComputeFormat format,
			const String& name = "", ComputeFilter filter = ComputeFilter::Nearest);
		/// @brief Free it (in queue order: commands recorded before still run) and reset the
		/// handle. Its readback snapshot stays readable until the end of the frame.
		static void Destroy(ComputeBuffer& buffer);
		static void Destroy(ComputeTexture& texture);

		/// @brief Upload `bytes` bytes at `offset` into the buffer. Copied now.
		static void WriteBuffer(ComputeBuffer buffer, const void* data, size_t bytes, size_t offset = 0);
		/// @brief Upload the region (x, y, width, height), x/y from the bottom-left texel, from
		/// tightly packed texels in the format's client type (see ComputeFormat). Copied now.
		static void WriteTexture(ComputeTexture texture, const void* texels, uint32_t x, uint32_t y, uint32_t width, uint32_t height);
		/// @brief Upload the whole texture.
		static void WriteTexture(ComputeTexture texture, const void* texels);

		/// @brief Queue a dispatch (copied now). Skipped, with an error logged, when its shader
		/// isn't compiled or a resource it binds doesn't exist.
		static void Dispatch(const ComputeDispatch& dispatch);
		static void Dispatch(ComputeDispatch&& dispatch);

		/// @brief Copy `bytes` bytes at `offset` of the buffer back to the CPU (0 bytes = to the
		/// end), tagged with `tag`. Never stalls; see GetReadback.
		static void ReadBuffer(ComputeBuffer buffer, uint64_t tag, size_t offset = 0, size_t bytes = 0);
		/// @brief Copy the whole texture back to the CPU, tagged with `tag`.
		static void ReadTexture(ComputeTexture texture, uint64_t tag);
		/// @brief Copy only the rect (x, y, width, height) of the texture back, x/y from the
		/// bottom-left texel, tagged with `tag`: the readback holds just those texels, tightly
		/// packed (ComputeReadback::x / y / width / height say which). Costs what the rect's
		/// bytes do (a few rows of a big results texture). A rect outside the texture is an
		/// error (logged, nothing queued). Never stalls; see GetReadback.
		static void ReadTexture(ComputeTexture texture, uint64_t tag, uint32_t x, uint32_t y, uint32_t width, uint32_t height);
		/// @brief The newest finished readback of this buffer / texture, or nullptr before the
		/// first one is in. Snapshots change only in Renderer2D::Process: the pointer and its
		/// data stay valid until then (the end of the frame), for jobs too. Several readbacks
		/// of one handle in flight: the newest finished wins. Don't call it while Process runs.
		static const ComputeReadback* GetReadback(ComputeBuffer buffer);
		static const ComputeReadback* GetReadback(ComputeTexture texture);

		/// @brief The buffer's size in bytes (0 if it doesn't exist).
		static size_t GetBufferSize(ComputeBuffer buffer);
		/// @brief The texture's size in texels ({0, 0} if it doesn't exist).
		static Vec2u GetTextureSize(ComputeTexture texture);
		/// @brief Bytes per texel of a format's client type (see ComputeFormat).
		static size_t TexelBytes(ComputeFormat format);
		/// @brief The number of the compute pass what's recorded now will run in. It grows by
		/// one each frame the renderer runs a pass (every drawn frame; a frame not drawn only
		/// when compute has work). ComputeReadback::frame is this, for its copy.
		static uint64_t GetFrame();
		/// @brief Readbacks queued on the GPU and not picked up yet.
		static uint32_t ReadbacksInFlight();

		/// @brief Dev builds (SC_IMGUI): an ImGui view of a storage texture, drawn into the
		/// current ImGui window. Call it from System::OnImGui (the render thread), e.g.
		///   if (ImGui::Begin("Heat")) Compute::DebugView(heat); ImGui::End();
		/// It shows the texture as it is on the GPU this frame (after the compute pass): a
		/// channel (R, G, B, A, |RG|), or RG / RGB as colour, remapped from [min, max] through
		/// a gray, heat or signed (blue / white / red around 0) colour map, at a chosen
		/// zoom, bottom row at the bottom. Hovering shows the texel and, when the texture has
		/// a readback (Compute::ReadTexture), its value there and "Auto" fits the range to it.
		/// Settings are kept per texture (and `label`, to view one texture twice).
		/// Does nothing in Distrib builds.
		static void DebugView(ComputeTexture texture, const String& label = "");
	};
}
