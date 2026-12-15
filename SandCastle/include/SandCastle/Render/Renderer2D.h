#pragma once

#include <unordered_map>
#include "SandCastle/Core/std_macros.h"
#include "SandCastle/Core/Vec.h"
#include "SandCastle/Render/Buffer.h"
#include "SandCastle/Render/VertexArray.h"
#include "SandCastle/Render/Camera.h"
#include "SandCastle/Render/Texture.h"
#include "SandCastle/Render/Compute.h"
#include "SandCastle/Render/Sprite.h"
#include "SandCastle/Render/Transform.h"
#include "SandCastle/Render/RenderTarget.h"
#include "SandCastle/Internal/Singleton.h"
#include "SandCastle/Render/LineRenderer.h"
#include "SandCastle/Render/WireRender.h"
#include "SandCastle/Render/QuadRenderData.h"
#include "SandCastle/Render/Material.h"
#include "SandCastle/Core/Worker.h"
#include "SandCastle/Render/Layer.h"
#include "SandCastle/Render/GpuParticleSystem.h"
#include "SandCastle/Render/GpuProfiler.h"

#define MAX_TEXTURE_INDEX 16 //gl 3.3 can't batch more than 16 textures in one draw call
#define MAX_LAYERS 32
#define MAX_OFF_LAYERS 15 //1 must be kept for the currently draw layer

namespace SandCastle
{
	class SpriteRender;
	class RenderTarget;
	class RenderTexture;
	class Shader;
	struct ComputeRuntime;

	struct QuadData
	{
		Vec3f vertexPos = { 0, 0, 0 };
		Vec2f uv = { 0, 0 };
		Vec4f color = { 1, 1, 1, 1 };
		float texIndex = 0;
		//Top-left corner of the quad's atlas UV rect (QuadRenderData::uvs.xy),
		//constant over the 4 corners. `uv` interpolates the origin away, so a
		//fragment shader that needs FRAME-LOCAL coordinates (procedural detail
		//welded to the same sprite pixels across animation frames) can only get
		//it from here: px = (vTexCoords - iUvMin) * textureSize(...).
		//Attribute location 4, declared last so 0-3 keep their meaning; a shader
		//that doesn't declare it simply ignores it.
		//MEANINGLESS FOR UNTEXTURED QUADS (QuadRenderData::type == 0): `uvs` is a
		//colour there, so DrawQuad writes zero rather than a UV.
		Vec2f uvMin = { 0, 0 };
	};
	/// @brief What an art layer (Renderer2D::AddArtLayer) does when the camera's pxZoom goes
	/// below 1 (zoomed out). Set with Renderer2D::SetArtLayerUnzoom.
	enum class ArtUnzoom
	{
		/// @brief Default. One layer pixel per world unit: the layer grows to
		/// `art rows / pxZoom` (360 rows at 1080p: 540 at pxZoom 2/3, 1674 at 0.215), so no
		/// texel is dropped when drawing into it. Once that is taller than the window, the
		/// composite averages every layer pixel a screen pixel covers (box downsample):
		/// thin lines fade instead of vanishing, and outlines don't flicker as the camera pans.
		Smooth,
		/// @brief Like Smooth, but composited with nearest sampling: crisp, though past one
		/// layer pixel per screen pixel some rows are skipped on screen.
		Sharp,
		/// @brief The layer keeps the art resolution at any zoom (before #43): below pxZoom 1
		/// several world units share one layer pixel and texels are dropped.
		Fixed
	};
	struct RenderLayer
	{
		std::string name = "RenderLayerDefault";
		LayerID index = 0;
		sptr<RenderTarget> target = nullptr;
		Material* material = nullptr;
		sptr<VertexArray> vertexArray;
		unsigned int height = 0;
		//AddArtLayer: the height follows the camera's art resolution (set each Begin).
		bool followArt = false;
		//AddArtLayer: what it does below pxZoom 1 (SetArtLayerUnzoom).
		ArtUnzoom artUnzoom = ArtUnzoom::Smooth;
		//ArtUnzoom::Smooth, while the layer is taller than the window: its box-downsampled
		//copy at window size, composited in its place. Made on first use.
		sptr<RenderTexture> downTarget = nullptr;
		//downTarget holds this frame's downsample: the composite samples it.
		bool downsampled = false;
		//Something was drawn into the layer this frame (it gets composited).
		bool active = false;
		//The target holds nothing: cleared and not drawn into since. Layers are cleared
		//on their first draw of the frame (Renderer2D::BindLayerTarget), not every frame.
		bool cleared = false;
		bool offscreen = false;
		//When a post-process chain is active, layers flagged here are NOT fed
		//through it: they composite straight onto the window after the chain, so
		//they sit crisp on top of the post-processed scene (e.g. UI/HUD).
		bool excludeFromPost = false;
		//BindLayerBelow: the sampler slot the frame composited so far is copied to before
		//this layer's composite. 0 = none.
		uint32_t belowSlot = 0;
		//AddOffscreenLayer with a size: the target keeps it (even-floored) through window
		//resizes. {0, 0} = window-sized.
		Vec2u fixedSize = { 0, 0 };
	};
	class RenderQueue
	{
	public:
		RenderQueue()
		{
			for (int i = 0; i < MAX_LAYERS; i++)
			{
				zsort[i] = true;
			}
		}
		inline void Swap()
		{
			_current = _current == 1 ? 0 : 1;
		}
		inline void Push(QuadRenderData&& data)
		{
			_queues[!_current][data.layerID].emplace_back(std::move(data));
		}
		inline void Clear()
		{
			for (LayerID layer = 0; layer < (LayerID)MAX_LAYERS; layer++)
			{
				_queues[_current][layer].clear();
			}
		}
		//Empty the side Push writes, for a frame Process won't draw. Safe while the render
		//thread draws the last frame: it only ever reads the other side.
		inline void DropPending()
		{
			for (LayerID layer = 0; layer < (LayerID)MAX_LAYERS; layer++)
			{
				_queues[!_current][layer].clear();
			}
		}
		inline void Sort()
		{
			auto& queues = _queues[_current];

			for (LayerID layer = 0; layer < (LayerID)MAX_LAYERS; layer++)
			{
				if (!zsort[layer])
					continue;
				auto& q = queues[layer];
				if (q.empty())
					continue;
				if (q.size() > 1)
				{
					std::sort(q.begin(), q.end(),
						[](const QuadRenderData& a, const QuadRenderData& b) noexcept {
							return a.pos.z > b.pos.z;
						});
				}
			}
		}
		std::unordered_map<LayerID, bool> zsort;
		WorkerThread thread;
		inline std::vector<QuadRenderData>& Get(size_t layer)
		{
			return _queues[_current][layer];
		}
	private:
		int _layerMax[2]{ 0, 0 };
		std::atomic<size_t> _current = 0;
		std::vector<QuadRenderData> _queues[2][MAX_LAYERS];
	};
	struct OffscreenRenderLayer
	{
		sptr<RenderTexture> target = nullptr;
		uint32_t textureUnit = 1;
		LayerID index = 1;
	};
	struct QuadBatch
	{
		//Two distinct states, don't merge them:
		//  registered = this (layer, material) pair exists and may receive quads,
		//               so `material` and `layer` below are valid. Set when the
		//               material is created (or the layer added).
		//  allocated  = its vertex buffers actually exist. Only set on the FIRST
		//               quad the pair ever receives (Renderer2D::DrawQuad), because
		//               a batch costs m_maxVertices * sizeof(QuadData) on the GPU
		//               plus the same again on the CPU and most pairs never draw.
		//StartBatch / Flush skip anything not allocated.
		bool registered = false;
		bool allocated = false;
		sptr<VertexArray> vertexArray;
		sptr<VertexBuffer> quadBuffer;

		uint32_t quadCount = 0;
		uint32_t indexCount = 0;
		QuadData* quadBase = nullptr;
		QuadData* quadPtr = nullptr;

		GLuint textureSlots[MAX_TEXTURE_INDEX];
		uint32_t textureSlotIndex = 1;

		RenderLayer layer;
		Material* material;
	};
	/// @brief Threaded 2D batched renderer.
	/// Quads are pushed via PushQuad (or by SpriteRenderSystem/LineRendererSystem),
	/// sorted per-layer, batched per material/texture, and submitted from a
	/// dedicated render thread. Visible and offscreen layers (e.g. for normal maps or
	/// post-processing) share ONE budget of MAX_LAYERS and one index space, of which
	/// offscreen ones may take at most MAX_OFF_LAYERS. Layer 0 is the window itself.
	class Renderer2D : public Singleton<Renderer2D>
	{
	public:
		/// @brief Per-frame counters exposed for debug overlays.
		struct Statistics
		{
			uint32_t drawCalls = 0;
			uint32_t quadCount = 0;
		};

		/// @brief Initialize GL state and the render thread. Called by Engine::Init().
		void Init();
		/// @brief Hook called once Assets have been loaded so the renderer can pick up its default shaders/materials.
		void PostAssetInit();

		~Renderer2D();
		/// @brief Replace the current render target (Window or RenderTexture).
		void SetRenderTarget(sptr<RenderTarget> target);
		/// @brief Create a Material owned by the renderer. `layer=true` marks it as a per-layer compositing material.
		static Material* CreateMaterial(Shader* shader, bool layer = false);
		/// @brief Create a sub-texture sharing GPU memory with `source` over the given region. Thread-safe with the render thread.
		static Texture* CreateSubTexture(const Texture* source, Rect region);

		/// @brief Push a quad to be rendered at the next Process(). Thread-safe.
		/// Dropped if that frame isn't drawn (minimized window, no camera).
		inline void PushQuad(QuadRenderData&& quad)
		{
			m_queue.Push(std::move(quad));
		}

		/// @brief Create a GPU-resident particle pool (transform-feedback simulated,
		/// geometry-shader expanded). Particles never become ECS entities and don't
		/// count against ParticleSystem's limit. Blocks until the render thread has
		/// allocated the GL buffers. Returns a handle for Emit/Destroy. The pool
		/// renders onto desc.layer (use a real layer >= 1); see GpuParticleSystem.h.
		static GpuParticleSystemId CreateGpuParticleSystem(const GpuParticleSystemDesc& desc);
		/// @brief Queue one particle into a GPU pool for the next frame. Cheap; main-thread only.
		/// Dropped if that frame isn't drawn (minimized window, no camera).
		static void EmitGpuParticle(GpuParticleSystemId id, const GpuParticleSpawn& spawn);
		/// @brief Show or hide the red "N errors, see logfile.txt" in the window's top-right corner
		/// (Debug and Release; Distrib never draws it). Default shown. Hidden: nothing is drawn, the
		/// count (Log::ErrorCount) and the log stay. Also EngineSettings::showErrorCount.
		static void SetErrorCountShown(bool shown);
		/// @brief Whether the on-screen error count is shown (see SetErrorCountShown).
		static bool IsErrorCountShown();
		/// @brief Dev check for GL errors, off by default (Debug and Release; Distrib compiles it out
		/// and this does nothing there). On: the render thread reads glGetError after each phase of
		/// the frame (queued render-thread work, each compute command, the clear, the sprite batches,
		/// the GPU particles, the layers, the post passes, ImGui, the cursor, the swap) and logs each
		/// distinct error once, with the phase it came from ("GL error GL_INVALID_VALUE (0x501) after
		/// compute dispatch 'fire'"). For drivers that raise errors the Debug build's GL debug output
		/// never sees (another GPU: Mesa on the Steam Deck). On, each check makes the CPU wait for the
		/// driver a little; off, it costs one branch a frame. Any thread; next frame. Also
		/// EngineSettings::glErrorCheck.
		static void SetGlErrorCheck(bool on);
		/// @brief Whether the GL error check is on (see SetGlErrorCheck). Always false in Distrib.
		static bool IsGlErrorCheckOn();
		/// @brief Free a GPU particle pool. Blocks until the render thread releases its GL objects.
		static void DestroyGpuParticleSystem(GpuParticleSystemId id);
		/// @brief Live-tweak a GPU pool's simulation/look. Cheap, main-thread, takes effect next frame.
		static void SetGpuParticleGravity(GpuParticleSystemId id, Vec2f gravity);
		static void SetGpuParticleDrag(GpuParticleSystemId id, float drag);
		static void SetGpuParticleBlend(GpuParticleSystemId id, GpuParticleBlend blend);
		static void SetGpuParticleSizeEase(GpuParticleSystemId id, GpuParticleSizeEase ease);
		static void SetGpuParticleJitter(GpuParticleSystemId id, float amplitude, float frequency);
		/// @brief Give a GPU pool a wind texture, or replace it (main thread, e.g. each air
		/// tick): `velocities` is width*height RG float pairs (world units/s), bottom row
		/// first, covering `worldRect`. Particles inside the rect are carried by it (times
		/// the pool's wind factor) on top of their own velocity; outside it they get none.
		/// Copied at once, uploaded by the render thread at the next drawn frame. Null
		/// `velocities` or a zero size clears it. Full rules: GpuParticleSystem::SetWind.
		static void SetGpuParticleWind(GpuParticleSystemId id, const Rect& worldRect, const float* velocities, uint32_t width, uint32_t height);
		/// @brief Give a GPU pool its wind straight from a compute storage texture (a GPU air
		/// sim): R and G are the velocity in world units/s over `worldRect`, as in
		/// SetGpuParticleWind, read on the GPU each step after the frame's compute pass (no
		/// CPU round trip). Create the texture with ComputeFilter::Linear to glide between
		/// cells. Replaces a SetGpuParticleWind texture and the other way round; an invalid
		/// handle clears the wind. Full rules: GpuParticleSystem::SetWindTexture.
		static void SetGpuParticleWindTexture(GpuParticleSystemId id, ComputeTexture texture, const Rect& worldRect);
		/// @brief Remove a GPU pool's wind texture: it moves exactly as a pool that never had one.
		static void ClearGpuParticleWind(GpuParticleSystemId id);
		/// @brief Scale a GPU pool's wind (desc.windFactor at creation, 1 by default; 0 stops it).
		static void SetGpuParticleWindFactor(GpuParticleSystemId id, float factor);

		/// @brief Line and wire on the same layer as quad/sprites aren't guaranteed to respect Z ordering
		/// even with depth test enabled.
		void DrawLine(LineRenderer& line, Transform& transform, LayerID layer);
		/// @brief Line and wire on the same layer as quad/sprites aren't guaranteed to respect Z ordering
		/// even with depth test enabled.
		void DrawWire(WireRender& wire, Transform& transform, LayerID layer);

		/// @brief Set the default shader used when rendering quads/sprites
		/// @param shader 
		static void SetDefaultBatchMaterial(Material* material);

		/// @brief Add a layer on the bottom of the render queue.
		/// Its quads are depth tested by default: see SetLayerSortZ for the smallest safe z gap.
		/// The order cannot be changed ever again, and the layers cannot be removed.
		/// @param name A friendly identifier.
		/// @return The identifier to use when refering to this layer.
		static LayerID AddLayer(std::string name, Material* shader = nullptr);
		/// @brief Add a layer on the bottom of the render queue with a fixed height, it will keep the aspect ratio of the window.
		/// @param name A friendly identifier.
		/// @return The identifier to use when refering to this layer.
		static LayerID AddLayer(std::string name, unsigned int height, Material* material = nullptr);
		/// @brief Add a layer at the camera's art resolution: one layer pixel is one art pixel.
		/// Its height is `window height * pxStep / render-area height` (Camera::main's
		/// constraints and GetTargetSize), its width keeps the window's aspect ratio, and
		/// both follow every resize, fullscreen toggle and constraint change on their own
		/// (checked each frame by the renderer). 1080p: 360 rows; Steam Deck 1280x800: 400.
		/// Without pxStep constraints it is window-sized. Art pixels match at camera zoom 1.
		/// Zoomed out (pxZoom below 1) it keeps one layer pixel per world unit, see SetArtLayerUnzoom.
		/// Otherwise a fixed-height layer (SetLayerHeight makes it a plain fixed one again).
		/// @param name A friendly identifier.
		/// @return The identifier to use when refering to this layer.
		static LayerID AddArtLayer(std::string name, Material* material = nullptr);
		/// @brief What an AddArtLayer layer does when the camera zooms out (pxZoom below 1).
		/// Default ArtUnzoom::Smooth: one layer pixel per world unit (`art rows / pxZoom`,
		/// up to 8x the art rows, i.e. pxZoom 1/8), box-downsampled when composited once
		/// taller than the window. It follows Camera::zoom as it is, snapped or not
		/// (Camera::SetPxZoomUnsnapped), so it stays texel-complete while easing.
		/// ArtUnzoom::Fixed keeps the art resolution at every zoom (drops texels below 1).
		static void SetArtLayerUnzoom(LayerID layer, ArtUnzoom mode);
		/// @brief Set true to draw sprites on this layer sorted by Z position.
		/// Set to true if you want to ensure coherent drawing of overlapping sprites.
		/// On by default for every layer. Set to false if you want maximum speed (skips a sort per layer per frame).
		/// Smaller z is in front. With the depth test on, overlapping quads need a minimum z gap,
		/// bigger when zoomed out or with wider camera planes (whole units are safe): too small,
		/// the front quad is hidden. Formula: docs/RENDERING.md, "Smallest safe z gap".
		static void SetLayerSortZ(LayerID layer, bool zsort);
		/// @brief Add a layer that won't display but can be used in the shader of other layers.
		/// Usage example: normal map.
		/// @param sampler2DIndex Wich index the texture will be available in the sampler2D uniform.
		/// Must be comprised in between 1 and 15.
		/// A compute dispatch can sample it too (ComputeDispatch::Layer), as last frame drew it.
		static LayerID AddOffscreenLayer(std::string name, uint32_t sampler2DIndex, Material* material = nullptr);
		/// @brief An offscreen layer of a fixed size in pixels (floored to even, at least
		/// 2 x 2), kept through window resizes: e.g. a simulation grid's resolution, for a
		/// compute dispatch to sample (ComputeDispatch::Layer) with texelFetch, one texel per
		/// cell. It covers what the window shows, stretched to its size (quads drawn into it
		/// land where they would on screen). Composites sample it with the same UVs as any
		/// offscreen layer.
		static LayerID AddOffscreenLayer(std::string name, uint32_t sampler2DIndex, Vec2u size, Material* material = nullptr);

		/// @brief Bind a layer's depth attachment to a sampler unit during the composite pass of every layer.
		/// Lets layer compositors read another layer's (or their own) per-pixel depth for occlusion.
		/// Sampling returns the depth value in [0,1] in the .r channel.
		/// A layer nothing drew into this frame reads 1.0 everywhere. A compositor that
		/// declares `uniform int uLiveDepth;` gets, on every composite, a bitmask with bit
		/// `sampler2DIndex` set for each bound depth whose layer WAS drawn into, so it can
		/// skip sampling the empty ones.
		/// @param layer LayerID whose depth texture should be exposed.
		/// @param sampler2DIndex Texture unit (1..15) the depth texture will be bound to.
		static void BindLayerDepth(LayerID layer, uint32_t sampler2DIndex);
		/// @brief Let a layer's compositor read the frame composited so far: every layer
		/// below it (composited before it), the window's own drawing and clear colour
		/// included. Right before that layer's composite, the renderer copies the target
		/// it composites into (the window, or the post chain's target) into a texture the
		/// size of that target, bound at `sampler2DIndex` for this composite only. E.g. a
		/// heat haze: sample it at an offset uv and write it where the haze is.
		/// Opt-in per layer: layers that don't ask pay nothing; each one that asks costs
		/// one full-target copy per frame it's composited (GPU profile: `below <layer>`).
		/// Sample it by screen pixel: `texture(uTextures[i], gl_FragCoord.xy /
		/// vec2(textureSize(uTextures[i], 0)))` (for a full-screen layer, its vTexCoords
		/// are the same). Use a slot no offscreen layer or bound depth uses.
		/// @param layer A visible layer (not the window, not offscreen).
		/// @param sampler2DIndex Texture unit (1..15), or 0 to stop.
		static void BindLayerBelow(LayerID layer, uint32_t sampler2DIndex);

		/// @brief Set the space the layer take up on the screen,
		/// @param screenSpace  normalized screen space (vector must be of size 4)
		static void SetLayerScreenSpace(LayerID layer, const std::vector<Vec2f>& screenSpace);
		/// @brief Set the shader used to render a layer.
		static void SetLayerMaterial(LayerID layer, Material* material);
		/// @brief When a post pass runs relative to the post-excluded layers (UI/HUD).
		///   Scene = before the excluded layers are composited, so it processes only
		///           the game scene (e.g. vignette that must not touch the UI).
		///   Frame = after the excluded layers are composited, so it processes the
		///           whole frame including the UI (e.g. noise/grain over everything).
		/// With no excluded layers the two stages are equivalent (Scene then Frame).
		enum class PostStage { Scene, Frame };

		/// @brief Full-screen post-processing chain, applied after every layer has been
		/// composited. Each material is one fullscreen pass: the previous result is
		/// bound to sampler slot 0 (uTextures[0]); sample it, transform it, write the
		/// result. The pipeline is: composite non-excluded layers -> run Scene passes
		/// -> composite excluded layers (UI) on top -> run Frame passes -> window.
		/// Within a stage, passes run in the order added. Note: layer 0 ("Window")
		/// content bypasses the chain, as it draws straight to the window.
		///
		/// Set replaces the WHOLE chain with a single material (nullptr clears it);
		/// Add appends one pass to the given stage; Clear empties both stages.
		/// A pass whose material has a float uIntensity uniform at exactly 0 is skipped
		/// for the frame, so at zero intensity a pass must leave the image unchanged.
		/// That is how a pass is switched off: while every pass of both stages is at 0,
		/// the frame renders straight to the window as if there were no chain (no post
		/// target, no clear of it, no pass, no full-window copy). A stage whose passes are
		/// all at 0 is left out the same way (a Frame stage all at 0: the Scene stage ends
		/// on the window, the UI composited on top). So a pass used now and then (a mode, a
		/// transition) is added once at start-up at uIntensity 0 and costs nothing until
		/// it's raised. Checked once a frame, on the render thread (Material::SetFloat).
		static void SetPostProcessMaterial(Material* material, PostStage stage = PostStage::Scene);
		static void AddPostProcessMaterial(Material* material, PostStage stage = PostStage::Scene);
		static void ClearPostProcessMaterials();
		/// @brief Keep a layer out of the Scene-stage post passes. While a post chain
		/// is active, excluded layers are composited on top of the Scene-processed
		/// image (so e.g. a vignette won't darken them), then Frame-stage passes still
		/// apply to them. No effect when no post chain is set. Only meaningful for top
		/// layers (UI/HUD), since excluded layers are lifted above the rest.
		static void SetLayerExcludeFromPost(LayerID layer, bool exclude);
		/// @brief Set the layer height (width will be calculated to fit the aspect ratio of the window).
		/// On an AddArtLayer layer it stops following the art resolution: the height stays fixed.
		static void SetLayerHeight(LayerID layer, unsigned int height);

		/// @brief remove all batches.
		static void ClearBatches();

		/// @brief Get a layer id from it's name
		/// @param name 
		/// @return LayerId
		static uint32_t GetLayerId(std::string name);
		/// @brief Get Every layers id
		static std::vector<uint32_t> GetLayers();
		static Material* GetMaterial(MaterialID id);
		/// @brief The material a layer is composited with (its AddLayer / SetLayerMaterial one).
		static Material* GetLayerMaterial(LayerID layer);
		static Material* GetDefaultQuadMaterial();
		static Material* GetDefaultLayerMaterial();
		/// @brief Give you some stats about the current rendering batch.
		static Statistics GetStats();
		/// @brief GL id of the renderer's 1x1 white texture (valid after Init): a quad pushed with it
		/// (type 1, uvs {0, 0, 1, 1}) is a plain rectangle of its color.
		static GLuint GetWhiteTextureId();
		/// @brief Where the GPU spends a frame: GPU time per render phase, averaged over
		/// the last half second (see GpuProfiler). Render thread only, so read it from
		/// System::OnImGui. Stays empty in distrib builds, which never measure.
		static const GpuProfiler::Profile& GetGpuProfile();
		/// @brief Save the next frame the render thread draws as a PNG at `path` (its
		/// folders made as needed). It is the game's finished frame inside the letterbox
		/// (Window::GetSceneRect), post passes and UI included, read BEFORE the dev ImGui
		/// overlay and the software cursor are drawn, so neither is ever in it. Any thread;
		/// returns at once. The render thread reads the pixels back (one glReadPixels, a few
		/// ms at 1080p); the PNG is encoded and written on a thread of its own, so the frame
		/// never waits for the encoding. Several requests before one frame all take it.
		/// A file still being written when the process exits is lost.
		static void SaveScreenshot(const std::string& path);
		/// @brief Screenshots asked for and not written yet (any thread): what a caller
		/// taking them often reads to avoid piling them up.
		static int PendingScreenshots();

		/// @brief Internal: forwarded by Window when its pixel size changes.
		void OnWindowResize(Vec2u size);
		//System:

		/// @brief Block the calling thread until the render thread is idle.
		void Wait();

		/// @brief Kick the render thread to consume the queued quads and present a frame.
		/// Its first step is the compute pass (Compute.h): what was recorded since the last
		/// Process runs before any drawing. A frame not drawn (minimized, no Camera::main)
		/// still runs a compute-only pass when compute has work, so none is ever dropped.
		void Process();
	private:
		friend Engine;
		friend Singleton<Renderer2D>;
		friend class LoadingScreen;
		friend ComputeRuntime;
		friend class Window;
		Renderer2D();
		//A frame Process doesn't draw: only the compute pass, then a flush so its readbacks'
		//fences move on.
		void ComputeOnlyThread();
		//Render thread, after the scene and before the dev overlay: reads the frame back
		//for every SaveScreenshot asked since the last frame.
		void CaptureScreenshots();


		void InitThread();
		void PostAssetInitThread();
		void RenderThread();
		//One frame; CheckErrors reads glGetError after each phase (SetGlErrorCheck). RenderThread
		//picks the instance once a frame, so the check costs nothing inside the frame when off.
		template<bool CheckErrors> void RenderFrame();
		//Startup loading bar (LoadingScreen): clear the window, draw the bar, swap.
		//Runs before PostAssetInit, while the renderer has no layer, material or buffer
		//yet, so it only uses scissored clears.
		void LoadingFrameThread(Vec2i windowSize, float progress, Vec4f background, Vec4f bar);
		void OnWindowResizeThread();
		void AddLayerThread(std::string name, unsigned int height, Material* material = nullptr, bool followArt = false);
		//AddLayer / AddArtLayer, after the layer is made: its quad batch per material.
		LayerID RegisterLayerBatches();
		//Resize a fixed-height layer's target to `height` rows at the window's aspect ratio.
		void SetLayerHeightThread(LayerID layer, unsigned int height, bool followArt);
		//Point the scene UBO's winSize / targetSize at the pixels of the target about to be
		//drawn into (a fixed-height layer's own, else the window's), so the quad shaders'
		//letterbox crop compares like with like. Uploads only when they change.
		void SetSceneSpace(const RenderLayer& layer);
		void SetSceneSpace(Vec2u size);
		void AddOffscreenLayerThread(std::string name, uint32_t sampler2DIndex, Material* material, Vec2u size);
		void CreateSubTextureThread(const Texture* source, Rect region);
		void Begin();

		void StartBatch(QuadBatch& batch);
		void StartBatches();
		void Flush(QuadBatch& batch);
		void FlushBatches();
		void DrawQuad(const QuadRenderData& quad);

		Vec3f VertexPos(const Vec2f& vert, const Vec3f& pos, const Vec2f& size, float rot) const;
		Vec2f Uv(const Vec2f& vert, int type, const Vec4f& uvOrColor) const;
		void AllocateQuadBatch(QuadBatch& batch);
		void CreateQuadBatchThread(RenderLayer& layer, Material* material);
		//Sampler-array / uniform-block wiring a material needs before it can be
		//bound. Split out of CreateQuadBatchThread so a layer or post-process
		//material still gets it without being handed a quad batch it can't use.
		void SetupMaterialThread(Material* material);
		//Bind a layer's target to draw into it. Every draw into a layer binds it through
		//here: the first bind of the frame clears the target (unless it holds nothing)
		//and marks the layer drawn, so it gets composited.
		void BindLayerTarget(LayerID layer);
		//Clear the offscreen layers and bound depths nothing drew into this frame but
		//still hold an older one: every composite samples them.
		void ClearUnusedSampledLayers();
		void RenderLayers();
		void CompositeExcludedLayers();
		void BindAuxLayerTextures();
		void CompositeLayer(RenderLayer& layer);
		//ArtUnzoom::Smooth: box-downsample an art layer taller than the window into its
		//window-sized downTarget. False when it has nothing to do (composite the layer).
		bool DownsampleArtLayer(RenderLayer& layer);
		void SetArtLayerUnzoomThread(LayerID layer, ArtUnzoom mode);
		//BindLayerBelow: copy the bound composite target into m_belowCopy and bind it at
		//the layer's belowSlot. Called by CompositeLayer, before the layer's draw.
		void CopyBelow(RenderLayer& layer);
		void BindLayerBelowThread(LayerID layer, uint32_t sampler2DIndex);
		void PostProcessPass();

		//GPU particles (transform feedback). All run on the render thread.
		void EnsureGpuParticleShaders();                            // lazy-compile the shared programs
		void CreateGpuParticleSystemThread(sptr<GpuParticleSystem> system);
		void DestroyGpuParticleSystemThread(sptr<GpuParticleSystem> system);
		//Simulate + draw every GPU pool that still has a live particle into its layer's
		//framebuffer. No-op (touches zero GL state) when none does.
		void RenderGpuParticles();
		//Run a ping-pong fullscreen-pass chain, skipping the passes at zero uIntensity.
		//`src` is sampled by the first pass (bound to slot 0); passes alternate between
		//m_postTarget/m_postTargetB. If `endOnWindow` the last pass targets the window
		//(when every pass is at zero the chain's last one still runs: at zero it copies;
		//Begin leaves such a stage out, so only an intensity set to 0 mid-frame gets here),
		//else it targets the buffer that isn't `src` and that buffer is returned (`src`
		//itself when every pass was skipped). Returns the texture holding the final
		//result (nullptr when endOnWindow).
		sptr<RenderTexture> RunEffectChain(const std::vector<Material*>& chain, sptr<RenderTexture> src, bool endOnWindow);
		//True when a pass of `chain` isn't at zero uIntensity (no uIntensity: on).
		static bool AnyPostPassOn(const std::vector<Material*>& chain);
		void SetShaderUniformSampler(Shader* shader, uint32_t count);
		sptr<VertexArray> GenerateLayerVertexArray(const std::vector<Vec2f>& screenSpace, LayerID layer);
	private:
		RenderQueue m_queue;

		// Batches
		std::vector<QuadBatch> m_batches[MAX_LAYERS];

		uint32_t m_maxQuads;
		uint32_t m_maxVertices;
		uint32_t m_maxIndices;

		Material* m_defaultBatchMaterial;
		Texture* m_whiteTexture;
		GLuint m_whiteTextureID;
		sptr<IndexBuffer> m_quadIndexBuffer;
		sptr<VertexBuffer> m_quadVertexBuffer;

		struct SceneBufferData
		{
			Mat4 camProjView;
			float camZoom;
			float camAspectRatio;
			Vec2f winSize;
			Vec2f targetSize;
			int cropMask;
			float reduction;
		};

		GLuint m_sceneUniformBinding = 0;
		sptr<UniformBuffer> m_sceneUniformBuffer;
		SceneBufferData m_sceneUniform;
		//Window-space values of the frame (Begin), and the pixel size the UBO holds now.
		Vec2u m_sceneWinPx = { 0, 0 };
		Vec2f m_sceneTargetPx = { 0.f, 0.f };
		Vec2u m_sceneSpace = { 0, 0 };


		//Layers
		sptr<RenderTarget> m_target;
		//Full-frame post-processing chain (opt-in via *PostProcessMaterial).
		//Two stages around the excluded-layer (UI) composite:
		//  m_postScene   runs before excluded layers -> processes the game scene only.
		//  m_postOverlay runs after excluded layers   -> processes the whole frame.
		//When either has a pass on (not at zero uIntensity), all non-excluded layers
		//composite into m_postTarget;
		//passes ping-pong between m_postTarget and m_postTargetB.
		std::vector<Material*> m_postScene;
		std::vector<Material*> m_postOverlay;
		//The passes of the chain RunEffectChain is running that aren't skipped.
		std::vector<Material*> m_runPasses;
		//This frame's stages with a pass not at zero uIntensity (Begin). Neither: the
		//frame renders as if there were no chain (straight to the window, no copy).
		bool m_postSceneOn = false;
		bool m_postFrameOn = false;
		bool PostOn() const { return m_postSceneOn || m_postFrameOn; }
		sptr<RenderTexture> m_postTarget = nullptr;
		sptr<RenderTexture> m_postTargetB = nullptr;
		std::vector<RenderLayer> m_layers;
		std::vector<OffscreenRenderLayer> m_offscreenLayers;
		std::vector<RenderLayer*> m_renderLayers;
		struct LayerDepthBinding { LayerID layer; uint32_t samplerIndex; };
		std::vector<LayerDepthBinding> m_layerDepthBindings;
		//Bit samplerIndex set for each bound depth whose layer was drawn into this frame,
		//handed to every compositor declaring uLiveDepth. Built by BindAuxLayerTextures.
		int m_liveDepthMask = 0;
		//BindLayerBelow's copy of the composite target, shared by every layer that asks
		//(their composites run one after the other). Made on first use.
		sptr<RenderTexture> m_belowCopy = nullptr;
		Material* m_defaultLayerMaterial;
		//DownsampleArtLayer's box filter (compiled on first use) and its fullscreen quad.
		Shader* m_boxDownShader = nullptr;
		GLint m_boxDownRatioLoc = -1;
		sptr<VertexArray> m_boxDownQuad;
		//LayerID m_layerMax = 0;

		//Materials
		std::vector<Material*> m_materials;

		//Line
		Shader* m_defaultLineShader;

		//Wire
		Shader* m_defaultWireShader;

		//GPU particles (transform-feedback pools). Empty unless a game opts in.
		std::vector<sptr<GpuParticleSystem>> m_gpuSystems;
		GpuParticleShaders m_gpuShaders;
		float m_gpuFrameDelta = 0.f;

		//Pixel-perfect quad snapping (state captured in Begin from Camera::main;
		//consumed by DrawQuad on the render thread).
		bool m_pxSnap = false;
		Vec2f m_pxSnapCam = { 0.f, 0.f };
		float m_pxSnapZoomRed = 0.f; //camera zoom * reduction
		float m_pxSnapWinH = 0.f;    //even-floored window pixel height

		//Others
		LayerID m_lastLayerAdded = 0;
		Texture* m_createdTexture = nullptr;
		bool m_rendering;
		Statistics m_stats;
		GpuProfiler m_gpuProfiler;
		float m_aspectRatio;
		bool m_init = false;
	};
}
