#include "pch.h"

#include <glm/gtc/matrix_transform.hpp>
#include "SandCastle/Render/Renderer2D.h"
#include "SandCastle/Core/Log.h"
#include <atomic>
#include "SandCastle/Render/RenderTarget.h"
#include "SandCastle/Render/RenderTexture.h"
#include "SandCastle/Render/Shader.h"
#include "SandCastle/Render/RenderOptions.h"
#include "SandCastle/Render/Window.h"
#include "SandCastle/Internal/GLDebug.h"
#include "LoadingLogo.h"
#include "ComputeRuntime.h"
#include "SandCastle/Render/SpriteRender.h"
#include "SandCastle/Render/SpriteRenderSystem.h"
#include "SandCastle/Render/LineRendererSystem.h"
#include "SandCastle/ECS/Systems.h"
#include "SandCastle/Core/Container.h"
#include "SandCastle/Core/Assets.h"
#include "SandCastle/Core/Print.h"
#include "SandCastle/Core/Profiling.h"
#include "SandCastle/Core/Jobs.h"
#include "SandCastle/Core/Math.h"
#include "SandCastle/Core/Time.h"
#include "SandCastle/Internal/ImGuiLoader.h"
#ifdef SC_IMGUI
#include <imgui/imgui.h>
#endif
#include <stb/stb_image_write.h>
#include <atomic>
#include <cstring>
#include <filesystem>
#include <mutex>
#include <thread>

//GPU timestamp at the end of each phase of the frame (see GpuProfiler). Distrib
//builds don't measure.
#ifndef SANDCASTLE_DISTRIB
#define GPU_PROFILE(call) m_gpuProfiler.call
#else
#define GPU_PROFILE(call)
#endif

//Inside RenderFrame<CheckErrors>: read glGetError after a phase (Renderer2D::SetGlErrorCheck).
//Compiled out of the <false> frame, and of Distrib, which never runs the <true> one.
#ifndef SANDCASTLE_DISTRIB
#define GL_CHECK(where) if constexpr (CheckErrors) GLDebug::CheckErrors(where)
#else
#define GL_CHECK(where)
#endif

namespace SandCastle
{
#ifndef SANDCASTLE_DISTRIB
	//Renderer2D::SetGlErrorCheck: read by the render thread once a frame.
	static std::atomic<bool> s_glErrorCheck{ false };
	//Set when the check turns on: the first checked frame first logs what earlier frames left.
	static std::atomic<bool> s_glErrorCheckFresh{ false };
#endif
#ifdef SC_IMGUI
	//Dev builds: the errors logged so far, in red in the window's top-right corner
	//("3 errors, see logfile.txt"), so a broken asset name can't go unnoticed in the log.
	//Drawn on ImGui's foreground list: above every ImGui window, and even with the F10
	//overlay hidden.
	static std::atomic<bool> s_errorCountShown{ true };
	static void DrawErrorCount(int errors)
	{
		char text[64];
		snprintf(text, sizeof(text), errors == 1 ? "%d error, see logfile.txt" : "%d errors, see logfile.txt", errors);
		ImDrawList* drawList = ImGui::GetForegroundDrawList();
		const float pad = 4.f;
		const ImVec2 size = ImGui::CalcTextSize(text);
		const ImVec2 pos(ImGui::GetIO().DisplaySize.x - size.x - pad * 3.f, pad);
		drawList->AddRectFilled(pos, ImVec2(pos.x + size.x + pad * 2.f, pos.y + size.y + pad * 2.f), IM_COL32(0, 0, 0, 200), 3.f);
		drawList->AddText(ImVec2(pos.x + pad, pos.y + pad), IM_COL32(255, 60, 60, 255), text);
	}
#endif

	//SaveScreenshot's requests and its count of files not written yet. File statics, not
	//members: a writer thread may still be counting down while the process exits.
	static std::mutex s_screenshotLock;
	static std::vector<std::string> s_screenshotPaths;
	static std::atomic<int> s_screenshotsPending{ 0 };

	//FBO sizes are floored to even so the texture matches the even-floored
	//viewport (Window::Bind / RenderTexture::Bind). An odd-sized texture
	//sampled over an even viewport shears every composite by a fraction of
	//a pixel, which breaks pixel-perfect rendering on odd window sizes.
	static Vec2u EvenSize(Vec2i size)
	{
		return Vec2u((unsigned int)Math::FloorToEven(size.x), (unsigned int)Math::FloorToEven(size.y));
	}

	//A fixed-height layer's target: `height` rows at the window's aspect ratio.
	static Vec2u FixedLayerSize(Vec2i windowSize, unsigned int height)
	{
		unsigned int width = (unsigned int)round((float)windowSize.x / (float)windowSize.y * (float)height);
		return EvenSize(Vec2i(width, height));
	}

	//How far an art layer follows the camera out (ArtUnzoom::Smooth / Sharp): down to
	//pxZoom 1/8, i.e. 8x its art rows. Further out it stops growing and drops texels again.
	static constexpr double kArtUnzoomMin = 1.0 / 8.0;
	//GL 4.3's minimum GL_MAX_TEXTURE_SIZE: an art layer's target stays within it.
	static constexpr double kMaxLayerSide = 16384.0;

	//AddArtLayer's height: one layer pixel per art pixel, i.e. the window's even-floored
	//height * pxStep / the render area's height. Window-sized without pxStep.
	//Zoomed out (pxZoom = Camera::zoom * pxStep below 1), unless the layer is
	//ArtUnzoom::Fixed: one layer pixel per world unit, i.e. those rows / pxZoom.
	static unsigned int ArtLayerHeight(Vec2i windowSize, ArtUnzoom mode)
	{
		unsigned int winH = (unsigned int)Math::FloorToEven(windowSize.y);
		Camera* camera = Camera::main;
		if (!camera)
			return winH;
		unsigned int pxStep = camera->GetConstraints().pxStep;
		unsigned int targetH = camera->GetTargetSize().y;
		if (pxStep == 0 || targetH == 0)
			return winH;
		double rows = (double)winH * (double)pxStep / (double)targetH;
		double pxZoom = (double)camera->zoom * (double)pxStep;
		if (mode != ArtUnzoom::Fixed && pxZoom > 0.0 && pxZoom < 1.0)
		{
			rows /= std::max(pxZoom, kArtUnzoomMin);
			double aspect = (double)std::max(2, windowSize.x) / (double)std::max(2, windowSize.y);
			rows = std::min(rows, std::min(kMaxLayerSide, kMaxLayerSide / aspect));
		}
		return std::max(2u, (unsigned int)std::lround(rows));
	}

	//DownsampleArtLayer's box filter: every source texel a destination pixel covers,
	//weighted by the part of it covered. Premultiplied colours average as they are.
	static const char* kBoxDownVS = R"(#version 330 core
layout (location = 0) in vec3 aPosition;
layout (location = 1) in vec2 aTexCoords;
void main()
{
	gl_Position = vec4(aPosition, 1.0);
}
)";
	static const char* kBoxDownFS = R"(#version 330 core
out vec4 oColor;
uniform sampler2D uSrc;
//Source texels per destination pixel, per axis (1 to 8).
uniform vec2 uRatio;
void main()
{
	ivec2 srcSize = textureSize(uSrc, 0);
	vec2 p0 = floor(gl_FragCoord.xy) * uRatio;
	vec2 p1 = p0 + uRatio;
	ivec2 i0 = ivec2(floor(p0));
	ivec2 i1 = ivec2(ceil(p1)) - 1;
	vec4 sum = vec4(0.0);
	float wsum = 0.0;
	for (int ky = 0; ky < 10; ky++)
	{
		int y = i0.y + ky;
		if (y > i1.y)
			break;
		float wy = min(p1.y, float(y + 1)) - max(p0.y, float(y));
		for (int kx = 0; kx < 10; kx++)
		{
			int x = i0.x + kx;
			if (x > i1.x)
				break;
			float wx = min(p1.x, float(x + 1)) - max(p0.x, float(x));
			ivec2 t = clamp(ivec2(x, y), ivec2(0), srcSize - 1);
			sum += texelFetch(uSrc, t, 0) * (wx * wy);
			wsum += wx * wy;
		}
	}
	oColor = wsum > 0.0 ? sum / wsum : vec4(0.0);
}
)";

	Renderer2D::Renderer2D()
	{

	}

	void Renderer2D::Init()
	{
		m_queue.thread.StartThread();
		if (m_init)
		{
			LOG_ERROR("Trying to init the renderer twice.");
			return;
		}
		m_queue.thread.Queue(&Renderer2D::InitThread, this);
		std::this_thread::sleep_for(std::chrono::milliseconds(10)); //stupid safety to make sure the wait wall just after actually work
		Wait();
	}

	void Renderer2D::PostAssetInit()
	{
		if (m_init)
		{
			LOG_ERROR("Trying to init the renderer twice.");
			return;
		}
		m_queue.thread.Queue(&Renderer2D::PostAssetInitThread, this);
		std::this_thread::sleep_for(std::chrono::milliseconds(10));
		Wait();
	}

	void Renderer2D::InitThread()
	{
		//The job wait ledger and run times tell this thread's rows apart.
		Jobs::TagThisThread(JobThread::Render);
		if (!SDL_GL_MakeCurrent(Window::GetSDLWindow(), Window::GetRenderContext()))
		{
			LOG_ERROR(LogSDLError("Cannot set the context."));
		}
		//Loading OpenGL Functions addresses
		bool loadGlad = (bool)gladLoadGLLoader((GLADloadproc)SDL_GL_GetProcAddress);
		ASSERT_LOG_ERROR(loadGlad, "Couldn't initialize GLAD");
		GLDebug::EnableDebugOutput("render");

		//Logging additional information
		auto c = glGetString(GL_VENDOR);
		LOG_INFO("OpenGL Loaded.");
		LOG_INFO("Version: " + std::string((const char*)glGetString(GL_VERSION)));
		LOG_INFO("Renderer: " + std::string((const char*)glGetString(GL_RENDERER)));
		LOG_INFO("Vendor: " + std::string((const char*)glGetString(GL_VENDOR)));

		//The driver's real limits: what differs from one GPU to another (Steam Deck, Mesa).
		GLDebug::LogLimits();

		//Viewport size and clear color
		auto size = Window::GetSize();
		glViewport(0, 0, Math::FloorToEven(size.x), Math::FloorToEven(size.y));
		//glViewport(0, 0, size.x, size.y);

		//Globally enabling blending
		glEnable(GL_BLEND);

		//Vsync asked before init (Window::SetVsync) is applied here; off by default.
		Window::ApplyVsyncThread(Window::GetVsync());
	}

	void Renderer2D::PostAssetInitThread()
	{
		ASSERT_LOG_ERROR(Window::IsInitialized(), "Cannot create Renderer2D before Window is initialized.");

		m_rendering = false;
		//Limitations
		m_maxQuads = 10000;
		m_maxVertices = m_maxQuads * 4;
		m_maxIndices = m_maxQuads * 6;

		//IndexBuffer (quads)
		uint32_t* quadIndices = new uint32_t[m_maxIndices];

		uint32_t offset = 0;
		for (uint32_t i = 0; i < m_maxIndices; i += 6)
		{
			quadIndices[0 + i] = 0 + offset;
			quadIndices[1 + i] = 1 + offset;
			quadIndices[2 + i] = 2 + offset;
			quadIndices[3 + i] = 2 + offset;
			quadIndices[4 + i] = 3 + offset;
			quadIndices[5 + i] = 0 + offset;

			offset += 4;
		}

		m_quadIndexBuffer = makesptr<IndexBuffer>(quadIndices, m_maxIndices);
		delete[] quadIndices;

		//Camera uniform buffer
		m_sceneUniformBuffer = makesptr<UniformBuffer>(sizeof(SceneBufferData), m_sceneUniformBinding);

		//A real 1x1 white RGBA texture (GL id != 0), so quads tinted on it draw their colour.
		//We're on the render thread here: it owns the GL context.
		m_whiteTexture = new Texture("white");
		m_whiteTextureID = m_whiteTexture->GetId();

		auto window = Window::Instance();

		//Create default materials
		auto defaultShader = Assets::Get<Shader>("default.shader");
		//Not using CreateMaterial because it would be blocking thread by attempting to create the batch.
		m_defaultBatchMaterial = 
			m_materials.emplace_back(new Material(defaultShader, (MaterialID)m_materials.size(), false));
		m_defaultLayerMaterial = 
			m_materials.emplace_back(new Material(Assets::Get<Shader>("default_layer.shader"), (MaterialID)m_materials.size(), true));

		m_defaultBatchMaterial->SetFloat("uDiscardAlpha", 0.05f);
		m_defaultLayerMaterial->GetRenderOptions()->SetDepthTest(false);
		m_defaultLineShader = Assets::Get<Shader>("line.shader");
		m_defaultWireShader = Assets::Get<Shader>("wire.shader");

		//Screen layer
		std::vector<Vec2f> screenSpace{ {-1, -1}, { 1, -1 }, { 1, 1 }, { -1, 1 } };
		m_layers.push_back(RenderLayer{ .name = "Window",
			.index = 0,
			.target = window,
			.material = m_defaultLayerMaterial,
			.vertexArray = GenerateLayerVertexArray(screenSpace, 0) });
		//m_layerMax++;
		m_lastLayerAdded = 1;

		//Register the quad batches for every layer * material. Registration is
		//cheap (a vector slot + the material's uniform wiring); the vertex
		//buffers are allocated later, on the first quad each pair receives.
		for (auto& layer : m_layers)
		{
			for (auto& mat : m_materials)
			{
				CreateQuadBatchThread(layer, mat);
			}
		}
		//Renderer2D::CreateQuadBatchThread(m_layers.back(), m_defaultBatchMaterial);
		//SetShaderUniformSampler(m_defaultLayerMaterial->GetShader(), MAX_TEXTURE_INDEX);

		//Listen to window resize signal
		Window::GetResizeSignal()->Listen(&Renderer2D::OnWindowResize, this);

		//Set render target to be the window by default
		SetRenderTarget(window);

		m_init = true;
	}

	Renderer2D::~Renderer2D()
	{
		m_queue.thread.StopThread();
		Wait();
		//To do
		delete m_whiteTexture;
		for (int i = 0; i < m_materials.size(); i++)
		{
			delete m_materials[i];
		}
	}

	void Renderer2D::SetShaderUniformSampler(Shader* shader, uint32_t count)
	{
		std::vector<int> sampler;
		for (uint32_t i = 0; i < count; i++)
		{
			sampler.emplace_back(i);
		}
		auto location = shader->GetUniformLocation("uTextures");
		shader->SetUniformArray(location, &sampler[0], (GLsizei)sampler.size());
	}

	void Renderer2D::SetRenderTarget(sptr<RenderTarget> target)
	{
		m_target = target;
	}

	LayerID Renderer2D::AddLayer(std::string name, unsigned int height, Material* material)
	{
		auto ins = Instance();
		//MAX_LAYERS is the real ceiling and it is SHARED: m_layers holds visible and
		//offscreen layers in one index space, and a LayerID indexes m_batches and
		//RenderQueue::_queues, both sized MAX_LAYERS. This used to guard MAX_LAYERS / 2,
		//splitting the budget in half so the offscreen side could never be crowded out
		//by the visible one — but offscreen layers already have a cap of their own
		//(MAX_OFF_LAYERS, checked in AddOffscreenLayerThread), so the split was refusing
		//a 17th visible layer while reserving 15 offscreen slots a game using one had
		//no use for. First come, first served against the one real limit instead; the
		//matching total check now sits in AddOffscreenLayerThread.
		ASSERT_LOG_ERROR((ins->m_layers.size() < MAX_LAYERS), "{0} layer, is over the max layer count: {1}.", name, MAX_LAYERS);
		ins->m_queue.thread.Queue(&Renderer2D::AddLayerThread, ins.get(), name, height, material, false);
		ins->Wait();
		return ins->RegisterLayerBatches();
	}

	LayerID Renderer2D::AddArtLayer(std::string name, Material* material)
	{
		auto ins = Instance();
		ASSERT_LOG_ERROR((ins->m_layers.size() < MAX_LAYERS), "{0} layer, is over the max layer count: {1}.", name, MAX_LAYERS);
		ins->m_queue.thread.Queue(&Renderer2D::AddLayerThread, ins.get(), name, ArtLayerHeight(Window::GetSize(), ArtUnzoom::Smooth), material, true);
		ins->Wait();
		return ins->RegisterLayerBatches();
	}

	LayerID Renderer2D::RegisterLayerBatches()
	{
		auto ins = this;
		auto& layer = ins->m_layers[(size_t)ins->m_lastLayerAdded];
		for (auto& mat : ins->m_materials)
		{
			if (!mat->IsLayer())
				ins->m_queue.thread.Queue(&Renderer2D::CreateQuadBatchThread, ins, layer, mat);
		}
		ins->Wait();
		//ins->m_layerMax++;
		return ins->m_lastLayerAdded;
	}

	void Renderer2D::SetLayerSortZ(LayerID layer, bool zsort)
	{
		Renderer2D::Instance()->m_queue.zsort[layer] = zsort;
	}

	LayerID Renderer2D::AddLayer(std::string name, Material* material)
	{
		return AddLayer(name, 0, material);
	}

	void Renderer2D::BindLayerDepth(LayerID layer, uint32_t sampler2DIndex)
	{
		auto ins = Instance();
		ASSERT_LOG_ERROR(bool(sampler2DIndex > 0 && sampler2DIndex < MAX_TEXTURE_INDEX), "sampler2DIndex must be comprised between 1 and 15");
		for (auto& b : ins->m_layerDepthBindings)
		{
			if (b.layer == layer)
			{
				b.samplerIndex = sampler2DIndex;
				return;
			}
		}
		ins->m_layerDepthBindings.push_back({ layer, sampler2DIndex });
	}

	void Renderer2D::BindLayerBelow(LayerID layer, uint32_t sampler2DIndex)
	{
		auto ins = Instance();
		ASSERT_LOG_ERROR(bool(sampler2DIndex < MAX_TEXTURE_INDEX), "sampler2DIndex must be 0 (stop) or comprised between 1 and 15");
		if (sampler2DIndex >= MAX_TEXTURE_INDEX)
			return;
		if (layer == 0 || layer >= (LayerID)ins->m_layers.size() || ins->m_layers[layer].offscreen)
		{
			LOG_ERROR("BindLayerBelow: layer {0} isn't a visible layer", (int)layer);
			return;
		}
		ins->m_queue.thread.Queue(&Renderer2D::BindLayerBelowThread, ins.get(), layer, sampler2DIndex);
		ins->Wait();
	}

	void Renderer2D::BindLayerBelowThread(LayerID layer, uint32_t sampler2DIndex)
	{
		m_layers[layer].belowSlot = sampler2DIndex;
	}

	LayerID Renderer2D::AddOffscreenLayer(std::string name, uint32_t sampler2DIndex, Material* material)
	{
		return AddOffscreenLayer(name, sampler2DIndex, Vec2u(0u, 0u), material);
	}

	LayerID Renderer2D::AddOffscreenLayer(std::string name, uint32_t sampler2DIndex, Vec2u size, Material* material)
	{
		auto ins = Instance();
		if (size.x != 0 || size.y != 0)
		{
			Vec2u even = EvenSize(Vec2i((int)size.x, (int)size.y));
			if (even.x < 2 || even.y < 2)
			{
				LOG_ERROR("Renderer2D::AddOffscreenLayer {0}: a {1} x {2} layer, made 2 x 2.", name, size.x, size.y);
				even = Vec2u(2u, 2u);
			}
			size = even;
		}
		ins->m_queue.thread.Queue(&Renderer2D::AddOffscreenLayerThread, ins.get(), name, sampler2DIndex, material, size);
		ins->Wait();
		auto& layer = ins->m_layers[(size_t)ins->m_lastLayerAdded];
		for (auto& mat : ins->m_materials)
		{
			if (!mat->IsLayer())
				ins->m_queue.thread.Queue(&Renderer2D::CreateQuadBatchThread, ins.get(), layer, mat);
		}
		ins->Wait();
		//ins->m_layerMax++;
		return ins->m_lastLayerAdded;
	}

	void Renderer2D::SetLayerScreenSpace(LayerID layer, const std::vector<Vec2f>& screenSpace)
	{
		auto ins = Instance();
		if (screenSpace.size() != 4)
		{
			LOG_WARN("screenSpace size is not 4. Layer screen space hasn't been changed.");
			return;
		}
		if (ins->m_layers.size() <= layer)
		{
			LOG_WARN("layer id is over layer count. Layer screen space hasn't been changed.");
			return;
		}
		if (layer == 0)
		{
			LOG_WARN("Cannot change layer screen space of the screen layer. Layer screen space hasn't been changed.");
			return;
		}
		ins->m_layers[layer].vertexArray = ins->GenerateLayerVertexArray(screenSpace, layer);
	}

	uint32_t Renderer2D::GetLayerId(std::string name)
	{
		auto ins = Instance();
		uint32_t i = 0;
		for (auto& layer : ins->m_layers)
		{
			if (layer.name == name)
			{
				return i;
			}
			i++;
		}
		LOG_WARN("No render layer with the name: " + name + " default layer returned.");
		return 0;
	}

	std::vector<uint32_t> Renderer2D::GetLayers()
	{
		auto ins = Instance();
		size_t layerCount = ins->m_layers.size();
		std::vector<uint32_t> layers(layerCount - 1);
		for (size_t i = 1; i < layerCount; i++)
		{
			layers[i] = ins->m_layers[i].index;
		}
		return layers;
	}

	Material* Renderer2D::GetMaterial(MaterialID id)
	{
		return Instance()->m_materials[(size_t)id];
	}

	Material* Renderer2D::GetLayerMaterial(LayerID layer)
	{
		auto ins = Instance();
		if (layer >= (LayerID)ins->m_layers.size())
			return nullptr;
		return ins->m_layers[layer].material;
	}

	Material* Renderer2D::GetDefaultQuadMaterial()
	{
		return Instance()->m_defaultBatchMaterial;
	}

	Material* Renderer2D::GetDefaultLayerMaterial()
	{
		return Instance()->m_defaultLayerMaterial;
	}

	void Renderer2D::SetLayerMaterial(LayerID layer, Material* material)
	{
		auto ins = Instance();
		ins->SetShaderUniformSampler(material->GetShader(), MAX_TEXTURE_INDEX);
		ins->m_layers[layer].material = material;
	}

	void Renderer2D::SetPostProcessMaterial(Material* material, PostStage stage)
	{
		// The uTextures sampler array is configured on the render thread when the
		// material is created (CreateMaterial -> CreateQuadBatchThread), so we only
		// need to record the material here.
		auto ins = Instance();
		ins->m_postScene.clear();
		ins->m_postOverlay.clear();
		if (material)
			(stage == PostStage::Frame ? ins->m_postOverlay : ins->m_postScene).push_back(material);
	}

	void Renderer2D::AddPostProcessMaterial(Material* material, PostStage stage)
	{
		if (material)
		{
			auto ins = Instance();
			(stage == PostStage::Frame ? ins->m_postOverlay : ins->m_postScene).push_back(material);
		}
	}

	void Renderer2D::ClearPostProcessMaterials()
	{
		auto ins = Instance();
		ins->m_postScene.clear();
		ins->m_postOverlay.clear();
	}

	void Renderer2D::SetLayerExcludeFromPost(LayerID layer, bool exclude)
	{
		auto ins = Instance();
		if (layer >= (LayerID)ins->m_layers.size())
			return;
		ins->m_layers[layer].excludeFromPost = exclude;
	}

	void Renderer2D::SetLayerHeight(LayerID layer, unsigned int height)
	{
		auto ins = Instance();
		if (layer == 0 || layer >= (LayerID)ins->m_layers.size() || ins->m_layers[layer].offscreen)
			return;
		//The target is a GL object: resized on the render thread, like AddLayer's.
		ins->m_queue.thread.Queue(&Renderer2D::SetLayerHeightThread, ins.get(), layer, height, false);
		ins->Wait();
	}

	void Renderer2D::SetArtLayerUnzoom(LayerID layer, ArtUnzoom mode)
	{
		auto ins = Instance();
		if (layer == 0 || layer >= (LayerID)ins->m_layers.size() || ins->m_layers[layer].offscreen)
			return;
		ins->m_queue.thread.Queue(&Renderer2D::SetArtLayerUnzoomThread, ins.get(), layer, mode);
		ins->Wait();
	}

	void Renderer2D::SetArtLayerUnzoomThread(LayerID id, ArtUnzoom mode)
	{
		RenderLayer& layer = m_layers[id];
		layer.artUnzoom = mode;
		if (!layer.followArt)
			return;
		unsigned int h = ArtLayerHeight(Window::GetSize(), mode);
		if (h != layer.height)
			SetLayerHeightThread(id, h, true);
	}

	void Renderer2D::SetLayerHeightThread(LayerID id, unsigned int height, bool followArt)
	{
		RenderLayer& layer = m_layers[id];
		layer.followArt = followArt;
		layer.height = height;
		if (height == 0)
			layer.target->SetSize(EvenSize(Window::GetSize()));
		else
			layer.target->SetSize(FixedLayerSize(Window::GetSize(), height));
		//Reallocated: its content is undefined until the next clear.
		layer.cleared = false;
	}

	void Renderer2D::SetupMaterialThread(Material* material)
	{
		//Assign relevant texture unit to the sampler2D[] uniform uTextures
		auto shader = material->GetShader();
		SetShaderUniformSampler(shader, MAX_TEXTURE_INDEX);

		//Bind shader to the scene uniform buffer
		if (!material->IsLayer())
			shader->BindUniformBlock("scene", m_sceneUniformBinding);
	}

	void Renderer2D::CreateQuadBatchThread(RenderLayer& layer, Material* material)
	{
		if (material == nullptr)
			material = m_defaultBatchMaterial;

		//A layer / post-process material composites a fullscreen quad from its
		//OWN vertex array (GenerateLayerVertexArray for a layer, the screen
		//layer's array for a post pass) and is never a QuadRenderData::materialID,
		//so it can never receive a quad and must not be given a batch. It still
		//needs its uTextures sampler array configured on the render thread —
		//SetPostProcessMaterial documents this as the place that happens.
		if (material->IsLayer())
		{
			SetupMaterialThread(material);
			return;
		}

		LayerID layerId = layer.index;
		MaterialID matId = material->GetID();
		ASSERT_LOG_ERROR((layerId < MAX_LAYERS), "LayerId above max layer count!");
		while (m_batches[(size_t)layerId].size() <= (size_t)matId)
		{
			m_batches[(size_t)layerId].emplace_back(QuadBatch());
		}

		auto& batch = m_batches[(size_t)layerId][(size_t)matId];
		if (batch.registered)
			return;
		batch.material = material;
		batch.layer = layer;
		SetupMaterialThread(material);
		batch.registered = true;
	}

	void Renderer2D::AllocateQuadBatch(QuadBatch& batch)
	{
		//Vertex buffer
		batch.quadBuffer = makesptr<VertexBuffer>(m_maxVertices * sizeof(QuadData));
		batch.quadBuffer->SetLayout({
			{ShaderDataType::Vec3f, "iVertexPos"},
			{ShaderDataType::Vec2f, "iUv"},
			{ShaderDataType::Vec4f, "iColor"},
			{ShaderDataType::Float, "iTexIndex"},
			//Location 4. Appended AFTER iTexIndex so locations 0-3 keep their
			//meaning and every existing .vert stays valid (an undeclared
			//attribute is simply ignored). See QuadData::uvMin.
			{ShaderDataType::Vec2f, "iUvMin"}
			});

		//Vertex Array
		batch.vertexArray = makesptr<VertexArray>();
		batch.vertexArray->AddVertexBuffer(batch.quadBuffer);
		batch.vertexArray->SetIndexBuffer(m_quadIndexBuffer);

		//Vertex data on CPU
		batch.quadBase = new QuadData[m_maxVertices];

		//White texture in slot 0
		batch.textureSlots[0] = m_whiteTextureID;
	}

	void Renderer2D::ClearBatches()
	{
		auto i = Instance();
		//to do
	}
	void Renderer2D::RenderThread()
	{
#ifndef SANDCASTLE_DISTRIB
		if (s_glErrorCheck.load(std::memory_order_relaxed))
		{
			if (s_glErrorCheckFresh.exchange(false, std::memory_order_relaxed))
				GLDebug::CheckErrors("earlier frames, before the GL error check was on");
			RenderFrame<true>();
			return;
		}
#endif
		RenderFrame<false>();
	}

	template<bool CheckErrors>
	void Renderer2D::RenderFrame()
	{
#ifdef SC_PROFILING
		//The frame clocks (Profiling::GetFrameClocks): this thread's work, the readback poll, the swap.
		//Atomics, not the clocks map: the main thread owns that map.
		using ProfClock = std::chrono::steady_clock;
		const auto profStart = ProfClock::now();
#endif
		//Errors left by render-thread work queued since the last frame (uploads, resizes, new layers).
		GL_CHECK("work queued on the render thread (uploads, resizes, layers)");
		GPU_PROFILE(BeginFrame());
		//Compute first: what the game recorded this frame runs before anything draws, so
		//this frame can already use its results on the GPU.
		if (ComputeRuntime::RunPass<CheckErrors>())
		{
			GPU_PROFILE(Stamp("compute"));
		}
		Begin();
		GL_CHECK("the frame's clear");
		GPU_PROFILE(Stamp("clear"));
		m_queue.Sort();
		for (int i = m_layers.size() - 1; i >= 0; i--)
		{
			auto& queue = m_queue.Get(i);
			for (int j = 0; j < queue.size(); j++)
			{
				DrawQuad(queue[j]);
			}
		}
		GPU_PROFILE(Stamp("wait", "batching"));
		//End(), phase by phase.
		FlushBatches();
		GL_CHECK("the sprite batches");
		GPU_PROFILE(Stamp("sprites"));
		RenderGpuParticles();
		GL_CHECK("the GPU particles");
		RenderLayers();
		GL_CHECK("the layers (offscreen, art downsample, composite)");
		if (PostOn())
		{
			PostProcessPass();
			GL_CHECK("the post passes");
		}
		m_rendering = false;

		// The letterbox scissor is a game-scene clip; the dev ImGui overlay and
		// the software cursor overlay must draw to the full window.
		glDisable(GL_SCISSOR_TEST);

		CaptureScreenshots();
		GL_CHECK("the screenshot capture");

#ifdef SC_IMGUI
		const int errors = s_errorCountShown.load(std::memory_order_relaxed) ? Log::ErrorCount() : 0;
		const bool imGuiEnabled = ImGuiLoader::enabled;
		if (imGuiEnabled || errors > 0)
		{
			ImGuiLoader::BeginImGui();
			if (imGuiEnabled)
				Systems::Instance()->ImGuiUpdates();
			if (errors > 0)
				DrawErrorCount(errors);
			GPU_PROFILE(Stamp("wait", "imgui"));
			ImGuiLoader::EndImGui(Window::GetSize());
			GL_CHECK("ImGui");
			GPU_PROFILE(Stamp("imgui"));
		}

#endif

		// Software cursor overlay (used when capture software is detected — see
		// Window::SetCursor docstring). No-op in the common case.
		Window::Instance()->RenderCursorOverlay();
		GL_CHECK("the cursor overlay");
		GPU_PROFILE(Stamp("cursor"));
		GPU_PROFILE(EndFrame());
#ifdef SC_PROFILING
		const auto profPoll = ProfClock::now();
#endif
		//The frame's compute copies ran before its drawing: usually done by now.
		ComputeRuntime::PollReadbacks();
#ifdef SC_PROFILING
		const auto profSwap = ProfClock::now();
#endif
		Window::RenderWindow();
#ifdef SC_PROFILING
		const auto profSwapEnd = ProfClock::now();
#endif
		GL_CHECK("the readback poll and the swap");
		m_queue.Clear();
#ifdef SC_PROFILING
		using Ms = std::chrono::duration<float, std::milli>;
		//Work: everything but the poll and the swap (the queue clear and the GL check after it included).
		const float pollMs = Ms(profSwap - profPoll).count();
		const float swapMs = Ms(profSwapEnd - profSwap).count();
		const float totalMs = Ms(ProfClock::now() - profStart).count();
		Profiling::RecordRenderFrame(totalMs - pollMs - swapMs, pollMs, swapMs);
#endif
	}
	template void Renderer2D::RenderFrame<false>();
#ifndef SANDCASTLE_DISTRIB
	template void Renderer2D::RenderFrame<true>();
#endif

	void Renderer2D::ComputeOnlyThread()
	{
#ifndef SANDCASTLE_DISTRIB
		if (s_glErrorCheck.load(std::memory_order_relaxed))
		{
			if (s_glErrorCheckFresh.exchange(false, std::memory_order_relaxed))
				GLDebug::CheckErrors("earlier frames, before the GL error check was on");
			GLDebug::CheckErrors("work queued on the render thread (uploads, resizes, layers)");
			ComputeRuntime::RunPass<true>();
			glFlush();
			return;
		}
#endif
		ComputeRuntime::RunPass<false>();
		glFlush();
	}
	void Renderer2D::LoadingFrameThread(Vec2i windowSize, float progress, Vec4f background, Vec4f bar)
	{
		//The layout in art pixels: the logo (LoadingLogo.h, baked by
		//tools/bake_loading_logo.py), a gap, then the bar: a 1px outline, a 1px gap and
		//the fill; the whole block centred. An art pixel is as many whole window pixels as
		//a 360px-tall screen scales into the window, fewer if the bar and a 4px margin on
		//each side would overflow its width, so logo and bar have the crisp, blocky edges
		//of a pixel-art game's own art.
		constexpr int barWidth = 128;
		constexpr int barHeight = 8;
		constexpr int logoGap = 8;
		constexpr int blockHeight = LoadingLogo::height + logoGap + barHeight;
		constexpr int referenceHeight = 360;
		constexpr int margin = 4;
		if (windowSize.x <= 0 || windowSize.y <= 0)
			return;
		const int px = Math::Max(1, Math::Min(windowSize.y / referenceHeight, windowSize.x / (barWidth + 2 * margin)));
		const int width = barWidth * px;
		const int height = barHeight * px;
		const int x = (windowSize.x - width) / 2;
		const int y = (windowSize.y - blockHeight * px) / 2;
		const int fill = (int)((barWidth - 4) * progress) * px;

		//A clear writes its alpha into the window as is, so every colour goes out opaque.
		auto rect = [](int left, int bottom, int w, int h, const Vec4f& color)
			{
				if (w <= 0 || h <= 0)
					return;
				glScissor(left, bottom, w, h);
				glClearColor(color.r, color.g, color.b, 1.f);
				glClear(GL_COLOR_BUFFER_BIT);
			};
		glBindFramebuffer(GL_FRAMEBUFFER, 0);
		glDisable(GL_SCISSOR_TEST);
		glClearColor(background.r, background.g, background.b, 1.f);
		glClear(GL_COLOR_BUFFER_BIT);
		glEnable(GL_SCISSOR_TEST);
		rect(x, y, width, height, bar);
		rect(x + px, y + px, width - 2 * px, height - 2 * px, background);
		rect(x + 2 * px, y + 2 * px, fill, height - 4 * px, bar);

		//The logo, one clear per run of same-coloured pixels on a row. Its pixels are
		//blended over the background here (the window is drawn opaque); a transparent
		//one is left as the background.
		const int logoX = (windowSize.x - LoadingLogo::width * px) / 2;
		const int logoTop = y + (barHeight + logoGap + LoadingLogo::height) * px;
		auto logoColor = [&background](int i)
			{
				const unsigned char* p = &LoadingLogo::pixels[i * 4];
				const float a = p[3] / 255.f;
				return Vec4f(background.r + (p[0] / 255.f - background.r) * a,
					background.g + (p[1] / 255.f - background.g) * a,
					background.b + (p[2] / 255.f - background.b) * a, 1.f);
			};
		for (int row = 0; row < LoadingLogo::height; row++)
		{
			const int bottom = logoTop - (row + 1) * px;
			int col = 0;
			while (col < LoadingLogo::width)
			{
				const int i = row * LoadingLogo::width + col;
				int run = 1;
				while (col + run < LoadingLogo::width
					&& std::memcmp(&LoadingLogo::pixels[i * 4], &LoadingLogo::pixels[(i + run) * 4], 4) == 0)
					run++;
				if (LoadingLogo::pixels[i * 4 + 3] != 0)
					rect(logoX + col * px, bottom, run * px, px, logoColor(i));
				col += run;
			}
		}
		//Must end off: CreateSubTextureThread's blit (UI frames make it during a game's
		//init) is clipped by the scissor test and never sets it.
		glDisable(GL_SCISSOR_TEST);
		Window::RenderWindow();
	}
	void Renderer2D::OnWindowResizeThread()
	{
		auto windowSize = Window::GetSize();
		for (auto& layer : m_layers)
		{
			if (layer.index == 0)
				continue;
			if (layer.fixedSize.x != 0)
				continue; //keeps its size

			if (layer.height == 0)
			{
				//The layer fit the window size
				layer.target->SetSize(EvenSize(windowSize));
			}
			else
			{
				//The layer has it's own size, but fit the window's aspect ratio
				//(an art layer's height is updated too, though Begin re-checks it every
				//frame, against the camera's render area of that frame)
				if (layer.followArt)
					layer.height = ArtLayerHeight(windowSize, layer.artUnzoom);
				layer.target->SetSize(FixedLayerSize(windowSize, layer.height));
			}
			//Reallocated: its content is undefined until the next clear. An offscreen
			//layer is cleared now: a compute dispatch may sample it before it's drawn again.
			layer.cleared = false;
			if (layer.offscreen)
			{
				layer.target->Clear();
				layer.cleared = true;
			}
		}
		if (m_postTarget)
			m_postTarget->SetSize(EvenSize(windowSize));
		if (m_postTargetB)
			m_postTargetB->SetSize(EvenSize(windowSize));
	}
	void Renderer2D::AddLayerThread(std::string name, unsigned int height, Material* material, bool followArt)
	{
		if (material == nullptr)
			material = m_defaultLayerMaterial;

		SetShaderUniformSampler(material->GetShader(), MAX_TEXTURE_INDEX);
		LayerID index = (LayerID)m_layers.size();
		std::vector<Vec2f> screenSpace{ { -1, -1 }, { 1, -1 }, { 1, 1 }, { -1, 1 } };
		sptr<VertexArray> layerVertexArray = GenerateLayerVertexArray(screenSpace, index);
		auto windowSize = Window::GetSize();
		sptr<RenderTexture> layer;
		if (height == 0)
		{
			layer = makesptr<RenderTexture>(EvenSize(windowSize));
		}
		else
		{
			layer = makesptr<RenderTexture>(FixedLayerSize(windowSize, height));
		}
		m_layers.push_back(RenderLayer{ .name = name, .index = index, .target = layer, .material = material,
			.vertexArray = layerVertexArray, .height = height, .followArt = followArt && height != 0 });
		m_renderLayers.push_back(&m_layers.back());

		m_lastLayerAdded = index;
	}
	void Renderer2D::AddOffscreenLayerThread(std::string name, uint32_t sampler2DIndex, Material* material, Vec2u size)
	{
		if (material == nullptr)
			material = m_defaultLayerMaterial;

		ASSERT_LOG_ERROR(bool(sampler2DIndex > 0 && sampler2DIndex < 16), "sampler2DIndex must be comprised between 1 and 15");
		ASSERT_LOG_ERROR(bool(m_offscreenLayers.size() < 15), "Number of Offscreen layers exceeded (max 15)");
		//Shares the layer index space with the visible layers (see AddLayer), so the
		//total is what has to stay under MAX_LAYERS. Free when the two caps above are
		//the binding ones, which is every case that fitted under the old half-split.
		ASSERT_LOG_ERROR(bool(m_layers.size() < MAX_LAYERS), "{0} offscreen layer, is over the max layer count: {1}.", name, MAX_LAYERS);

		LayerID index = (LayerID)m_layers.size();
		std::vector<Vec2f> screenSpace{ { -1, -1 }, { 1, -1 }, { 1, 1 }, { -1, 1 } };
		sptr<VertexArray> layerVertexArray = GenerateLayerVertexArray(screenSpace, index);
		auto windowSize = Window::GetSize();
		//Window-sized, or the fixed size AddOffscreenLayer gave (already even).
		sptr<RenderTexture> layer = makesptr<RenderTexture>(size.x != 0 ? size : EvenSize(windowSize));
		//Cleared now: a compute dispatch may sample it before anything is drawn into it.
		layer->Clear();
		glBindFramebuffer(GL_FRAMEBUFFER, 0);

		m_layers.push_back(RenderLayer{ .name = name, .index = index, .target = layer, .material = material,
			.vertexArray = layerVertexArray, .cleared = true, .offscreen = true, .fixedSize = size });
		m_offscreenLayers.push_back(OffscreenRenderLayer(layer, sampler2DIndex, index));

		m_lastLayerAdded = index;
	}
	void Renderer2D::CreateSubTextureThread(const Texture* source, Rect region)
	{
		m_createdTexture = new Texture(source, region);
	}
	void Renderer2D::Begin()
	{
		//Best blending setting for normal stuff
		glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);

		auto camera = Camera::main;
		m_rendering = true;

		//Of the layers, only the window is cleared every frame. Any other layer is
		//cleared on its first draw of the frame (BindLayerTarget): most layers are
		//empty most frames, and one nothing drew into isn't composited. The ones every
		//composite samples are cleared before the composites (ClearUnusedSampledLayers).
		for (auto& layer : m_layers)
			layer.active = false;
		m_layers[0].target->Clear();
		m_layers[0].cleared = true;

		//A stage is on while one of its passes isn't at zero uIntensity: a chain whose
		//passes are all off costs no post target clear, no pass and no full-window copy.
		m_postSceneOn = AnyPostPassOn(m_postScene);
		m_postFrameOn = AnyPostPassOn(m_postOverlay);
		if (PostOn())
		{
			if (!m_postTarget)
				m_postTarget = makesptr<RenderTexture>(EvenSize(Window::GetSize()));
			m_postTarget->Clear();
			SetRenderTarget(m_postTarget);
		}
		else
		{
			SetRenderTarget(Window::Instance());
		}
		//Scene data
		m_sceneUniform.camProjView = camera->GetProjectionMatrix() * camera->GetViewMatrix();
		m_sceneUniform.camZoom = camera->zoom * 2.f;
		m_sceneUniform.camAspectRatio = camera->GetAspectRatio();
		// Match the even-floored size the viewport/scissor actually use (see
		// Window::Bind / RenderTexture::Bind). Feeding the shader the raw window
		// size instead desyncs the per-fragment band math from the rasterized
		// rows and splits the bars asymmetrically on odd/scaled pixel sizes
		// (e.g. Steam Deck 1280x800 via gamescope).
		Vec2i winPx = { (int)Math::FloorToEven(Window::GetSize().x),
						(int)Math::FloorToEven(Window::GetSize().y) };
		Vec2u tgt = camera->GetTargetSize();
		auto contraints = camera->GetConstraints();
		m_sceneUniform.winSize = (Vec2f)winPx;
		m_sceneUniform.targetSize = (Vec2f)tgt;
		//Window space; BindLayerTarget moves it to a fixed-height layer's own pixels
		//(SetSceneSpace) and RenderLayers moves it back for the composites.
		m_sceneWinPx = Vec2u((unsigned int)winPx.x, (unsigned int)winPx.y);
		m_sceneTargetPx = (Vec2f)tgt;
		m_sceneSpace = m_sceneWinPx;

		//Art layers follow the camera's render area: a resize, a fullscreen toggle or
		//a constraint change moves it, so it's checked here, once a frame, before any
		//draw into them (a resize is a reallocation, so only when the height changes).
		for (auto& layer : m_layers)
		{
			if (!layer.followArt)
				continue;
			//Zoomed out, it follows Camera::zoom too (ArtUnzoom): an ease resizes it every
			//frame it changes the row count.
			unsigned int h = ArtLayerHeight(Window::GetSize(), layer.artUnzoom);
			if (h != layer.height)
				SetLayerHeightThread(layer.index, h, true);
		}
		m_sceneUniform.reduction = camera->GetReduction();
		m_sceneUniform.cropMask = 0;
		if (contraints.cropH)
			m_sceneUniform.cropMask |= (1 << 0);
		if (contraints.cropW)
			m_sceneUniform.cropMask |= (1 << 1);
		m_sceneUniformBuffer->SetData(&m_sceneUniform, sizeof(SceneBufferData), 0);

		//Pixel-perfect snapping state for DrawQuad. With pxStep constraints the
		//world->pixel scale is a whole number, but nothing forces quad corners
		//onto whole pixels: a centered origin on an odd-sized sprite puts the
		//corners on half units, which lands on half pixels at odd scales (1x,
		//3x...) and makes nearest sampling drop/double texel rows. DrawQuad
		//translates each quad to the nearest pixel of its target FBO.
		m_pxSnap = contraints.pxStep > 0;
		if (m_pxSnap)
		{
			auto camPos = camera->GetPosition();
			m_pxSnapCam = { camPos.x, camPos.y };
			m_pxSnapZoomRed = camera->zoom * camera->GetReduction();
			m_pxSnapWinH = (float)winPx.y;
		}

		// Authoritative letterbox: a hardware scissor on the centered target
		// rect, enforced on every window write (layer composite, post-process,
		// GPU particles, custom shaders). The per-fragment crop in the quad
		// shaders is now a redundant early-out. Scissor origin is bottom-left,
		// matching gl_FragCoord, so the band math above and the rect agree.
		if (contraints.cropW || contraints.cropH)
		{
			int x = 0, y = 0, w = winPx.x, h = winPx.y;
			if (contraints.cropW && (int)tgt.x < winPx.x)
			{
				w = (int)tgt.x;
				x = (winPx.x - w) / 2;
			}
			if (contraints.cropH && (int)tgt.y < winPx.y)
			{
				h = (int)tgt.y;
				y = (winPx.y - h) / 2;
			}
			Window::SetLetterbox(x, y, w, h);
		}
		else
			Window::ClearLetterbox();

		//ResetStats
		m_stats.drawCalls = 0;
		m_stats.quadCount = 0;

		StartBatches();
	}

	bool Renderer2D::AnyPostPassOn(const std::vector<Material*>& chain)
	{
		for (Material* pass : chain)
			if (pass->GetFloat("uIntensity", 1.f) != 0.f)
				return true;
		return false;
	}

	sptr<RenderTexture> Renderer2D::RunEffectChain(const std::vector<Material*>& chain, sptr<RenderTexture> src, bool endOnWindow)
	{
		//A pass at zero uIntensity is skipped: a post pass must leave the image as it is
		//at zero (AddPostProcessMaterial), so running it would only copy the frame. When
		//every pass is at zero but the frame must reach the window, the chain's last
		//pass still runs, as that copy.
		m_runPasses.clear();
		for (Material* pass : chain)
			if (pass->GetFloat("uIntensity", 1.f) != 0.f)
				m_runPasses.push_back(pass);
		if (m_runPasses.empty())
		{
			if (!endOnWindow || chain.empty())
				return src;
			m_runPasses.push_back(chain.back());
		}

		//Each pass covers the full screen and fully replaces its target, so no
		//per-target clear is needed, and blending is off: there is nothing under a
		//pass to blend with. It goes back on for the layer composites that follow.
		glDisable(GL_BLEND);

		//Reuse the screen layer's fullscreen NDC quad to drive every pass.
		auto& screenLayer = m_layers[0];
		GLuint indicesCount = screenLayer.vertexArray->GetIndexBuffer()->GetCount();

		size_t count = m_runPasses.size();
		sptr<RenderTexture> cur = src;

		for (size_t i = 0; i < count; i++)
		{
			bool last = (i + 1 == count);
			bool toWindow = last && endOnWindow;

			sptr<RenderTexture> dst = nullptr;
			if (toWindow)
			{
				Window::Instance()->Bind();
			}
			else
			{
				if (!m_postTargetB)
					m_postTargetB = makesptr<RenderTexture>(EvenSize(Window::GetSize()));
				dst = (cur == m_postTarget) ? m_postTargetB : m_postTarget;
				dst->Bind();
			}

			cur->BindTexture(0);
			screenLayer.vertexArray->Bind();
			m_runPasses[i]->Bind();
			glDrawElements(GL_TRIANGLES, indicesCount, GL_UNSIGNED_INT, 0);
			GPU_PROFILE(Stamp("post", m_runPasses[i]->GetShader()->GetName()));

			if (!toWindow)
				cur = dst;
		}

		glEnable(GL_BLEND);
		return endOnWindow ? nullptr : cur;
	}

	void Renderer2D::PostProcessPass()
	{
		//Pipeline: non-excluded layers are already composited into m_postTarget.
		//  Scene passes  -> excluded-layer (UI) composite -> Frame passes -> window.
		//Vignette-style Scene passes never touch the UI; noise-style Frame passes do.
		//Only the stages with a pass on (Begin): one all at zero is left out.
		bool hasScene = m_postSceneOn;
		bool hasOverlay = m_postFrameOn;

		if (hasOverlay)
		{
			//Scene chain must leave its result in a buffer so we can composite the UI
			//on top before the Frame chain processes the whole thing.
			sptr<RenderTexture> cur = m_postTarget;
			if (hasScene)
				cur = RunEffectChain(m_postScene, m_postTarget, false);

			cur->Bind();
			CompositeExcludedLayers();

			RunEffectChain(m_postOverlay, cur, true);
		}
		else
		{
			//No Frame stage: Scene chain writes straight to the window, then the UI
			//composites on top, unprocessed.
			RunEffectChain(m_postScene, m_postTarget, true);
			Window::Instance()->Bind();
			CompositeExcludedLayers();
		}
	}

	void Renderer2D::BindAuxLayerTextures()
	{
		//Put offscreen layer in according texture slots
		for (auto& offscreenLayer : m_offscreenLayers)
		{
			offscreenLayer.target->BindTexture(offscreenLayer.textureUnit);
		}

		//Expose registered layer depth attachments to additional sampler units.
		m_liveDepthMask = 0;
		for (auto& depthBind : m_layerDepthBindings)
		{
			if (depthBind.layer >= (LayerID)m_layers.size())
				continue;
			auto& src = m_layers[depthBind.layer];
			auto rt = std::dynamic_pointer_cast<RenderTexture>(src.target);
			if (!rt)
				continue;
			rt->BindDepthTexture(depthBind.samplerIndex);
			if (src.active)
				m_liveDepthMask |= 1 << depthBind.samplerIndex;
		}
	}

	void Renderer2D::CopyBelow(RenderLayer& layer)
	{
		//The target the composites go into is bound (the window, its minimized stand-in,
		//or a post target), its viewport the whole of it: copy that much.
		GLint fbo = 0;
		GLint viewport[4] = { 0, 0, 0, 0 };
		glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &fbo);
		glGetIntegerv(GL_VIEWPORT, viewport);
		Vec2u size((unsigned int)viewport[2], (unsigned int)viewport[3]);
		if (size.x == 0 || size.y == 0)
			return;
		if (!m_belowCopy)
			m_belowCopy = makesptr<RenderTexture>(size);
		else if (!(m_belowCopy->GetSize() == size))
			m_belowCopy->SetSize(size);

		//The window's letterbox scissor clips blits too: copy the whole target.
		GLboolean scissor = glIsEnabled(GL_SCISSOR_TEST);
		glDisable(GL_SCISSOR_TEST);
		glBindFramebuffer(GL_READ_FRAMEBUFFER, (GLuint)fbo);
		glBindFramebuffer(GL_DRAW_FRAMEBUFFER, m_belowCopy->GetFramebufferId());
		glBlitFramebuffer(viewport[0], viewport[1], viewport[0] + viewport[2], viewport[1] + viewport[3],
			0, 0, viewport[2], viewport[3], GL_COLOR_BUFFER_BIT, GL_NEAREST);
		glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)fbo);
		if (scissor)
			glEnable(GL_SCISSOR_TEST);
		m_belowCopy->BindTexture(layer.belowSlot);
		GPU_PROFILE(Stamp("below", layer.name));
	}

	void Renderer2D::CompositeLayer(RenderLayer& layer)
	{
		if (layer.belowSlot != 0)
			CopyBelow(layer);
		if (layer.downsampled)
			layer.downTarget->BindTexture(0);
		else
			std::static_pointer_cast<RenderTexture>(layer.target)->BindTexture(0);
		layer.vertexArray->Bind();
		layer.material->Bind();
		if (layer.material->m_liveDepthLocation >= 0)
			layer.material->GetShader()->SetUniform(layer.material->m_liveDepthLocation, m_liveDepthMask);
		GLuint indicesCount = layer.vertexArray->GetIndexBuffer()->GetCount();
		glDrawElements(GL_TRIANGLES, indicesCount, GL_UNSIGNED_INT, 0);
	}

	bool Renderer2D::DownsampleArtLayer(RenderLayer& layer)
	{
		if (!layer.followArt || layer.artUnzoom != ArtUnzoom::Smooth)
			return false;
		auto src = std::static_pointer_cast<RenderTexture>(layer.target);
		Vec2u srcSize = src->GetSize();
		Vec2u dstSize = EvenSize(Window::GetSize());
		//Only when the layer has more pixels than the window: smaller, it is magnified
		//(nearest, like any layer).
		if (dstSize.x == 0 || dstSize.y == 0 || srcSize.y <= dstSize.y)
			return false;

		if (!m_boxDownShader)
		{
			m_boxDownShader = new Shader(kBoxDownVS, kBoxDownFS, "art_box_down");
			m_boxDownRatioLoc = m_boxDownShader->GetUniformLocation("uRatio");
			m_boxDownShader->Bind();
			m_boxDownShader->SetUniform(m_boxDownShader->GetUniformLocation("uSrc"), 0);
			std::vector<Vec2f> screenSpace{ { -1, -1 }, { 1, -1 }, { 1, 1 }, { -1, 1 } };
			m_boxDownQuad = GenerateLayerVertexArray(screenSpace, 0);
		}
		if (!layer.downTarget)
			layer.downTarget = makesptr<RenderTexture>(dstSize);
		else if (!(layer.downTarget->GetSize() == dstSize))
			layer.downTarget->SetSize(dstSize);

		layer.downTarget->Bind();
		glDisable(GL_BLEND);
		glDisable(GL_DEPTH_TEST); //the composite's material sets its own again
		m_boxDownShader->Bind();
		m_boxDownShader->SetUniform(m_boxDownRatioLoc,
			Vec2f((float)srcSize.x / (float)dstSize.x, (float)srcSize.y / (float)dstSize.y));
		src->BindTexture(0);
		m_boxDownQuad->Bind();
		glDrawElements(GL_TRIANGLES, m_boxDownQuad->GetIndexBuffer()->GetCount(), GL_UNSIGNED_INT, 0);
		glEnable(GL_BLEND);
		return true;
	}

	void Renderer2D::BindLayerTarget(LayerID id)
	{
		RenderLayer& layer = m_layers[id];
		if (!layer.active)
		{
			layer.active = true;
			if (!layer.cleared)
				layer.target->Clear();
			layer.cleared = false;
		}
		layer.target->Bind();
		SetSceneSpace(layer);
	}

	void Renderer2D::SetSceneSpace(const RenderLayer& layer)
	{
		//A fixed-size offscreen layer: its own pixels, stretched over the window.
		if (layer.fixedSize.x != 0)
			SetSceneSpace(layer.fixedSize);
		//Window-sized: the window, full-size and offscreen layers.
		else if (layer.index == 0 || layer.offscreen || layer.height == 0)
			SetSceneSpace(m_sceneWinPx);
		else
			SetSceneSpace(FixedLayerSize(Window::GetSize(), layer.height));
	}

	void Renderer2D::SetSceneSpace(Vec2u size)
	{
		if (size == m_sceneSpace || m_sceneWinPx.x == 0 || m_sceneWinPx.y == 0)
			return;
		m_sceneSpace = size;
		//A fixed-height layer is stretched over the whole window when composited, so
		//the render area covers the same fraction of its pixels as of the window's:
		//scale it by layer pixels per window pixel, per axis. The shaders' crop then
		//compares gl_FragCoord (layer pixels) with a pad in layer pixels.
		Vec2f scale = { (float)size.x / (float)m_sceneWinPx.x, (float)size.y / (float)m_sceneWinPx.y };
		m_sceneUniform.winSize = (Vec2f)size;
		m_sceneUniform.targetSize = { m_sceneTargetPx.x * scale.x, m_sceneTargetPx.y * scale.y };
		m_sceneUniformBuffer->SetData(&m_sceneUniform, sizeof(SceneBufferData), 0);
	}

	void Renderer2D::ClearUnusedSampledLayers()
	{
		auto clearUnused = [](RenderLayer& layer)
			{
				if (layer.active || layer.cleared)
					return;
				layer.target->Clear();
				layer.cleared = true;
			};
		for (auto& offscreenLayer : m_offscreenLayers)
			clearUnused(m_layers[offscreenLayer.index]);
		for (auto& depthBind : m_layerDepthBindings)
		{
			if (depthBind.layer < (LayerID)m_layers.size())
				clearUnused(m_layers[depthBind.layer]);
		}
	}

	void Renderer2D::RenderLayers()
	{
		//Composites and post passes draw into window-sized targets.
		SetSceneSpace(m_sceneWinPx);
		ClearUnusedSampledLayers();
		GPU_PROFILE(Stamp("clear"));
		//Zoomed-out art layers (ArtUnzoom::Smooth) are box-downsampled first, the
		//post-excluded ones too: CompositeLayer then samples their window-sized copy.
		for (auto& layer : m_layers)
		{
			layer.downsampled = layer.active && layer.index != 0 && !layer.offscreen
				&& DownsampleArtLayer(layer);
			if (layer.downsampled)
			{
				GPU_PROFILE(Stamp("art downsample", layer.name));
			}
		}
		//Premultiplied alpha for nice blending between layers
		glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA,
			GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
		//Bind target framebuffer (the post target when a chain is active, else window)
		m_target->Bind();

		BindAuxLayerTextures();

		//When a post chain is active, post-excluded layers are composited later,
		//after the Scene-stage passes (see CompositeExcludedLayers / PostProcessPass).
		bool postActive = PostOn();

		//Draw every layers
		for (auto layer = m_layers.rbegin(); layer != m_layers.rend(); layer++)
		{
			if (!layer->active || layer->index == 0 || layer->offscreen)
				continue;
			if (postActive && layer->excludeFromPost)
				continue;

			CompositeLayer(*layer);
			GPU_PROFILE(Stamp("composite", layer->name));
		}
	}

	void Renderer2D::CompositeExcludedLayers()
	{
		//Composite post-excluded layers (UI/HUD) onto the currently bound framebuffer,
		//on top of the Scene-processed image. Premultiplied alpha, like the normal pass.
		//The caller binds the target FB beforehand.
		glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA,
			GL_ONE, GL_ONE_MINUS_SRC_ALPHA);

		BindAuxLayerTextures();

		for (auto layer = m_layers.rbegin(); layer != m_layers.rend(); layer++)
		{
			if (!layer->active || layer->index == 0 || layer->offscreen)
				continue;
			if (!layer->excludeFromPost)
				continue;

			CompositeLayer(*layer);
			GPU_PROFILE(Stamp("composite", layer->name));
		}
	}

	void Renderer2D::Flush(QuadBatch& batch)
	{
		//Send the vertex data from CPU to GPU
		uint32_t dataSize = (uint32_t)((uint8_t*)batch.quadPtr - (uint8_t*)batch.quadBase);
		if (dataSize <= 0)
			return;
		batch.quadBuffer->SetData(batch.quadBase, dataSize);

		for (uint32_t i = 0; i < batch.textureSlotIndex; i++)
		{
			glActiveTexture(GL_TEXTURE0 + i);
			glBindTexture(GL_TEXTURE_2D, batch.textureSlots[i]);
		}

		//Issue the draw call after binding adequat context
		BindLayerTarget(batch.layer.index);
		batch.vertexArray->Bind();
		batch.material->Bind();

		//The material's blend mode (RenderOptions::SetBlend). Alpha is the state every
		//other draw expects (Begin), so any other mode is set for this draw only.
		BlendMode blend = batch.material->GetRenderOptions()->GetBlend();
		if (blend == BlendMode::Additive)
		{
			//Sprite colour is straight (texture * tint): rgb += rgb * a. The target's alpha
			//is left as it is, so the premultiplied composite (ONE, ONE_MINUS_SRC_ALPHA)
			//adds the light over the layers below instead of covering them. No depth
			//written: a glow never hides what's drawn after it.
			glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE, GL_ZERO, GL_ONE);
			glDepthMask(GL_FALSE);
		}

		glDrawElements(GL_TRIANGLES, batch.indexCount, GL_UNSIGNED_INT, 0);

		if (blend != BlendMode::Alpha)
		{
			glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
			glDepthMask(GL_TRUE);
		}

		m_stats.drawCalls++;
	}

	Material* Renderer2D::CreateMaterial(Shader* shader, bool isLayer)
	{
		auto ins = Instance();
		Material* material = ins->m_materials.emplace_back(
			new Material(shader, (MaterialID)ins->m_materials.size(), isLayer));

		//A layer / post-process material composites its own fullscreen quad and can
		//never be a QuadRenderData::materialID, so it gets no batch on any layer —
		//only the render-thread uniform wiring it needs to be bound. Queueing a
		//batch for it used to cost one full batch PER EXISTING LAYER for nothing.
		if (isLayer)
		{
			ins->m_queue.thread.Queue(&Renderer2D::SetupMaterialThread, ins.get(), material);
			ins->Wait();
			return material;
		}

		//Register (not allocate) a quad batch on every layer
		for (auto& layer : ins->m_layers)
		{
			ins->m_queue.thread.Queue(&Renderer2D::CreateQuadBatchThread, ins.get(), layer, material);
		}
		ins->Wait();
		return material;

	}
	Texture* Renderer2D::CreateSubTexture(const Texture* source, Rect region)
	{
		auto ins = Instance();
		ins->m_queue.thread.Queue(&Renderer2D::CreateSubTextureThread, ins.get(), source, region);
		ins->Wait();
		return ins->m_createdTexture;

	}
	void Renderer2D::DrawQuad(const QuadRenderData& quad)
	{
#ifndef SANDCASTLE_DISTRIB
		//The pair must have been registered (CreateQuadBatchThread) or `batch`
		//below is a filler slot with a null material — or past the end of the
		//vector entirely. Both are UB in a distrib build; report it here instead.
		//The only ways to get here are a layer/post-process material used as a
		//quad material, or a hand-built QuadRenderData with a bogus id.
		auto& layerBatches = m_batches[(size_t)quad.layerID];
		if ((size_t)quad.materialID >= layerBatches.size()
			|| !layerBatches[(size_t)quad.materialID].registered)
		{
			LOG_ERROR("Quad pushed on layer {0} with material {1}, which has no batch there."
				" A layer/post-process material cannot draw quads. Quad dropped.",
				(uint32_t)quad.layerID, (uint32_t)quad.materialID);
			return;
		}
#endif
		auto& batch = m_batches[(size_t)quad.layerID][(size_t)quad.materialID];

		//Buffers are created on the first quad this pair ever receives, not when
		//the material is created: a batch is m_maxVertices * sizeof(QuadData) on
		//the GPU plus as much again on the CPU, and the large majority of
		//(layer, material) pairs never pair up. One predictable branch per quad
		//after the first frame. We are on the render thread, so the GL objects
		//are created on the context that owns them.
		if (!batch.allocated)
		{
			AllocateQuadBatch(batch);
			StartBatch(batch);
			batch.allocated = true;
		}

		float textureIndex = -1.0f;

		//Check if we still have space in the batch for more indices. A batch full before
		//the end of the frame draws everything batched so far, stamped as "sprites" so
		//"wait batching" stays the render thread's own time.
		if (batch.indexCount >= m_maxIndices)
		{
			GPU_PROFILE(Stamp("wait", "batching"));
			FlushBatches();
			GPU_PROFILE(Stamp("sprites"));
			StartBatches();
		}

		//Find if the texture has been used in the current batch
		for (uint32_t i = 1; i < batch.textureSlotIndex; i++)
		{
			if (batch.textureSlots[i] == quad.textureID)
			{
				textureIndex = (float)i;
				break;
			}
		}

		if (textureIndex < 0.0f)
		{
			//Check if there is still space for a texture (stamped like the full batch above)
			if (batch.textureSlotIndex >= MAX_TEXTURE_INDEX)
			{
				GPU_PROFILE(Stamp("wait", "batching"));
				FlushBatches();
				GPU_PROFILE(Stamp("sprites"));
				StartBatches();
			}

			//Set the current texture index
			textureIndex = (float)batch.textureSlotIndex;
			//Add the texture in the appropriate slot
			batch.textureSlots[batch.textureSlotIndex] = quad.textureID;
			//Increment the current index
			batch.textureSlotIndex++;
		}

		//Input the vertex data to CPU within the quad vertex array
		static Vec2f quadVertexPosition[4]
		{
			{-0.5f, -0.5f},
			{0.5f, -0.5f},
			{0.5f, 0.5f},
			{-0.5f, 0.5f}
		};
		Vec2f origin((float)quad.orgX, (float)quad.orgY);
		QuadData* firstVertex = batch.quadPtr;
		//Frame origin for iUvMin. Only meaningful for textured quads: for
		//type == 0 `uvs` holds a colour, so feed zero instead of garbage.
		Vec2f uvMin = quad.type == 0 ? Vec2f{ 0.f, 0.f } : Vec2f{ quad.uvs.x, quad.uvs.y };
		for (int i = 0; i < 4; i++)
		{
			auto vertPos = (quadVertexPosition[i] - origin);// *m_sceneUniform.reduction;
			batch.quadPtr->vertexPos = VertexPos(vertPos, quad.pos, quad.size, quad.rotation);
			batch.quadPtr->uv = Uv(quadVertexPosition[i], quad.type, quad.uvs);
			batch.quadPtr->color = quad.color;
			batch.quadPtr->texIndex = textureIndex;
			batch.quadPtr->uvMin = uvMin;

			//Incrementing the pointed value of the quad vertex array
			batch.quadPtr++;
		}

		if (m_pxSnap && quad.rotation == 0.f)
		{
			//Mirror of the GPU mapping (default.vert + ortho projection):
			//  pxX = 0.5 * VPW - S * (worldX - camX)
			//  pxY = 0.5 * VPH + S * (worldY - camY)
			//with S = zoom * reduction * VPH, VP even-floored. The 0.5 * VP terms
			//are whole pixels, so only the S term decides the fractional part.
			//The whole quad is translated by the delta of its first corner:
			//translation-only keeps the quad's size, and since the size maps to
			//whole pixels every corner aligns.
			//Only quads that CAN be texel-aligned are snapped: rotated or
			//fractional-pixel-sized quads (spinning/scaled particles, text
			//glyphs, load bars) gain nothing and would wobble by a pixel as
			//their corner drifts across rounding boundaries while moving.
			float fboH = m_pxSnapWinH;
			if (quad.layerID < (LayerID)m_layers.size() && m_layers[quad.layerID].fixedSize.y != 0)
				fboH = (float)m_layers[quad.layerID].fixedSize.y;
			else if (quad.layerID < (LayerID)m_layers.size() && m_layers[quad.layerID].height != 0)
				fboH = (float)Math::FloorToEven(m_layers[quad.layerID].height);
			float pxPerUnit = m_pxSnapZoomRed * fboH;
			//A zoomed-out art layer has one pixel per world unit, give or take its rows'
			//rounding (under 0.1%): its quads' sizes are checked against exactly 1, or a
			//64-unit sprite would miss the tolerance below by that rounding and go unsnapped.
			float sizePerUnit = pxPerUnit;
			if (quad.layerID < (LayerID)m_layers.size() && m_layers[quad.layerID].followArt
				&& std::abs(pxPerUnit - 1.f) < 0.01f)
				sizePerUnit = 1.f;
			float pxW = quad.size.x * sizePerUnit;
			float pxH = quad.size.y * sizePerUnit;
			bool wholeSize = std::abs(pxW - std::round(pxW)) < 0.001f
				&& std::abs(pxH - std::round(pxH)) < 0.001f;
			if (pxPerUnit > 0.f && wholeSize)
			{
				float px = -pxPerUnit * (firstVertex->vertexPos.x - m_pxSnapCam.x);
				float py = pxPerUnit * (firstVertex->vertexPos.y - m_pxSnapCam.y);
				float dx = -(std::round(px) - px) / pxPerUnit;
				float dy = (std::round(py) - py) / pxPerUnit;
				for (int i = 0; i < 4; i++)
				{
					firstVertex[i].vertexPos.x += dx;
					firstVertex[i].vertexPos.y += dy;
				}
			}
		}

		batch.indexCount += 6;
		batch.quadCount++;
		m_stats.quadCount++;
	}
	inline Vec2f Lerp2f(const Vec2f& a, const Vec2f& b, const Vec2f& t)
	{
		return {
			a.x + (b.x - a.x) * t.x,
			a.y + (b.y - a.y) * t.y
		};
	}
	Vec2f Renderer2D::Uv(const Vec2f& vert, int type, const Vec4f& uvOrColor) const
	{
		// localUV = iVertexPos.xy + 0.5
		Vec2f localUV = { vert.x + 0.5f, vert.y + 0.5f };

		if (type == 0)
		{
			// Untextured quad: use localUV directly
			return localUV;
		}
		else
		{
			// Sprite: interpolate between uvMin and uvMax
			Vec2f uvMin = { uvOrColor.x, uvOrColor.y };
			Vec2f uvMax = { uvOrColor.z, uvOrColor.w };
			return Lerp2f(uvMin, uvMax, localUV);
		}
	}

	Vec3f Renderer2D::VertexPos(const Vec2f& vert, const Vec3f& pos, const Vec2f& size, float rot) const
	{
		// Scale from unit quad to sprite size
		Vec3f scaled{
			vert.x * size.x,
			vert.y * size.y,
			0.0f
		};

		// Convert degrees to radians 
		const float rad = rot * 0.01745329252f;
		const float s = std::sin(rad);
		const float c = std::cos(rad);

		// 2D rotation around Z
		Vec3f rotated{
			c * scaled.x - s * scaled.y,
			s * scaled.x + c * scaled.y,
			0.0f
		};

		// World position
		Vec3f worldPos{
			rotated.x + pos.x,
			rotated.y + pos.y,
			rotated.z + pos.z
		};

		return worldPos;
	}

	void Renderer2D::DrawLine(LineRenderer& line, Transform& transform, LayerID layer)
	{
		if (line.GetPointCount() < 2)
			return;
		BindLayerTarget(layer);
		/*m_defaultLineShader->SetUniform("aTransform", transform.GetTransformMatrix());
		m_defaultLineShader->SetUniform("uIndexCount", (float)line.GetPointCount());
		m_defaultLineShader->SetUniform("uEndCapVertices", line.GetEndCapVertices());
		m_defaultLineShader->SetUniformArray("uWidth", line.GetWidthArray(), (int)line.GetPointCount());
		m_defaultLineShader->SetUniform("uColor", line.GetColor());*/
		m_defaultLineShader->BindUniformBlock("scene", 0);
		m_defaultLineShader->Bind();

		line.Bind();
		glDrawElements(GL_LINE_STRIP_ADJACENCY, (GLsizei)line.GetPointCount() + 2, GL_UNSIGNED_INT, 0);
	}

	void Renderer2D::DrawWire(WireRender& wire, Transform& transform, LayerID layer)
	{
		if (wire.GetPointCount() < 2)
			return;
		BindLayerTarget(layer);
		/*	m_defaultWireShader->SetUniform("aTransform", transform.GetTransformMatrix());
			m_defaultWireShader->SetUniform("uColor", wire.GetColor());
			m_defaultWireShader->BindUniformBlock("camera", 0);*/
		m_defaultWireShader->Bind();

		wire.Bind();

		glDrawArrays(GL_LINE_STRIP, 0, (GLsizei)wire.GetPointCount());
	}

	void Renderer2D::SetDefaultBatchMaterial(Material* material)
	{
		Instance()->m_defaultBatchMaterial = material;
	}

	GLuint Renderer2D::GetWhiteTextureId()
	{
		return Instance()->m_whiteTextureID;
	}

	Renderer2D::Statistics Renderer2D::GetStats()
	{
		return Instance()->m_stats;
	}

	const GpuProfiler::Profile& Renderer2D::GetGpuProfile()
	{
		return Instance()->m_gpuProfiler.GetProfile();
	}

	void Renderer2D::SaveScreenshot(const std::string& path)
	{
		std::lock_guard lock(s_screenshotLock);
		s_screenshotPaths.push_back(path);
		s_screenshotsPending++;
	}

	int Renderer2D::PendingScreenshots()
	{
		return s_screenshotsPending.load();
	}

	void Renderer2D::CaptureScreenshots()
	{
		std::vector<std::string> paths;
		{
			std::lock_guard lock(s_screenshotLock);
			if (s_screenshotPaths.empty())
				return;
			paths.swap(s_screenshotPaths);
		}
		int x = 0, y = 0, w = 0, h = 0;
		Window::GetSceneRect(x, y, w, h);
		if (w <= 0 || h <= 0)
		{
			LOG_WARN("SaveScreenshot: no frame to read ({0}x{1}), {2} screenshot(s) dropped.", w, h, paths.size());
			s_screenshotsPending -= (int)paths.size();
			return;
		}
		//The window's back buffer, which the frame just finished drawing into (its
		//stand-in while minimized: Window::Bind binds whichever the frame drew to).
		auto pixels = std::make_shared<std::vector<uint8_t>>((size_t)w * (size_t)h * 4);
		Window::Instance()->Bind();
		glPixelStorei(GL_PACK_ALIGNMENT, 1);
		glReadPixels(x, y, w, h, GL_RGBA, GL_UNSIGNED_BYTE, pixels->data());

		//Encoded off the render thread: GL rows run bottom up, and the window's alpha is
		//whatever the last pass wrote, so the file is opaque RGB, top row first.
		std::thread([pixels, w, h, paths = std::move(paths)]()
			{
				std::vector<uint8_t> rgb((size_t)w * (size_t)h * 3);
				for (int row = 0; row < h; ++row)
				{
					const uint8_t* src = pixels->data() + (size_t)(h - 1 - row) * (size_t)w * 4;
					uint8_t* dst = rgb.data() + (size_t)row * (size_t)w * 3;
					for (int col = 0; col < w; ++col)
					{
						dst[col * 3 + 0] = src[col * 4 + 0];
						dst[col * 3 + 1] = src[col * 4 + 1];
						dst[col * 3 + 2] = src[col * 4 + 2];
					}
				}
				for (const std::string& path : paths)
				{
					std::error_code ec;
					const std::filesystem::path parent = std::filesystem::path(path).parent_path();
					if (!parent.empty())
						std::filesystem::create_directories(parent, ec);
					if (!stbi_write_png(path.c_str(), w, h, 3, rgb.data(), w * 3))
						LOG_WARN("SaveScreenshot: could not write {0}", path);
					s_screenshotsPending--;
				}
			}).detach();
	}

	void Renderer2D::StartBatch(QuadBatch& batch)
	{
		//Reset vertex array data
		batch.quadPtr = batch.quadBase;

		//Reset counter
		batch.indexCount = 0;
		batch.quadCount = 0;

		//Reset texture slot index
		batch.textureSlotIndex = 1;
	}

	void Renderer2D::StartBatches()
	{
		for (int i = MAX_LAYERS - 1; i >= 0; i--)
		{
			for (auto& batch : m_batches[i])
			{
				if (batch.allocated)
					StartBatch(batch);
			}
		}
	}

	void Renderer2D::FlushBatches()
	{
		//On each layer, the Alpha batches first, then the others (Additive): light adds
		//over the sprites it lies on whatever order the materials were created in, and
		//with the depth test on, Alpha sprites in front of it still hide it.
		for (int i = MAX_LAYERS - 1; i >= 0; i--)
		{
			for (int pass = 0; pass < 2; pass++)
			{
				for (auto& batch : m_batches[i])
				{
					if (!batch.allocated)
						continue;
					bool alpha = batch.material->GetRenderOptions()->GetBlend() == BlendMode::Alpha;
					if (alpha == (pass == 0))
						Flush(batch);
				}
			}
		}
	}

	void Renderer2D::OnWindowResize(Vec2u size)
	{
		Wait();
		m_queue.thread.Queue(&Renderer2D::OnWindowResizeThread, this);
	}

	void Renderer2D::Wait()
	{
		m_queue.thread.Wait();
	}

	void Renderer2D::Process()
	{
		if ((!Window::GetRenderWhenMinimized() && Window::GetMinimized()) || Camera::main == nullptr)
		{
			//No frame this time, but whatever pushes quads or GPU spawns itself (only the
			//sprite pass checks for a minimized window) pushed them anyway. Drop them: they
			//would pile up for as long as frames are skipped, and the first frame drawn
			//after would draw every one of them. No wait: the render thread only reads the
			//other side of both double buffers.
			m_queue.DropPending();
			for (auto& sys : m_gpuSystems)
				if (sys)
					sys->DropSpawns();
			//Compute is never dropped: its commands run in a compute-only pass, which also
			//picks up the readbacks in flight. Nothing to do (no compute used): no wait.
			if (ComputeRuntime::NeedsPass())
			{
				Wait();
				if (ComputeRuntime::Swap())
					m_queue.thread.Queue(&Renderer2D::ComputeOnlyThread, this);
			}
			return;
		}
#ifdef SC_PROFILING
		{
			//The main thread waiting for the render thread's previous frame (Profiling::GetFrameClocks).
			const auto waitStart = std::chrono::steady_clock::now();
			Wait();
			Profiling::RecordRenderWait(std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - waitStart).count());
		}
#else
		Wait();
#endif
		m_queue.Swap();
		ComputeRuntime::Swap();
		//Flip every GPU pool's spawn queue while the render thread is idle, and
		//snapshot the frame delta the simulation step will integrate with.
		for (auto& sys : m_gpuSystems)
			if (sys)
				sys->SwapSpawns();
		m_gpuFrameDelta = (float)Time::Delta();
		m_queue.thread.Queue(&Renderer2D::RenderThread, this);
	}

	sptr<VertexArray> Renderer2D::GenerateLayerVertexArray(const std::vector<Vec2f>& screenSpace, LayerID layer)
	{
		//Create a vertex array for a layer

		//The screen coordinates the layer will be rendered into.
		float layerVertices[]
		{
		screenSpace[0].x, screenSpace[0].y, 0.f,  0.0, 0.0,
		screenSpace[1].x, screenSpace[1].y, 0.f,  1.0, 0.0,
		screenSpace[2].x, screenSpace[2].y, 0.f,  1.0, 1.0,
		screenSpace[3].x, screenSpace[3].y, 0.f,  0.0, 1.0,
		};

		AttributeLayout layout({
			{ ShaderDataType::Vec3f, "aPosition" },
			{ ShaderDataType::Vec2f, "aTexCoords" } });
		sptr<VertexBuffer> layerVertexBuffer = makesptr<VertexBuffer>(layerVertices, sizeof(layerVertices), layout);

		uint32_t layerIndices[]
		{
			0, 1, 2,
			2, 3, 0
		};

		sptr<IndexBuffer> layerIndexBuffer = makesptr<IndexBuffer>(layerIndices, 6, GL_STATIC_DRAW);

		return makesptr<VertexArray>(layerVertexBuffer, layerIndexBuffer);
	}

	GpuParticleSystemId Renderer2D::CreateGpuParticleSystem(const GpuParticleSystemDesc& desc)
	{
		auto ins = Instance();
		auto system = makesptr<GpuParticleSystem>(desc); // main thread: snapshots the sprite

		//Mutate the systems list only while the render thread is idle (it iterates the
		//list in RenderGpuParticles / Process), then allocate its GL objects there.
		ins->Wait();
		GpuParticleSystemId id = GpuParticleSystemInvalid;
		for (GpuParticleSystemId i = 0; i < (GpuParticleSystemId)ins->m_gpuSystems.size(); i++)
		{
			if (!ins->m_gpuSystems[i])
			{
				id = i;
				break;
			}
		}
		if (id == GpuParticleSystemInvalid)
		{
			id = (GpuParticleSystemId)ins->m_gpuSystems.size();
			ins->m_gpuSystems.push_back(nullptr);
		}
		ins->m_gpuSystems[id] = system;

		ins->m_queue.thread.Queue(&Renderer2D::CreateGpuParticleSystemThread, ins.get(), system);
		ins->Wait();
		return id;
	}

	void Renderer2D::EmitGpuParticle(GpuParticleSystemId id, const GpuParticleSpawn& spawn)
	{
		auto ins = Instance();
		if (id >= (GpuParticleSystemId)ins->m_gpuSystems.size())
			return;
		auto& sys = ins->m_gpuSystems[id];
		if (sys)
			sys->Emit(spawn);
	}

	void Renderer2D::DestroyGpuParticleSystem(GpuParticleSystemId id)
	{
		auto ins = Instance();
		if (id >= (GpuParticleSystemId)ins->m_gpuSystems.size())
			return;
		ins->Wait();
		auto sys = ins->m_gpuSystems[id];
		if (!sys)
			return;
		ins->m_gpuSystems[id] = nullptr; // stop iterating it immediately
		ins->m_queue.thread.Queue(&Renderer2D::DestroyGpuParticleSystemThread, ins.get(), sys);
		ins->Wait();
	}

	void Renderer2D::SetGpuParticleGravity(GpuParticleSystemId id, Vec2f gravity)
	{
		auto ins = Instance();
		if (id < (GpuParticleSystemId)ins->m_gpuSystems.size() && ins->m_gpuSystems[id])
			ins->m_gpuSystems[id]->SetGravity(gravity);
	}

	void Renderer2D::SetGpuParticleDrag(GpuParticleSystemId id, float drag)
	{
		auto ins = Instance();
		if (id < (GpuParticleSystemId)ins->m_gpuSystems.size() && ins->m_gpuSystems[id])
			ins->m_gpuSystems[id]->SetDrag(drag);
	}

	void Renderer2D::SetGpuParticleBlend(GpuParticleSystemId id, GpuParticleBlend blend)
	{
		auto ins = Instance();
		if (id < (GpuParticleSystemId)ins->m_gpuSystems.size() && ins->m_gpuSystems[id])
			ins->m_gpuSystems[id]->SetBlend(blend);
	}

	void Renderer2D::SetGpuParticleSizeEase(GpuParticleSystemId id, GpuParticleSizeEase ease)
	{
		auto ins = Instance();
		if (id < (GpuParticleSystemId)ins->m_gpuSystems.size() && ins->m_gpuSystems[id])
			ins->m_gpuSystems[id]->SetSizeEase(ease);
	}

	void Renderer2D::SetGpuParticleJitter(GpuParticleSystemId id, float amplitude, float frequency)
	{
		auto ins = Instance();
		if (id < (GpuParticleSystemId)ins->m_gpuSystems.size() && ins->m_gpuSystems[id])
			ins->m_gpuSystems[id]->SetJitter(amplitude, frequency);
	}

	void Renderer2D::SetGpuParticleWind(GpuParticleSystemId id, const Rect& worldRect, const float* velocities, uint32_t width, uint32_t height)
	{
		auto ins = Instance();
		if (id < (GpuParticleSystemId)ins->m_gpuSystems.size() && ins->m_gpuSystems[id])
			ins->m_gpuSystems[id]->SetWind(worldRect, velocities, width, height);
	}

	void Renderer2D::SetGpuParticleWindTexture(GpuParticleSystemId id, ComputeTexture texture, const Rect& worldRect)
	{
		auto ins = Instance();
		if (id < (GpuParticleSystemId)ins->m_gpuSystems.size() && ins->m_gpuSystems[id])
			ins->m_gpuSystems[id]->SetWindTexture(worldRect, texture);
	}

	void Renderer2D::ClearGpuParticleWind(GpuParticleSystemId id)
	{
		auto ins = Instance();
		if (id < (GpuParticleSystemId)ins->m_gpuSystems.size() && ins->m_gpuSystems[id])
			ins->m_gpuSystems[id]->ClearWind();
	}

	void Renderer2D::SetGpuParticleWindFactor(GpuParticleSystemId id, float factor)
	{
		auto ins = Instance();
		if (id < (GpuParticleSystemId)ins->m_gpuSystems.size() && ins->m_gpuSystems[id])
			ins->m_gpuSystems[id]->SetWindFactor(factor);
	}

	void Renderer2D::EnsureGpuParticleShaders()
	{
		if (m_gpuShaders.ready)
			return;
		m_gpuShaders = GpuParticleSystem::CompileShaders(m_sceneUniformBinding);
	}

	void Renderer2D::CreateGpuParticleSystemThread(sptr<GpuParticleSystem> system)
	{
		EnsureGpuParticleShaders();
		system->InitGL();
	}

	void Renderer2D::DestroyGpuParticleSystemThread(sptr<GpuParticleSystem> system)
	{
		system->DestroyGL();
	}

	void Renderer2D::RenderGpuParticles()
	{
		//Pure addition: with no pool created the shaders are never compiled and this
		//returns before touching any GL state, so legacy frames are byte-identical.
		if (!m_gpuShaders.ready)
			return;

		//Every pool drains its spawn queue each frame. A pool whose particles have all
		//died is then left out entirely: no simulation, no draw, and its layer isn't
		//bound for it (an empty layer isn't composited).
		bool depthSaved = false;
		GLboolean depthTest = GL_FALSE;
		for (auto& sys : m_gpuSystems)
		{
			if (!sys || sys->GetLayer() >= (LayerID)m_layers.size())
				continue;
			sys->ApplySpawns();
			if (!sys->HasLiveParticles())
				continue;
			if (!depthSaved)
			{
				//Particles are painter's-ordered 2D: no depth test, which also leaves the
				//depth buffer unwritten. Restored below, as we found it.
				depthTest = glIsEnabled(GL_DEPTH_TEST);
				glDisable(GL_DEPTH_TEST);
				depthSaved = true;
			}
			LayerID lid = sys->GetLayer();
			BindLayerTarget(lid);
			if (sys->HasWind())
				GpuParticleSystem::CompileWindShader(m_gpuShaders); //once, the first time a pool has wind
			if (GpuParticleSystem::IsGeometryShaderOn())
				GpuParticleSystem::CompileGeometryShader(m_gpuShaders); //once, for measuring (before #73)
			sys->Update(m_gpuShaders, m_gpuFrameDelta); // transform-feedback sim
			sys->Render(m_gpuShaders);                  // draw into the bound layer
			GPU_PROFILE(Stamp("particles", m_layers[lid].name));
		}
		if (depthSaved && depthTest)
			glEnable(GL_DEPTH_TEST);
	}

	void Renderer2D::SetErrorCountShown(bool shown)
	{
#ifdef SC_IMGUI
		s_errorCountShown.store(shown, std::memory_order_relaxed);
#else
		(void)shown;
#endif
	}

	void Renderer2D::SetGlErrorCheck(bool on)
	{
#ifndef SANDCASTLE_DISTRIB
		if (on)
			s_glErrorCheckFresh.store(true, std::memory_order_relaxed);
		const bool was = s_glErrorCheck.exchange(on, std::memory_order_relaxed);
		if (on != was)
			LOG_INFO("GL error check {0}.", on ? "on: glGetError after each render phase" : "off");
#else
		(void)on;
#endif
	}

	bool Renderer2D::IsGlErrorCheckOn()
	{
#ifndef SANDCASTLE_DISTRIB
		return s_glErrorCheck.load(std::memory_order_relaxed);
#else
		return false;
#endif
	}

	bool Renderer2D::IsErrorCountShown()
	{
#ifdef SC_IMGUI
		return s_errorCountShown.load(std::memory_order_relaxed);
#else
		return false;
#endif
	}
}
