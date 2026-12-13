#include "pch.h"

#include <algorithm>
#include <cfloat>
#include <cstring>
#include "SandCastle/Render/GpuParticleSystem.h"
#include "SandCastle/Render/Shader.h"
#include "SandCastle/Render/Sprite.h"
#include "SandCastle/Render/Texture.h"
#include "SandCastle/Core/Log.h"
#include "ComputeRuntime.h"

namespace SandCastle
{
	//------------------------------------------------------------------------------
	// GLSL (compiled from source strings, like Window's cursor shader — these are
	// engine-internal and never live in the asset folder).
	//------------------------------------------------------------------------------

	// Update pass: pure simulation. Vertex shader integrates one particle and writes
	// the next state through transform feedback; rasterizer is discarded so the
	// fragment stage is a stub.
	static const char* kUpdateVS = R"(#version 330 core
layout(location = 0) in vec4 iPosAge;
layout(location = 1) in vec4 iVelLifeSize;
layout(location = 2) in vec4 iColorStart;
layout(location = 3) in vec4 iColorEnd;
layout(location = 4) in vec4 iRot;

uniform float uDt;
uniform vec2  uGravity;
uniform float uDrag;
#ifdef SC_WIND
uniform sampler2D uWind;     // RG = velocity, world units/s
uniform vec4  uWindRect;     // (left, bottom, 1/width, 1/height) of the world rect it covers
uniform float uWindFactor;
#endif

out vec4 oPosAge;
out vec4 oVelLifeSize;
out vec4 oColorStart;
out vec4 oColorEnd;
out vec4 oRot;

void main()
{
    float life = iVelLifeSize.z;
    float age  = iPosAge.w;
    vec2  vel  = iVelLifeSize.xy;
    vec3  pos  = iPosAge.xyz;
    float rotation = iRot.x;

    // Dead / never-spawned slots (life <= 0) are frozen so they never drift; the
    // CPU ring overwrites them in place on reuse.
    if (life > 0.0)
    {
        age += uDt;
        vel += uGravity * uDt;
        vel *= max(0.0, 1.0 - uDrag * uDt);
        vec2 move = vel;
#ifdef SC_WIND
        // Wind carries the particle (added to this step's motion, not to its
        // velocity). Outside the rect: no wind.
        vec2 uv = (pos.xy - uWindRect.xy) * uWindRect.zw;
        if (all(greaterThanEqual(uv, vec2(0.0))) && all(lessThanEqual(uv, vec2(1.0))))
            move += textureLod(uWind, uv, 0.0).rg * uWindFactor;
#endif
        pos.xy += move * uDt;
        rotation += iRot.y * uDt;
    }

    oPosAge      = vec4(pos, age);
    oVelLifeSize = vec4(vel, life, iVelLifeSize.w);
    oColorStart  = iColorStart;
    oColorEnd    = iColorEnd;
    oRot         = vec4(rotation, iRot.y, iRot.z, iRot.w);
}
)";

	// Stub fragment for the update program (rasterizer discard keeps it from running,
	// but the program must still link).
	static const char* kUpdateFS = R"(#version 330 core
void main() {}
)";

	// Render pass (#73): one instance per particle slot, 4 vertices each (a triangle
	// strip). The particle's attributes advance per instance (divisor 1, the draw's base
	// instance is the range's first slot); gl_VertexID picks the corner. Same maths, same
	// corners and the same strip order as the geometry shader below, so the same picture.
	// A dead / empty slot puts its 4 corners on one point outside the clip volume: no
	// fragment. No geometry shader: they're slow on AMD GPUs (the Steam Deck's).
	static const char* kRenderInstancedVS = R"(#version 330 core
layout(location = 0) in vec4 iPosAge;
layout(location = 1) in vec4 iVelLifeSize;
layout(location = 2) in vec4 iColorStart;
layout(location = 3) in vec4 iColorEnd;
layout(location = 4) in vec4 iRot;

layout(std140) uniform scene
{
    mat4  camProjView;
    float camZoom;
    float camAspectRatio;
    vec2  winSize;
    vec2  targetSize;
    int   cropMask;
    float reduction;
};

uniform vec4  uAtlas;       // (uMin, vMin, uMax, vMax)
uniform int   uSizeEase;    // 0 linear, 1 quadIn, 2 quadOut
uniform float uJitterAmp;   // world units of perpendicular wobble
uniform float uJitterFreq;  // wobble speed (radians/sec)

out vec2 gUv;
out vec4 gColor;

void main()
{
    float life = iVelLifeSize.z;
    float age  = iPosAge.w;
    if (life <= 0.0 || age < 0.0 || age >= life)
    {
        // Dead / empty: a degenerate quad outside the clip volume -> culled.
        gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
        gUv = vec2(0.0);
        gColor = vec4(0.0);
        return;
    }

    float t = age / life;
    gColor = mix(iColorStart, iColorEnd, t);

    // Size lerp sizeStart -> sizeEnd with selectable easing.
    float te = t;
    if (uSizeEase == 1)      te = t * t;          // QuadIn  (slow then fast)
    else if (uSizeEase == 2) te = t * (2.0 - t);  // QuadOut (fast then slow)
    float size = mix(iVelLifeSize.w, iRot.w, te);

    float h   = 0.5 * size;
    float rad = radians(iRot.x);
    float c   = cos(rad);
    float s   = sin(rad);
    vec2 right = vec2(c, s) * h;
    vec2 up    = vec2(-s, c) * h;
    vec3 p     = iPosAge.xyz;

    // Perpendicular jitter: oscillate across the direction of travel. A two-sine
    // sum + per-particle seed phase reads as organic noise across the swarm,
    // while each particle wobbles smoothly. Render-only (doesn't accumulate in sim).
    if (uJitterAmp > 0.0)
    {
        vec2 vel = iVelLifeSize.xy;
        vec2 dir = (dot(vel, vel) > 1e-6) ? normalize(vel) : vec2(0.0, 1.0);
        vec2 perp = vec2(-dir.y, dir.x);
        float ph = iRot.z * 6.2831853;
        float j = sin(uJitterFreq * age + ph) + 0.5 * sin(uJitterFreq * 2.17 * age + ph * 1.7);
        p.xy += perp * (uJitterAmp * j);
    }

    // Corner of the strip, in the geometry shader's order:
    // 0 (-right, -up), 1 (+right, -up), 2 (-right, +up), 3 (+right, +up).
    bool px = (gl_VertexID & 1) != 0;
    bool py = (gl_VertexID & 2) != 0;
    // Added in the geometry shader's order ((p - right) - up), for the same rounding.
    vec2 q = p.xy + (px ? right : -right);
    q += (py ? up : -up);
    gUv = vec2(px ? uAtlas.z : uAtlas.x, py ? uAtlas.w : uAtlas.y);

    // Match the quad shader's world->clip transform EXACTLY: positions are scaled
    // by reduction*camZoom before camProjView (which is built for that scaled
    // space). Skipping this magnifies everything by 1/(reduction*camZoom).
    float worldScale = reduction * camZoom;
    gl_Position = camProjView * vec4(vec3(q, p.z) * worldScale, 1.0);
}
)";

	// Render pass through a geometry shader (before #73; kept for measuring, see
	// GpuParticleSystem::SetGeometryShader): pass particle state through to the GS.
	static const char* kRenderVS = R"(#version 330 core
layout(location = 0) in vec4 iPosAge;
layout(location = 1) in vec4 iVelLifeSize;
layout(location = 2) in vec4 iColorStart;
layout(location = 3) in vec4 iColorEnd;
layout(location = 4) in vec4 iRot;

out vec3  vPos;
out float vAge;
out float vLife;
out float vSizeStart;
out float vSizeEnd;
out float vRot;
out float vSeed;
out vec2  vVel;
out vec4  vColorStart;
out vec4  vColorEnd;

void main()
{
    vPos        = iPosAge.xyz;
    vAge        = iPosAge.w;
    vLife       = iVelLifeSize.z;
    vSizeStart  = iVelLifeSize.w;
    vSizeEnd    = iRot.w;
    vRot        = iRot.x;
    vSeed       = iRot.z;
    vVel        = iVelLifeSize.xy;
    vColorStart = iColorStart;
    vColorEnd   = iColorEnd;
}
)";

	// Expand each live point into a camera-facing quad. Dead/empty particles emit no
	// vertices (culled here). camProjView comes from the shared scene UBO, exactly
	// like the quad shaders.
	static const char* kRenderGS = R"(#version 330 core
layout(points) in;
layout(triangle_strip, max_vertices = 4) out;

in vec3  vPos[];
in float vAge[];
in float vLife[];
in float vSizeStart[];
in float vSizeEnd[];
in float vRot[];
in float vSeed[];
in vec2  vVel[];
in vec4  vColorStart[];
in vec4  vColorEnd[];

layout(std140) uniform scene
{
    mat4  camProjView;
    float camZoom;
    float camAspectRatio;
    vec2  winSize;
    vec2  targetSize;
    int   cropMask;
    float reduction;
};

uniform vec4  uAtlas;       // (uMin, vMin, uMax, vMax)
uniform int   uSizeEase;    // 0 linear, 1 quadIn, 2 quadOut
uniform float uJitterAmp;   // world units of perpendicular wobble
uniform float uJitterFreq;  // wobble speed (radians/sec)

out vec2 gUv;
out vec4 gColor;

void main()
{
    float life = vLife[0];
    float age  = vAge[0];
    if (life <= 0.0 || age < 0.0 || age >= life)
        return; // dead / empty -> cull

    float t = age / life;
    gColor = mix(vColorStart[0], vColorEnd[0], t);

    // Size lerp sizeStart -> sizeEnd with selectable easing.
    float te = t;
    if (uSizeEase == 1)      te = t * t;          // QuadIn  (slow then fast)
    else if (uSizeEase == 2) te = t * (2.0 - t);  // QuadOut (fast then slow)
    float size = mix(vSizeStart[0], vSizeEnd[0], te);

    float h   = 0.5 * size;
    float rad = radians(vRot[0]);
    float c   = cos(rad);
    float s   = sin(rad);
    vec2 right = vec2(c, s) * h;
    vec2 up    = vec2(-s, c) * h;
    vec3 p     = vPos[0];

    // Perpendicular jitter: oscillate across the direction of travel. A two-sine
    // sum + per-particle seed phase reads as organic noise across the swarm,
    // while each particle wobbles smoothly. Render-only (doesn't accumulate in sim).
    if (uJitterAmp > 0.0)
    {
        vec2 vel = vVel[0];
        vec2 dir = (dot(vel, vel) > 1e-6) ? normalize(vel) : vec2(0.0, 1.0);
        vec2 perp = vec2(-dir.y, dir.x);
        float ph = vSeed[0] * 6.2831853;
        float j = sin(uJitterFreq * age + ph) + 0.5 * sin(uJitterFreq * 2.17 * age + ph * 1.7);
        p.xy += perp * (uJitterAmp * j);
    }

    // Match the quad shader's world->clip transform EXACTLY: positions are scaled
    // by reduction*camZoom before camProjView (which is built for that scaled
    // space). Skipping this magnifies everything by 1/(reduction*camZoom).
    float worldScale = reduction * camZoom;

    gl_Position = camProjView * vec4(vec3(p.xy - right - up, p.z) * worldScale, 1.0);
    gUv = vec2(uAtlas.x, uAtlas.y); EmitVertex();

    gl_Position = camProjView * vec4(vec3(p.xy + right - up, p.z) * worldScale, 1.0);
    gUv = vec2(uAtlas.z, uAtlas.y); EmitVertex();

    gl_Position = camProjView * vec4(vec3(p.xy - right + up, p.z) * worldScale, 1.0);
    gUv = vec2(uAtlas.x, uAtlas.w); EmitVertex();

    gl_Position = camProjView * vec4(vec3(p.xy + right + up, p.z) * worldScale, 1.0);
    gUv = vec2(uAtlas.z, uAtlas.w); EmitVertex();

    EndPrimitive();
}
)";

	static const char* kRenderFS = R"(#version 330 core
in vec2 gUv;
in vec4 gColor;

uniform sampler2D uTexture;

out vec4 FragColor;

void main()
{
    vec4 col = texture(uTexture, gUv) * gColor;
    if (col.a < 0.003)
        discard;
    FragColor = col;
}
)";

	//------------------------------------------------------------------------------

	GpuParticleShaders GpuParticleSystem::CompileShaders(GLuint sceneUniformBinding)
	{
		GpuParticleShaders s;

		s.update = new Shader(kUpdateVS, kUpdateFS,
			{ "oPosAge", "oVelLifeSize", "oColorStart", "oColorEnd", "oRot" }, true, "gpu_particle_update");
		s.render = new Shader(kRenderInstancedVS, kRenderFS, "gpu_particle_render");

		s.uDt = s.update->GetUniformLocation("uDt");
		s.uGravity = s.update->GetUniformLocation("uGravity");
		s.uDrag = s.update->GetUniformLocation("uDrag");

		s.uAtlas = s.render->GetUniformLocation("uAtlas");
		s.uTexture = s.render->GetUniformLocation("uTexture");
		s.uSizeEase = s.render->GetUniformLocation("uSizeEase");
		s.uJitterAmp = s.render->GetUniformLocation("uJitterAmp");
		s.uJitterFreq = s.render->GetUniformLocation("uJitterFreq");
		s.render->BindUniformBlock("scene", (GLint)sceneUniformBinding);
		s.sceneBinding = sceneUniformBinding;

		s.ready = true;
		return s;
	}

	void GpuParticleSystem::CompileGeometryShader(GpuParticleShaders& s)
	{
		if (s.renderGs)
			return;
		s.renderGs = new Shader(kRenderVS, kRenderGS, kRenderFS, "gpu_particle_render_gs");
		s.gAtlas = s.renderGs->GetUniformLocation("uAtlas");
		s.gTexture = s.renderGs->GetUniformLocation("uTexture");
		s.gSizeEase = s.renderGs->GetUniformLocation("uSizeEase");
		s.gJitterAmp = s.renderGs->GetUniformLocation("uJitterAmp");
		s.gJitterFreq = s.renderGs->GetUniformLocation("uJitterFreq");
		s.renderGs->BindUniformBlock("scene", (GLint)s.sceneBinding);
	}

	void GpuParticleSystem::CompileWindShader(GpuParticleShaders& s)
	{
		if (s.updateWind)
			return;
		//The same source with SC_WIND defined right after the #version line, so pools
		//without wind keep the program they always had.
		std::string vs = kUpdateVS;
		const size_t eol = vs.find('\n');
		vs.insert(eol + 1, "#define SC_WIND\n");
		s.updateWind = new Shader(vs, kUpdateFS,
			{ "oPosAge", "oVelLifeSize", "oColorStart", "oColorEnd", "oRot" }, true, "gpu_particle_update_wind");
		s.wDt = s.updateWind->GetUniformLocation("uDt");
		s.wGravity = s.updateWind->GetUniformLocation("uGravity");
		s.wDrag = s.updateWind->GetUniformLocation("uDrag");
		s.wTexture = s.updateWind->GetUniformLocation("uWind");
		s.wRect = s.updateWind->GetUniformLocation("uWindRect");
		s.wFactor = s.updateWind->GetUniformLocation("uWindFactor");
	}

	//SetLiveSpan: on by default (the passes cover the live span, not the capacity).
	static std::atomic<bool> s_liveSpan{ true };

	void GpuParticleSystem::SetLiveSpan(bool on)
	{
		s_liveSpan.store(on, std::memory_order_relaxed);
	}

	bool GpuParticleSystem::IsLiveSpanOn()
	{
		return s_liveSpan.load(std::memory_order_relaxed);
	}

	//SetGeometryShader: off by default (instanced quads, #73).
	static std::atomic<bool> s_geometryShader{ false };

	void GpuParticleSystem::SetGeometryShader(bool on)
	{
		s_geometryShader.store(on, std::memory_order_relaxed);
	}

	bool GpuParticleSystem::IsGeometryShaderOn()
	{
		return s_geometryShader.load(std::memory_order_relaxed);
	}

	GpuParticleSystem::GpuParticleSystem(const GpuParticleSystemDesc& desc)
	{
		m_capacity = desc.capacity ? desc.capacity : 1;
		m_layer = desc.layer;
		m_gravity = desc.gravity;
		m_drag = desc.drag;
		m_blend = desc.blend;
		m_sizeEase = desc.sizeEase;
		m_jitterAmp = desc.jitterAmplitude;
		m_jitterFreq = desc.jitterFrequency;
		m_windFactor = desc.windFactor;
		if (desc.sprite)
		{
			m_atlas = desc.sprite->GetUVs();
			if (desc.sprite->GetTexture())
				m_textureID = desc.sprite->GetTexture()->GetId();
		}
	}

	void GpuParticleSystem::Emit(const GpuParticleSpawn& spawn)
	{
		if (spawn.life <= 0.f)
			return;

		// Layout: velLifeSize.w = sizeStart, rot.w = sizeEnd (the render pass lerps between them).
		GpuParticle p;
		p.posAge = Vec4f{ spawn.pos.x, spawn.pos.y, spawn.pos.z, 0.f };
		p.velLifeSize = Vec4f{ spawn.velocity.x, spawn.velocity.y, spawn.life, spawn.sizeStart };
		p.colorStart = spawn.colorStart; // implicit Color -> Vec4f (0..1)
		p.colorEnd = spawn.colorEnd;
		p.rot = Vec4f{ spawn.rotation, spawn.rotationSpeed, spawn.seed, spawn.sizeEnd };

		// Producer side of the double buffer: write the buffer the render thread is
		// NOT currently draining.
		m_spawns[m_spawnCurrent.load() ^ 1].push_back(p);
	}

	void GpuParticleSystem::SwapSpawns()
	{
		m_spawnCurrent.store(m_spawnCurrent.load() ^ 1);
		//The render thread is idle here. Swapping (not copying) keeps both vectors'
		//storage, so a wind updated every tick stops allocating once warm.
		if (m_windBack.pending)
		{
			std::swap(m_windBack, m_windFront);
			m_windBack.pending = false;
		}
	}

	void GpuParticleSystem::SetWind(const Rect& worldRect, const float* velocities, uint32_t width, uint32_t height)
	{
		if (!velocities || width == 0 || height == 0 || worldRect.width <= 0.f || worldRect.height <= 0.f)
		{
			ClearWind();
			return;
		}
		m_windBack.pending = true;
		m_windBack.on = true;
		m_windBack.rect = worldRect;
		m_windBack.width = width;
		m_windBack.height = height;
		m_windBack.velocities.assign(velocities, velocities + (size_t)width * height * 2);
		m_windBack.sim = 0;
	}

	void GpuParticleSystem::SetWindTexture(const Rect& worldRect, ComputeTexture texture)
	{
		if (!texture.IsValid() || worldRect.width <= 0.f || worldRect.height <= 0.f)
		{
			ClearWind();
			return;
		}
		m_windBack.pending = true;
		m_windBack.on = true;
		m_windBack.rect = worldRect;
		m_windBack.width = m_windBack.height = 0;
		m_windBack.sim = texture.id;
	}

	void GpuParticleSystem::ClearWind()
	{
		m_windBack.pending = true;
		m_windBack.on = false;
	}

	void GpuParticleSystem::DropSpawns()
	{
		m_spawns[m_spawnCurrent.load() ^ 1].clear();
	}

	void GpuParticleSystem::InitGL()
	{
		// The interleaved attribute layout is load-bearing: 5 tightly-packed vec4.
		static_assert(sizeof(GpuParticle) == 80, "GpuParticle must be 5 tightly-packed vec4 (80 bytes); check Vec4f size/padding.");

		if (m_glReady)
			return;

		// Zeroed state => every slot has life == 0 => culled until a spawn overwrites
		// it. memset rather than value-init: Vec4f's default ctor may leave garbage.
		std::vector<GpuParticle> zero(m_capacity);
		std::memset(zero.data(), 0, zero.size() * sizeof(GpuParticle));
		const GLsizeiptr bytes = (GLsizeiptr)m_capacity * (GLsizeiptr)sizeof(GpuParticle);
		const GLsizei stride = (GLsizei)sizeof(GpuParticle);

		glGenBuffers(2, m_vbo);
		glGenVertexArrays(2, m_vao);
		glGenVertexArrays(2, m_drawVao);
		for (int i = 0; i < 2; i++)
		{
			glBindVertexArray(m_vao[i]);
			glBindBuffer(GL_ARRAY_BUFFER, m_vbo[i]);
			glBufferData(GL_ARRAY_BUFFER, bytes, zero.data(), GL_DYNAMIC_DRAW);
			for (GLuint a = 0; a < 5; a++)
			{
				glEnableVertexAttribArray(a);
				glVertexAttribPointer(a, 4, GL_FLOAT, GL_FALSE, stride, (const void*)(size_t)(a * sizeof(Vec4f)));
			}
			//The draw's VAO: the same buffer and layout, one particle per instance (#73).
			glBindVertexArray(m_drawVao[i]);
			for (GLuint a = 0; a < 5; a++)
			{
				glEnableVertexAttribArray(a);
				glVertexAttribPointer(a, 4, GL_FLOAT, GL_FALSE, stride, (const void*)(size_t)(a * sizeof(Vec4f)));
				glVertexAttribDivisor(a, 1);
			}
		}
		glBindVertexArray(0);
		glBindBuffer(GL_ARRAY_BUFFER, 0);

		m_front = 0;
		m_cursor = 0;
		m_batches.clear();
		m_batchSlots = 0;
		m_span = 0;
		m_glReady = true;
	}

	void GpuParticleSystem::ApplySpawns()
	{
		if (m_windFront.pending)
		{
			m_windFront.pending = false;
			if (!m_windFront.on || m_windFront.sim)
			{
				//No wind, or a compute texture's: the pool's own texture goes.
				m_windOn = false;
				if (m_windTexture)
					glDeleteTextures(1, &m_windTexture);
				m_windTexture = 0;
				m_windTexW = m_windTexH = 0;
				m_windSim = 0;
				if (m_windFront.on)
				{
					const Rect& r = m_windFront.rect;
					m_windSim = m_windFront.sim;
					m_windRect = Vec4f{ r.left, r.Bottom(), 1.f / r.width, 1.f / r.height };
					m_windOn = true;
				}
			}
			else
			{
				//RG16F: half floats keep ~3 significant digits, plenty for cosmetic wind,
				//at half RG32F's memory and fetch size, and are filterable everywhere.
				//Linear filtering so particles glide across cells instead of stepping.
				const WindData& w = m_windFront;
				glActiveTexture(GL_TEXTURE0);
				if (!m_windTexture)
				{
					glGenTextures(1, &m_windTexture);
					glBindTexture(GL_TEXTURE_2D, m_windTexture);
					glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
					glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
					glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
					glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
				}
				else
					glBindTexture(GL_TEXTURE_2D, m_windTexture);
				//Rows of RG floats are 8-byte multiples: the default unpack alignment fits.
				if (w.width == m_windTexW && w.height == m_windTexH)
					glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, (GLsizei)w.width, (GLsizei)w.height, GL_RG, GL_FLOAT, w.velocities.data());
				else
					glTexImage2D(GL_TEXTURE_2D, 0, GL_RG16F, (GLsizei)w.width, (GLsizei)w.height, 0, GL_RG, GL_FLOAT, w.velocities.data());
				glBindTexture(GL_TEXTURE_2D, 0);
				m_windTexW = w.width;
				m_windTexH = w.height;
				m_windRect = Vec4f{ w.rect.left, w.rect.Bottom(), 1.f / w.rect.width, 1.f / w.rect.height };
				m_windSim = 0;
				m_windOn = true;
			}
		}

		//Batches that died since the last frame leave the span, before this frame's spawns join it.
		PruneBatches();

		int front = m_spawnCurrent.load();
		auto& spawns = m_spawns[front];
		if (spawns.empty())
			return;

		uint32_t n = (uint32_t)spawns.size();
		if (n > m_capacity)
		{
			// One frame asked for more than the whole pool: keep the most recent.
			spawns.erase(spawns.begin(), spawns.begin() + (n - m_capacity));
			n = m_capacity;
		}

		const GLsizei stride = (GLsizei)sizeof(GpuParticle);

		// Spawns go into the buffer the Update pass will READ this frame (m_front).
		glBindBuffer(GL_ARRAY_BUFFER, m_vbo[m_front]);
		uint32_t start = m_cursor;
		uint32_t firstRun = std::min(n, m_capacity - start);
		glBufferSubData(GL_ARRAY_BUFFER, (GLintptr)start * stride, (GLsizeiptr)firstRun * stride, spawns.data());
		if (n > firstRun)
			glBufferSubData(GL_ARRAY_BUFFER, 0, (GLsizeiptr)(n - firstRun) * stride, spawns.data() + firstRun);
		glBindBuffer(GL_ARRAY_BUFFER, 0);

		m_cursor = (start + n) % m_capacity;

		//A spawn's age reaches its life once the clock has run `life` past now. The
		//rounding margin (HasLiveParticles) counts from the moment the pool went live.
		if (!HasLiveParticles())
		{
			m_steps = 0;
			m_longestLife = 0.f;
		}
		float longest = 0.f;
		for (uint32_t i = 0; i < n; i++)
			longest = std::max(longest, spawns[i].velLifeSize.z);
		m_longestLife = std::max(m_longestLife, longest);
		m_lastDeath = std::max(m_lastDeath, m_clock + (double)longest);
		spawns.clear();

		//This frame's spawns are the span's newest slots, up to the new cursor.
		m_batches.push_back(SpawnBatch{ n, m_clock + (double)longest });
		m_batchSlots += n;
		PruneBatches();
	}

	double GpuParticleSystem::RoundingMargin() const
	{
		//The GPU sums each particle's age in floats, one add per step, the clock in
		//doubles. While a particle lives its age stays under its life, so an add rounds
		//it by at most half a float epsilon of that life: after n steps an age trails
		//the clock by at most n * life * epsilon / 2. A particle counts as dead once even
		//that has passed, plus a fixed grace.
		constexpr double kGrace = 0.1;
		return kGrace + (double)m_steps * (double)m_longestLife * (double)FLT_EPSILON * 0.5;
	}

	void GpuParticleSystem::PruneBatches()
	{
		//The oldest batches whose particles are all dead. One that is dead behind a
		//longer-lived older one stays in the span until that one goes: the span is a
		//bound, every live particle is in it.
		const double margin = RoundingMargin();
		while (!m_batches.empty() && m_clock >= m_batches.front().death + margin)
		{
			m_batchSlots -= m_batches.front().count;
			m_batches.pop_front();
		}
		//Batches the ring has wrapped over entirely: newer spawns already fill the capacity.
		while (m_batches.size() > 1 && m_batchSlots - m_batches.front().count >= m_capacity)
		{
			m_batchSlots -= m_batches.front().count;
			m_batches.pop_front();
		}
		m_span = std::min(m_batchSlots, m_capacity);
	}

	int GpuParticleSystem::SpanRanges(uint32_t first[2], uint32_t count[2]) const
	{
		if (!s_liveSpan.load(std::memory_order_relaxed))
		{
			first[0] = 0;
			count[0] = m_capacity;
			return 1;
		}
		if (m_span == 0)
			return 0;
		//The span ends at the cursor (the next slot to write).
		const uint32_t start = (m_cursor + m_capacity - m_span) % m_capacity;
		if (start + m_span <= m_capacity)
		{
			first[0] = start;
			count[0] = m_span;
			return 1;
		}
		//Wrapped: in slot order, as the whole buffer was drawn (the blend order of
		//overlapping particles stays the same).
		first[0] = 0;
		count[0] = start + m_span - m_capacity;
		first[1] = start;
		count[1] = m_capacity - start;
		return 2;
	}

	void GpuParticleSystem::Update(const GpuParticleShaders& shaders, float dt)
	{
		if (!m_glReady)
			return;
		m_clock += dt;
		//No time passing changes nothing: the pass would copy every slot as it is.
		if (dt == 0.f)
			return;
		uint32_t first[2], count[2];
		const int ranges = SpanRanges(first, count);
		if (ranges == 0)
			return;
		m_steps++;

		int back = m_front ^ 1;

		if (m_windOn && shaders.updateWind)
		{
			Shader* prog = shaders.updateWind;
			prog->Bind();
			prog->SetUniform(shaders.wDt, (GLfloat)dt);
			prog->SetUniform(shaders.wGravity, m_gravity);
			prog->SetUniform(shaders.wDrag, (GLfloat)m_drag);
			prog->SetUniform(shaders.wTexture, (int)0);
			prog->SetUniform(shaders.wRect, m_windRect);
			prog->SetUniform(shaders.wFactor, (GLfloat)m_windFactor);
			glActiveTexture(GL_TEXTURE0);
			//A compute texture: the frame's compute pass ran first and ended with a barrier.
			glBindTexture(GL_TEXTURE_2D, m_windSim ? ComputeRuntime::TextureGL(m_windSim) : m_windTexture);
		}
		else
		{
			shaders.update->Bind();
			shaders.update->SetUniform(shaders.uDt, (GLfloat)dt);
			shaders.update->SetUniform(shaders.uGravity, m_gravity);
			shaders.update->SetUniform(shaders.uDrag, (GLfloat)m_drag);
		}

		glEnable(GL_RASTERIZER_DISCARD);
		glBindVertexArray(m_vao[m_front]);
		//Each range's output goes to the same slots of the back buffer: transform feedback
		//writes from the start of the bound range. Slots outside the span aren't copied:
		//nothing reads them until a spawn writes them again (into the front buffer, which
		//the next update then copies).
		const GLsizeiptr stride = (GLsizeiptr)sizeof(GpuParticle);
		for (int r = 0; r < ranges; r++)
		{
			glBindBufferRange(GL_TRANSFORM_FEEDBACK_BUFFER, 0, m_vbo[back], (GLintptr)first[r] * stride, (GLsizeiptr)count[r] * stride);
			glBeginTransformFeedback(GL_POINTS);
			glDrawArrays(GL_POINTS, (GLint)first[r], (GLsizei)count[r]);
			glEndTransformFeedback();
		}
		glBindBufferBase(GL_TRANSFORM_FEEDBACK_BUFFER, 0, 0);
		glBindVertexArray(0);
		glDisable(GL_RASTERIZER_DISCARD);

		m_front = back; // freshly-updated state is now the front buffer
	}

	bool GpuParticleSystem::HasLiveParticles() const
	{
		//The pool goes idle once its last particle is dead, rounding included.
		return m_clock < m_lastDeath + RoundingMargin();
	}

	void GpuParticleSystem::Render(const GpuParticleShaders& shaders)
	{
		if (!m_glReady)
			return;
		uint32_t first[2], count[2];
		const int ranges = SpanRanges(first, count);
		if (ranges == 0)
			return;

		// Blend into the layer FBO (bound by Renderer2D). The fragment colour is
		// straight (texture*tint), not premultiplied, so the source-colour factors
		// below behave as expected.
		switch (m_blend)
		{
		case GpuParticleBlend::Additive:
			// Light sums; RGB clamps at 1 -> dense overlap goes white. Alpha
			// accumulates as coverage so the glow shows through the layer composite.
			glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE, GL_ONE, GL_ONE);
			break;
		case GpuParticleBlend::SoftAdditive:
			// Same coverage accumulation, but RGB uses ONE_MINUS_SRC_COLOR so each
			// new contribution attenuates the already-bright destination -> the sum
			// rolls off toward white instead of slamming into it, keeping fire's hue
			// in dense regions.
			glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_COLOR, GL_ONE, GL_ONE);
			break;
		case GpuParticleBlend::Alpha:
		default:
			// Straight alpha (over): matches the quad pipeline; particles occlude
			// rather than sum, so no glow and no white-out.
			glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
			break;
		}

		//The geometry shader path (before #73) only when it's switched on and compiled.
		const bool gs = shaders.renderGs && s_geometryShader.load(std::memory_order_relaxed);
		Shader* prog = gs ? shaders.renderGs : shaders.render;
		prog->Bind();
		prog->SetUniform(gs ? shaders.gAtlas : shaders.uAtlas, m_atlas);
		prog->SetUniform(gs ? shaders.gTexture : shaders.uTexture, (int)0);
		prog->SetUniform(gs ? shaders.gSizeEase : shaders.uSizeEase, (int)m_sizeEase);
		prog->SetUniform(gs ? shaders.gJitterAmp : shaders.uJitterAmp, (GLfloat)m_jitterAmp);
		prog->SetUniform(gs ? shaders.gJitterFreq : shaders.uJitterFreq, (GLfloat)m_jitterFreq);

		glActiveTexture(GL_TEXTURE0);
		glBindTexture(GL_TEXTURE_2D, m_textureID);

		if (gs)
		{
			glBindVertexArray(m_vao[m_front]);
			for (int r = 0; r < ranges; r++)
				glDrawArrays(GL_POINTS, (GLint)first[r], (GLsizei)count[r]);
		}
		else
		{
			//One instance per slot, the range's first slot as the base instance (instanced
			//attributes start there). Instances are drawn in order, each strip whole, so
			//overlapping particles blend in slot order, as the point draw did.
			glBindVertexArray(m_drawVao[m_front]);
			for (int r = 0; r < ranges; r++)
				glDrawArraysInstancedBaseInstance(GL_TRIANGLE_STRIP, 0, 4, (GLsizei)count[r], (GLuint)first[r]);
		}
		glBindVertexArray(0);
	}

	void GpuParticleSystem::DestroyGL()
	{
		if (!m_glReady)
			return;
		glDeleteVertexArrays(2, m_vao);
		glDeleteVertexArrays(2, m_drawVao);
		glDeleteBuffers(2, m_vbo);
		m_vao[0] = m_vao[1] = 0;
		m_drawVao[0] = m_drawVao[1] = 0;
		m_vbo[0] = m_vbo[1] = 0;
		if (m_windTexture)
			glDeleteTextures(1, &m_windTexture);
		m_windTexture = 0;
		m_windTexW = m_windTexH = 0;
		m_windOn = false;
		m_windSim = 0;
		m_glReady = false;
	}
}
