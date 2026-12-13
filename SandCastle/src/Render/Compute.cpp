#include "pch.h"

#include <algorithm>
#include <atomic>
#include <cstring>
#include <mutex>
#include "SandCastle/Render/Compute.h"
#include "SandCastle/Render/Renderer2D.h"
#include "SandCastle/Render/RenderTexture.h"
#include "SandCastle/Render/Texture.h"
#include "SandCastle/Core/Log.h"
#include "ComputeRuntime.h"
#include "SandCastle/Internal/GLDebug.h"

namespace SandCastle
{
	//Shader.cpp: logs a shader's compile log, with its type (3 = compute).
	void shaderCompilationError(uint32_t shader, String file, int type);

	namespace
	{
		struct FormatInfo
		{
			GLenum internal;
			GLenum format;
			GLenum type;
			uint32_t bytes; //per texel, client side
			bool integer;
		};

		FormatInfo GetFormat(ComputeFormat format)
		{
			switch (format)
			{
			case ComputeFormat::R32F: return { GL_R32F, GL_RED, GL_FLOAT, 4, false };
			case ComputeFormat::RG32F: return { GL_RG32F, GL_RG, GL_FLOAT, 8, false };
			case ComputeFormat::RGBA32F: return { GL_RGBA32F, GL_RGBA, GL_FLOAT, 16, false };
			case ComputeFormat::R16F: return { GL_R16F, GL_RED, GL_FLOAT, 4, false };
			case ComputeFormat::RG16F: return { GL_RG16F, GL_RG, GL_FLOAT, 8, false };
			case ComputeFormat::RGBA16F: return { GL_RGBA16F, GL_RGBA, GL_FLOAT, 16, false };
			case ComputeFormat::R32I: return { GL_R32I, GL_RED_INTEGER, GL_INT, 4, true };
			case ComputeFormat::R32UI: return { GL_R32UI, GL_RED_INTEGER, GL_UNSIGNED_INT, 4, true };
			case ComputeFormat::RGBA8: return { GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, 4, false };
			}
			return { GL_R32F, GL_RED, GL_FLOAT, 4, false };
		}

		//What the recording side knows of a handle (for checks at call time).
		struct ObjectInfo
		{
			bool texture = false;
			size_t bytes = 0;
			uint32_t width = 0;
			uint32_t height = 0;
			ComputeFormat format = ComputeFormat::R32F;
		};

		enum class CmdType : uint8_t
		{
			CreateBuffer, CreateTexture, Destroy, WriteBuffer, WriteTexture, Dispatch, ReadBuffer, ReadTexture, SwapShader
		};

		struct Cmd
		{
			CmdType type = CmdType::Dispatch;
			uint32_t id = 0;
			size_t offset = 0;  //in the buffer
			size_t bytes = 0;
			size_t staging = 0; //offset of the upload in the list's staging bytes
			uint32_t x = 0, y = 0, w = 0, h = 0;
			ComputeFormat format = ComputeFormat::R32F;
			ComputeFilter filter = ComputeFilter::Nearest;
			uint64_t tag = 0;
			uint64_t frame = 0;
			uint32_t index = 0; //into dispatches or names
			ComputeShader* shader = nullptr;
			uint32_t program = 0;
			Vec3u localSize = { 1, 1, 1 };
		};

		//One frame of commands, in the order recorded, with what they carry.
		struct CommandList
		{
			std::vector<Cmd> cmds;
			std::vector<ComputeDispatch> dispatches;
			std::vector<String> names;
			std::vector<uint8_t> staging;

			bool Empty() const { return cmds.empty(); }
			void Clear()
			{
				cmds.clear();
				dispatches.clear();
				names.clear();
				staging.clear();
			}
		};

		struct Snapshot
		{
			std::vector<uint8_t> data;
			ComputeReadback view;
			bool fresh = false;
		};

		//Render thread's objects.
		struct GpuObject
		{
			GLuint gl = 0;
			bool texture = false;
			size_t bytes = 0;
			uint32_t width = 0;
			uint32_t height = 0;
			ComputeFormat format = ComputeFormat::R32F;
		};

		struct PendingRead
		{
			uint32_t id = 0;
			GLuint pbo = 0;
			size_t capacity = 0;
			GLsync fence = 0;
			size_t bytes = 0;
			uint64_t tag = 0;
			uint64_t frame = 0;
			uint32_t width = 0;
			uint32_t height = 0;
			ComputeFormat format = ComputeFormat::R32F;
			uint32_t x = 0;
			uint32_t y = 0;
		};

		struct Pbo
		{
			GLuint gl = 0;
			size_t capacity = 0;
		};

		//The upload ring: each pass's uploads go into one slot, reused once the GPU is done
		//with it (its fence), else given fresh storage (orphaned) so the CPU never waits.
		struct StagingSlot
		{
			GLuint gl = 0;
			size_t capacity = 0;
			GLsync fence = 0;
		};

		constexpr int kStagingSlots = 3;
		constexpr size_t kStagingAlign = 16;

		struct State
		{
			//Recording side, under `lock`. lists[record] receives the commands; `run` is the
			//list the next (or current) pass runs, set by Swap while the render thread is idle.
			std::mutex lock;
			CommandList lists[2];
			int record = 0;
			CommandList* run = nullptr;
			std::unordered_map<uint32_t, ObjectInfo> objects;
			std::vector<uint32_t> destroyed; //since the last Swap: their snapshots go then
			std::vector<ComputeShader*> shaders;
			uint32_t nextId = 1;
			uint64_t frame = 1;
			bool shutdown = false;

			//Main thread, changed only in Swap.
			std::unordered_map<uint32_t, Snapshot> front;

			//Render thread (and Swap, while it's idle).
			std::unordered_map<uint32_t, GpuObject> gpu;
			std::vector<PendingRead> pending;
			std::vector<Pbo> pbos;
			std::unordered_map<uint32_t, Snapshot> ready;
			StagingSlot staging[kStagingSlots];
			int stagingNext = 0;
			std::vector<uint32_t> samplerUnits;
			//Sampler objects for layers bound to a dispatch (ComputeDispatch::Layer): a
			//layer's own filter is the renderer's, these override it for the dispatch.
			GLuint layerSamplers[2] = { 0, 0 }; //Nearest, Linear
			//The framebuffer a rect readback reads a texture through (Compute::ReadTexture with a rect).
			GLuint readFbo = 0;
			std::unordered_set<String> logged;
			std::atomic<uint32_t> inFlight{ 0 };
			std::atomic<bool> toPublish{ false };
		};

		State& S()
		{
			static State state;
			return state;
		}

		//Render thread: an error that would repeat every frame is logged once.
		void LogOnce(const String& key, const String& message)
		{
			if (S().logged.insert(key).second)
				LOG_ERROR("{0}", message);
		}

		bool Signaled(GLsync fence)
		{
			GLenum r = glClientWaitSync(fence, 0, 0);
			return r == GL_ALREADY_SIGNALED || r == GL_CONDITION_SATISFIED;
		}

		size_t Stage(CommandList& list, const void* data, size_t bytes)
		{
			size_t offset = (list.staging.size() + kStagingAlign - 1) / kStagingAlign * kStagingAlign;
			list.staging.resize(offset + bytes);
			std::memcpy(list.staging.data() + offset, data, bytes);
			return offset;
		}

		const ObjectInfo* FindInfo(State& s, uint32_t id, bool texture)
		{
			auto it = s.objects.find(id);
			if (it == s.objects.end() || it->second.texture != texture)
				return nullptr;
			return &it->second;
		}

		//Render thread: finished readbacks into `ready`, newest last (so newest wins).
		void PollFinished()
		{
			State& s = S();
			if (s.pending.empty())
				return;
			for (size_t i = 0; i < s.pending.size();)
			{
				PendingRead& p = s.pending[i];
				//Flushed, so a fence still in this context's command queue gets to signal.
				GLenum r = glClientWaitSync(p.fence, GL_SYNC_FLUSH_COMMANDS_BIT, 0);
				if (r == GL_TIMEOUT_EXPIRED)
				{
					i++;
					continue;
				}
				if (r == GL_WAIT_FAILED)
				{
					LOG_ERROR("Compute readback {0}: its fence failed, dropped.", p.id);
				}
				else
				{
					glBindBuffer(GL_COPY_READ_BUFFER, p.pbo);
					const void* src = glMapBufferRange(GL_COPY_READ_BUFFER, 0, (GLsizeiptr)p.bytes, GL_MAP_READ_BIT);
					if (src)
					{
						Snapshot& snap = s.ready[p.id];
						snap.data.resize(p.bytes);
						std::memcpy(snap.data.data(), src, p.bytes);
						glUnmapBuffer(GL_COPY_READ_BUFFER);
						snap.view.data = nullptr; //set when published
						snap.view.bytes = p.bytes;
						snap.view.tag = p.tag;
						snap.view.frame = p.frame;
						snap.view.width = p.width;
						snap.view.height = p.height;
						snap.view.format = p.format;
						snap.view.x = p.x;
						snap.view.y = p.y;
						snap.fresh = true;
						s.toPublish = true;
					}
					else
					{
						LOG_ERROR("Compute readback {0}: could not map it, dropped.", p.id);
					}
				}
				glDeleteSync(p.fence);
				s.pbos.push_back({ p.pbo, p.capacity });
				s.pending.erase(s.pending.begin() + i);
				s.inFlight--;
			}
			glBindBuffer(GL_COPY_READ_BUFFER, 0);
		}

		//Render thread: a readback buffer of at least `bytes`, from the pool or new.
		Pbo TakePbo(size_t bytes)
		{
			State& s = S();
			for (size_t i = 0; i < s.pbos.size(); i++)
			{
				if (s.pbos[i].capacity >= bytes)
				{
					Pbo pbo = s.pbos[i];
					s.pbos.erase(s.pbos.begin() + i);
					return pbo;
				}
			}
			Pbo pbo;
			if (!s.pbos.empty())
			{
				//Too small: grow the last one rather than keep a pool of small ones.
				pbo = s.pbos.back();
				s.pbos.pop_back();
			}
			else
			{
				glGenBuffers(1, &pbo.gl);
				glBindBuffer(GL_PIXEL_PACK_BUFFER, pbo.gl);
				glObjectLabel(GL_BUFFER, pbo.gl, -1, "compute readback");
			}
			pbo.capacity = bytes;
			glBindBuffer(GL_PIXEL_PACK_BUFFER, pbo.gl);
			glBufferData(GL_PIXEL_PACK_BUFFER, (GLsizeiptr)bytes, nullptr, GL_STREAM_READ);
			glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
			return pbo;
		}

		void CancelReadbacks(uint32_t id)
		{
			State& s = S();
			for (size_t i = 0; i < s.pending.size();)
			{
				if (s.pending[i].id != id)
				{
					i++;
					continue;
				}
				glDeleteSync(s.pending[i].fence);
				s.pbos.push_back({ s.pending[i].pbo, s.pending[i].capacity });
				s.pending.erase(s.pending.begin() + i);
				s.inFlight--;
			}
		}

		//Render thread: copy the pass's uploads into a staging slot. 0 when there are none.
		GLuint UploadStaging(const CommandList& list, StagingSlot*& used)
		{
			used = nullptr;
			if (list.staging.empty())
				return 0;
			State& s = S();
			StagingSlot& slot = s.staging[s.stagingNext];
			s.stagingNext = (s.stagingNext + 1) % kStagingSlots;
			const size_t size = list.staging.size();
			if (!slot.gl)
			{
				glGenBuffers(1, &slot.gl);
				glBindBuffer(GL_COPY_READ_BUFFER, slot.gl);
				glObjectLabel(GL_BUFFER, slot.gl, -1, "compute staging");
			}
			glBindBuffer(GL_COPY_READ_BUFFER, slot.gl);
			bool idle = true;
			if (slot.fence)
			{
				idle = Signaled(slot.fence);
				glDeleteSync(slot.fence);
				slot.fence = 0;
			}
			GLbitfield flags = GL_MAP_WRITE_BIT;
			if (slot.capacity < size || !idle)
			{
				//Fresh storage: the GPU may still be copying out of the old one.
				slot.capacity = std::max(size, slot.capacity);
				glBufferData(GL_COPY_READ_BUFFER, (GLsizeiptr)slot.capacity, nullptr, GL_STREAM_DRAW);
				flags |= GL_MAP_INVALIDATE_BUFFER_BIT;
			}
			else
			{
				flags |= GL_MAP_INVALIDATE_RANGE_BIT | GL_MAP_UNSYNCHRONIZED_BIT;
			}
			void* dst = glMapBufferRange(GL_COPY_READ_BUFFER, 0, (GLsizeiptr)size, flags);
			if (!dst)
			{
				LOG_ERROR("Compute: could not map the upload buffer ({0} bytes), this frame's uploads are lost.", size);
				glBindBuffer(GL_COPY_READ_BUFFER, 0);
				return 0;
			}
			std::memcpy(dst, list.staging.data(), size);
			if (!glUnmapBuffer(GL_COPY_READ_BUFFER))
				LOG_ERROR("Compute: the upload buffer was lost while mapped, this frame's uploads may be wrong.");
			glBindBuffer(GL_COPY_READ_BUFFER, 0);
			used = &slot;
			return slot.gl;
		}

		void CreateBufferThread(const Cmd& c, const String& name)
		{
			GpuObject o;
			o.bytes = c.bytes;
			glGenBuffers(1, &o.gl);
			glBindBuffer(GL_SHADER_STORAGE_BUFFER, o.gl);
			glBufferData(GL_SHADER_STORAGE_BUFFER, (GLsizeiptr)c.bytes, nullptr, GL_DYNAMIC_COPY);
			//Null data: zeros.
			glClearBufferData(GL_SHADER_STORAGE_BUFFER, GL_R8, GL_RED, GL_UNSIGNED_BYTE, nullptr);
			glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);
			glObjectLabel(GL_BUFFER, o.gl, -1, name.c_str());
			S().gpu[c.id] = o;
		}

		void CreateTextureThread(const Cmd& c, const String& name)
		{
			const FormatInfo fi = GetFormat(c.format);
			GpuObject o;
			o.texture = true;
			o.width = c.w;
			o.height = c.h;
			o.format = c.format;
			o.bytes = (size_t)c.w * c.h * fi.bytes;
			glGenTextures(1, &o.gl);
			glBindTexture(GL_TEXTURE_2D, o.gl);
			//Immutable storage: what image load/store wants.
			glTexStorage2D(GL_TEXTURE_2D, 1, fi.internal, (GLsizei)c.w, (GLsizei)c.h);
			const GLint filter = (c.filter == ComputeFilter::Linear && !fi.integer) ? GL_LINEAR : GL_NEAREST;
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
			//Zeroed: glClearTexImage on 4.4+, else an upload of zeros (4.3).
			if (GLAD_GL_VERSION_4_4 && glClearTexImage)
			{
				glClearTexImage(o.gl, 0, fi.format, fi.type, nullptr);
			}
			else
			{
				std::vector<uint8_t> zeros(o.bytes, 0);
				glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
				glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
				glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, (GLsizei)c.w, (GLsizei)c.h, fi.format, fi.type, zeros.data());
			}
			glBindTexture(GL_TEXTURE_2D, 0);
			glObjectLabel(GL_TEXTURE, o.gl, -1, name.c_str());
			S().gpu[c.id] = o;
		}

		//Render thread: queue a copy of a texture's rect into `pbo` (GL_PIXEL_PACK_BUFFER),
		//through a read framebuffer: glReadPixels takes a rect on GL 4.3 (glGetTextureSubImage
		//is 4.5). Every compute format is colour-renderable. The read framebuffer binding is
		//restored. False (logged once) when the framebuffer isn't complete.
		bool ReadTextureRect(const GpuObject& o, uint32_t x, uint32_t y, uint32_t w, uint32_t h, GLuint pbo)
		{
			State& s = S();
			GLint previous = 0;
			glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &previous);
			const bool made = s.readFbo == 0;
			if (made)
				glGenFramebuffers(1, &s.readFbo);
			glBindFramebuffer(GL_READ_FRAMEBUFFER, s.readFbo);
			if (made)
				glObjectLabel(GL_FRAMEBUFFER, s.readFbo, -1, "compute rect readback"); //made by the bind
			glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, o.gl, 0);
			glReadBuffer(GL_COLOR_ATTACHMENT0);
			const bool complete = glCheckFramebufferStatus(GL_READ_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
			if (complete)
			{
				const FormatInfo fi = GetFormat(o.format);
				glBindBuffer(GL_PIXEL_PACK_BUFFER, pbo);
				glPixelStorei(GL_PACK_ALIGNMENT, 1);
				glReadPixels((GLint)x, (GLint)y, (GLsizei)w, (GLsizei)h, fi.format, fi.type, nullptr);
				glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
			}
			else
			{
				LogOnce("rect readback " + std::to_string((int)o.format), "Compute::ReadTexture with a rect: the texture's format can't be read"
					" through a framebuffer on this GPU, readback dropped.");
			}
			glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, 0, 0);
			glBindFramebuffer(GL_READ_FRAMEBUFFER, (GLuint)previous);
			return complete;
		}

		void DestroyThread(const Cmd& c)
		{
			State& s = S();
			auto it = s.gpu.find(c.id);
			if (it != s.gpu.end())
			{
				if (it->second.texture)
					glDeleteTextures(1, &it->second.gl);
				else
					glDeleteBuffers(1, &it->second.gl);
				s.gpu.erase(it);
			}
			CancelReadbacks(c.id);
			s.ready.erase(c.id);
		}

		GLenum Access(ComputeAccess access)
		{
			switch (access)
			{
			case ComputeAccess::Read: return GL_READ_ONLY;
			case ComputeAccess::Write: return GL_WRITE_ONLY;
			default: return GL_READ_WRITE;
			}
		}
	}

	//------------------------------------------------------------------------------------
	//ComputeDispatch

	ComputeDispatch& ComputeDispatch::Groups(uint32_t x, uint32_t y, uint32_t z)
	{
		m_count = { x, y, z };
		m_threads = false;
		m_isIndirect = false;
		return *this;
	}

	ComputeDispatch& ComputeDispatch::Threads(uint32_t x, uint32_t y, uint32_t z)
	{
		m_count = { x, y, z };
		m_threads = true;
		m_isIndirect = false;
		return *this;
	}

	ComputeDispatch& ComputeDispatch::Indirect(ComputeBuffer buffer, size_t offset)
	{
		m_isIndirect = true;
		m_indirect = buffer.id;
		m_indirectOffset = offset;
		m_threads = false;
		return *this;
	}

	ComputeDispatch& ComputeDispatch::Buffer(uint32_t binding, ComputeBuffer buffer)
	{
		m_bindings.push_back({ BindKind::Buffer, binding, buffer.id, ComputeAccess::ReadWrite });
		return *this;
	}

	ComputeDispatch& ComputeDispatch::Image(uint32_t unit, ComputeTexture texture, ComputeAccess access)
	{
		m_bindings.push_back({ BindKind::Image, unit, texture.id, access });
		return *this;
	}

	ComputeDispatch& ComputeDispatch::Sampler(uint32_t unit, ComputeTexture texture)
	{
		m_bindings.push_back({ BindKind::Sampler, unit, texture.id, ComputeAccess::Read });
		return *this;
	}

	ComputeDispatch& ComputeDispatch::Image(uint32_t unit, const Texture* texture, ComputeAccess access)
	{
		Binding b;
		b.kind = BindKind::TextureImage;
		b.slot = unit;
		b.id = texture ? texture->GetId() : 0;
		b.access = access;
		b.texture = texture;
		m_bindings.push_back(b);
		return *this;
	}

	ComputeDispatch& ComputeDispatch::Sampler(uint32_t unit, const Texture* texture)
	{
		Binding b;
		b.kind = BindKind::TextureSampler;
		b.slot = unit;
		b.id = texture ? texture->GetId() : 0;
		b.access = ComputeAccess::Read;
		b.texture = texture;
		m_bindings.push_back(b);
		return *this;
	}

	ComputeDispatch& ComputeDispatch::Layer(uint32_t unit, LayerID layer, ComputeFilter filter)
	{
		Binding b;
		b.kind = BindKind::Layer;
		b.slot = unit;
		b.id = layer;
		b.access = ComputeAccess::Read;
		b.filter = filter;
		m_bindings.push_back(b);
		return *this;
	}

	ComputeDispatch::Uniform& ComputeDispatch::AddUniform(const String& name, UniformKind kind)
	{
		Uniform& u = m_uniforms.emplace_back();
		u.name = name;
		u.kind = kind;
		return u;
	}

	ComputeDispatch& ComputeDispatch::Set(const String& name, float value)
	{
		AddUniform(name, UniformKind::Float).f[0] = value;
		return *this;
	}

	ComputeDispatch& ComputeDispatch::Set(const String& name, int value)
	{
		AddUniform(name, UniformKind::Int).i[0] = value;
		return *this;
	}

	ComputeDispatch& ComputeDispatch::Set(const String& name, uint32_t value)
	{
		AddUniform(name, UniformKind::UInt).u = value;
		return *this;
	}

	ComputeDispatch& ComputeDispatch::Set(const String& name, Vec2f value)
	{
		Uniform& u = AddUniform(name, UniformKind::Vec2f);
		u.f[0] = value.x;
		u.f[1] = value.y;
		return *this;
	}

	ComputeDispatch& ComputeDispatch::Set(const String& name, Vec2i value)
	{
		Uniform& u = AddUniform(name, UniformKind::Vec2i);
		u.i[0] = value.x;
		u.i[1] = value.y;
		return *this;
	}

	ComputeDispatch& ComputeDispatch::Set(const String& name, Vec3f value)
	{
		Uniform& u = AddUniform(name, UniformKind::Vec3f);
		u.f[0] = value.x;
		u.f[1] = value.y;
		u.f[2] = value.z;
		return *this;
	}

	ComputeDispatch& ComputeDispatch::Set(const String& name, Vec4f value)
	{
		Uniform& u = AddUniform(name, UniformKind::Vec4f);
		u.f[0] = value.x;
		u.f[1] = value.y;
		u.f[2] = value.z;
		u.f[3] = value.w;
		return *this;
	}

	ComputeDispatch& ComputeDispatch::NoBarrier()
	{
		m_barrier = false;
		return *this;
	}

	ComputeDispatch& ComputeDispatch::Label(const String& label)
	{
		m_label = label;
		return *this;
	}

	//------------------------------------------------------------------------------------
	//Compute (recording side)

	ComputeBuffer Compute::CreateBuffer(size_t bytes, const String& name)
	{
		if (bytes == 0)
		{
			LOG_ERROR("Compute::CreateBuffer: a buffer of 0 bytes ({0}).", name);
			return {};
		}
		State& s = S();
		std::lock_guard lock(s.lock);
		if (s.shutdown)
			return {};
		const uint32_t id = s.nextId++;
		ObjectInfo info;
		info.bytes = bytes;
		s.objects[id] = info;
		CommandList& list = s.lists[s.record];
		Cmd c;
		c.type = CmdType::CreateBuffer;
		c.id = id;
		c.bytes = bytes;
		c.index = (uint32_t)list.names.size();
		list.names.push_back(name.empty() ? "compute buffer " + std::to_string(id) : name);
		list.cmds.push_back(c);
		return { id };
	}

	ComputeTexture Compute::CreateTexture(uint32_t width, uint32_t height, ComputeFormat format, const String& name, ComputeFilter filter)
	{
		if (width == 0 || height == 0)
		{
			LOG_ERROR("Compute::CreateTexture: a {0} x {1} texture ({2}).", width, height, name);
			return {};
		}
		State& s = S();
		std::lock_guard lock(s.lock);
		if (s.shutdown)
			return {};
		const uint32_t id = s.nextId++;
		ObjectInfo info;
		info.texture = true;
		info.width = width;
		info.height = height;
		info.format = format;
		info.bytes = (size_t)width * height * TexelBytes(format);
		s.objects[id] = info;
		CommandList& list = s.lists[s.record];
		Cmd c;
		c.type = CmdType::CreateTexture;
		c.id = id;
		c.w = width;
		c.h = height;
		c.format = format;
		c.filter = filter;
		c.index = (uint32_t)list.names.size();
		list.names.push_back(name.empty() ? "compute texture " + std::to_string(id) : name);
		list.cmds.push_back(c);
		return { id };
	}

	static void DestroyId(uint32_t id, bool texture)
	{
		if (id == 0)
			return;
		State& s = S();
		std::lock_guard lock(s.lock);
		if (s.shutdown)
			return;
		if (!FindInfo(s, id, texture))
		{
			LOG_WARN("Compute::Destroy: no {0} {1}.", texture ? "texture" : "buffer", id);
			return;
		}
		s.objects.erase(id);
		s.destroyed.push_back(id);
		Cmd c;
		c.type = CmdType::Destroy;
		c.id = id;
		s.lists[s.record].cmds.push_back(c);
	}

	void Compute::Destroy(ComputeBuffer& buffer)
	{
		DestroyId(buffer.id, false);
		buffer.id = 0;
	}

	void Compute::Destroy(ComputeTexture& texture)
	{
		DestroyId(texture.id, true);
		texture.id = 0;
	}

	void Compute::WriteBuffer(ComputeBuffer buffer, const void* data, size_t bytes, size_t offset)
	{
		if (!data || bytes == 0)
			return;
		State& s = S();
		std::lock_guard lock(s.lock);
		if (s.shutdown)
			return;
		const ObjectInfo* info = FindInfo(s, buffer.id, false);
		if (!info)
		{
			LOG_ERROR("Compute::WriteBuffer: no buffer {0}.", buffer.id);
			return;
		}
		if (offset > info->bytes || bytes > info->bytes - offset)
		{
			LOG_ERROR("Compute::WriteBuffer: {0} bytes at {1} don't fit buffer {2} ({3} bytes).", bytes, offset, buffer.id, info->bytes);
			return;
		}
		CommandList& list = s.lists[s.record];
		Cmd c;
		c.type = CmdType::WriteBuffer;
		c.id = buffer.id;
		c.offset = offset;
		c.bytes = bytes;
		c.staging = Stage(list, data, bytes);
		list.cmds.push_back(c);
	}

	void Compute::WriteTexture(ComputeTexture texture, const void* texels, uint32_t x, uint32_t y, uint32_t width, uint32_t height)
	{
		if (!texels || width == 0 || height == 0)
			return;
		State& s = S();
		std::lock_guard lock(s.lock);
		if (s.shutdown)
			return;
		const ObjectInfo* info = FindInfo(s, texture.id, true);
		if (!info)
		{
			LOG_ERROR("Compute::WriteTexture: no texture {0}.", texture.id);
			return;
		}
		if (x > info->width || y > info->height || width > info->width - x || height > info->height - y)
		{
			LOG_ERROR("Compute::WriteTexture: region ({0}, {1}, {2} x {3}) outside texture {4} ({5} x {6}).",
				x, y, width, height, texture.id, info->width, info->height);
			return;
		}
		CommandList& list = s.lists[s.record];
		Cmd c;
		c.type = CmdType::WriteTexture;
		c.id = texture.id;
		c.x = x;
		c.y = y;
		c.w = width;
		c.h = height;
		c.bytes = (size_t)width * height * TexelBytes(info->format);
		c.staging = Stage(list, texels, c.bytes);
		list.cmds.push_back(c);
	}

	void Compute::WriteTexture(ComputeTexture texture, const void* texels)
	{
		const Vec2u size = GetTextureSize(texture);
		if (size.x == 0)
		{
			LOG_ERROR("Compute::WriteTexture: no texture {0}.", texture.id);
			return;
		}
		WriteTexture(texture, texels, 0, 0, size.x, size.y);
	}

	static bool CheckDispatch(State& s, const ComputeDispatch& dispatch, ComputeShader* shader,
		const std::vector<std::pair<uint32_t, bool>>& bindings)
	{
		if (!shader)
		{
			LOG_ERROR("Compute::Dispatch: no shader.");
			return false;
		}
		for (auto& [id, texture] : bindings)
		{
			if (!FindInfo(s, id, texture))
			{
				LOG_ERROR("Compute::Dispatch {0}: binds {1} {2}, which doesn't exist.", shader->GetName(), texture ? "texture" : "buffer", id);
				return false;
			}
		}
		return true;
	}

	void Compute::Dispatch(const ComputeDispatch& dispatch)
	{
		Dispatch(ComputeDispatch(dispatch));
	}

	void Compute::Dispatch(ComputeDispatch&& dispatch)
	{
		State& s = S();
		std::lock_guard lock(s.lock);
		if (s.shutdown)
			return;
		std::vector<std::pair<uint32_t, bool>> bindings;
		bindings.reserve(dispatch.m_bindings.size());
		for (auto& b : dispatch.m_bindings)
		{
			//Engine Textures: one with a GL name (checked again by the render thread).
			if (ComputeDispatch::IsEngineTexture(b.kind))
			{
				if (!b.texture || b.id == 0)
				{
					LOG_ERROR("Compute::Dispatch {0}: binds an engine Texture with no GL texture (null, empty or destroyed) on unit {1}.",
						dispatch.m_shader ? dispatch.m_shader->GetName() : String("(no shader)"), b.slot);
					return;
				}
				continue;
			}
			//Layers are checked by the render thread, which owns them.
			if (b.kind != ComputeDispatch::BindKind::Layer)
				bindings.push_back({ b.id, b.kind != ComputeDispatch::BindKind::Buffer });
		}
		if (!CheckDispatch(s, dispatch, dispatch.m_shader, bindings))
			return;
		if (dispatch.m_isIndirect)
		{
			//Three uint32 (x, y, z) at the offset, 4-byte aligned (glDispatchComputeIndirect).
			const ObjectInfo* info = FindInfo(s, dispatch.m_indirect, false);
			const String name = dispatch.m_shader->GetName();
			if (!info)
			{
				LOG_ERROR("Compute::Dispatch {0}: its indirect buffer {1} doesn't exist.", name, dispatch.m_indirect);
				return;
			}
			if (dispatch.m_indirectOffset % 4 != 0)
			{
				LOG_ERROR("Compute::Dispatch {0}: indirect offset {1} isn't a multiple of 4.", name, dispatch.m_indirectOffset);
				return;
			}
			if (dispatch.m_indirectOffset > info->bytes || info->bytes - dispatch.m_indirectOffset < 12)
			{
				LOG_ERROR("Compute::Dispatch {0}: indirect buffer {1} ({2} bytes) is too small for 12 bytes of group counts at offset {3}.",
					name, dispatch.m_indirect, info->bytes, dispatch.m_indirectOffset);
				return;
			}
		}
		else if (dispatch.m_count.x == 0 || dispatch.m_count.y == 0 || dispatch.m_count.z == 0)
			return; //nothing to run
		CommandList& list = s.lists[s.record];
		Cmd c;
		c.type = CmdType::Dispatch;
		c.index = (uint32_t)list.dispatches.size();
		list.dispatches.push_back(std::move(dispatch));
		list.cmds.push_back(c);
	}

	void Compute::ReadBuffer(ComputeBuffer buffer, uint64_t tag, size_t offset, size_t bytes)
	{
		State& s = S();
		std::lock_guard lock(s.lock);
		if (s.shutdown)
			return;
		const ObjectInfo* info = FindInfo(s, buffer.id, false);
		if (!info)
		{
			LOG_ERROR("Compute::ReadBuffer: no buffer {0}.", buffer.id);
			return;
		}
		if (offset >= info->bytes)
		{
			LOG_ERROR("Compute::ReadBuffer: offset {0} past buffer {1} ({2} bytes).", offset, buffer.id, info->bytes);
			return;
		}
		if (bytes == 0)
			bytes = info->bytes - offset;
		if (bytes > info->bytes - offset)
		{
			LOG_ERROR("Compute::ReadBuffer: {0} bytes at {1} past buffer {2} ({3} bytes).", bytes, offset, buffer.id, info->bytes);
			return;
		}
		Cmd c;
		c.type = CmdType::ReadBuffer;
		c.id = buffer.id;
		c.offset = offset;
		c.bytes = bytes;
		c.tag = tag;
		c.frame = s.frame;
		s.lists[s.record].cmds.push_back(c);
	}

	void Compute::ReadTexture(ComputeTexture texture, uint64_t tag)
	{
		State& s = S();
		std::lock_guard lock(s.lock);
		if (s.shutdown)
			return;
		const ObjectInfo* info = FindInfo(s, texture.id, true);
		if (!info)
		{
			LOG_ERROR("Compute::ReadTexture: no texture {0}.", texture.id);
			return;
		}
		Cmd c;
		c.type = CmdType::ReadTexture;
		c.id = texture.id;
		c.w = info->width;
		c.h = info->height;
		c.bytes = info->bytes;
		c.tag = tag;
		c.frame = s.frame;
		s.lists[s.record].cmds.push_back(c);
	}

	void Compute::ReadTexture(ComputeTexture texture, uint64_t tag, uint32_t x, uint32_t y, uint32_t width, uint32_t height)
	{
		State& s = S();
		std::lock_guard lock(s.lock);
		if (s.shutdown)
			return;
		const ObjectInfo* info = FindInfo(s, texture.id, true);
		if (!info)
		{
			LOG_ERROR("Compute::ReadTexture: no texture {0}.", texture.id);
			return;
		}
		if (width == 0 || height == 0 || x > info->width || y > info->height || width > info->width - x || height > info->height - y)
		{
			LOG_ERROR("Compute::ReadTexture: rect ({0}, {1}, {2} x {3}) outside texture {4} ({5} x {6}).",
				x, y, width, height, texture.id, info->width, info->height);
			return;
		}
		Cmd c;
		c.type = CmdType::ReadTexture;
		c.id = texture.id;
		c.x = x;
		c.y = y;
		c.w = width;
		c.h = height;
		c.bytes = (size_t)width * height * TexelBytes(info->format);
		c.tag = tag;
		c.frame = s.frame;
		s.lists[s.record].cmds.push_back(c);
	}

	static const ComputeReadback* FrontReadback(uint32_t id)
	{
		State& s = S();
		auto it = s.front.find(id);
		return it == s.front.end() ? nullptr : &it->second.view;
	}

	const ComputeReadback* Compute::GetReadback(ComputeBuffer buffer)
	{
		return FrontReadback(buffer.id);
	}

	const ComputeReadback* Compute::GetReadback(ComputeTexture texture)
	{
		return FrontReadback(texture.id);
	}

	size_t Compute::GetBufferSize(ComputeBuffer buffer)
	{
		State& s = S();
		std::lock_guard lock(s.lock);
		const ObjectInfo* info = FindInfo(s, buffer.id, false);
		return info ? info->bytes : 0;
	}

	Vec2u Compute::GetTextureSize(ComputeTexture texture)
	{
		State& s = S();
		std::lock_guard lock(s.lock);
		const ObjectInfo* info = FindInfo(s, texture.id, true);
		return info ? Vec2u(info->width, info->height) : Vec2u(0u, 0u);
	}

	size_t Compute::TexelBytes(ComputeFormat format)
	{
		return GetFormat(format).bytes;
	}

	uint64_t Compute::GetFrame()
	{
		State& s = S();
		std::lock_guard lock(s.lock);
		return s.frame;
	}

	uint32_t Compute::ReadbacksInFlight()
	{
		return S().inFlight.load();
	}

	//------------------------------------------------------------------------------------
	//ComputeRuntime: main thread

	bool ComputeRuntime::NeedsPass()
	{
		State& s = S();
		std::lock_guard lock(s.lock);
		if (s.shutdown)
			return false;
		return !s.lists[s.record].Empty() || s.inFlight.load() > 0 || s.toPublish.load();
	}

	bool ComputeRuntime::Swap()
	{
		State& s = S();
		std::lock_guard lock(s.lock);
		if (s.shutdown)
			return false;
		//The list the last pass ran is done (the render thread is idle).
		s.lists[1 - s.record].Clear();
		s.record = 1 - s.record;
		s.run = &s.lists[1 - s.record];
		s.frame++;

		//Snapshots: readers were told they're good until now.
		for (uint32_t id : s.destroyed)
			s.front.erase(id);
		s.destroyed.clear();
		if (s.toPublish.exchange(false))
		{
			for (auto& [id, ready] : s.ready)
			{
				if (!ready.fresh)
					continue;
				ready.fresh = false;
				if (s.objects.find(id) == s.objects.end())
					continue; //destroyed since
				Snapshot& front = s.front[id];
				std::swap(front.data, ready.data); //the old front's storage is the next landing spot
				front.view = ready.view;
				front.view.data = front.data.data();
			}
		}
		return !s.run->Empty() || s.inFlight.load() > 0;
	}

	void ComputeRuntime::Shutdown()
	{
		auto renderer = Renderer2D::Instance();
		renderer->Wait();
		renderer->m_queue.thread.Queue(&ComputeRuntime::ShutdownThread);
		renderer->Wait();
		State& s = S();
		std::lock_guard lock(s.lock);
		s.shutdown = true;
		s.lists[0].Clear();
		s.lists[1].Clear();
		s.run = nullptr;
		s.objects.clear();
		s.destroyed.clear();
		s.front.clear();
		for (ComputeShader* shader : s.shaders)
			shader->m_compiled = false;
		s.shaders.clear();
	}

	bool ComputeRuntime::CompileProgram(const String& source, const String& name, uint32_t& program, Vec3u& localSize)
	{
		const GLchar* src = (const GLchar*)source.c_str();
		GLuint shader = glCreateShader(GL_COMPUTE_SHADER);
		glShaderSource(shader, 1, &src, nullptr);
		glCompileShader(shader);
		GLint ok = GL_FALSE;
		glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
		if (ok == GL_FALSE)
		{
			shaderCompilationError(shader, name, 3);
			glDeleteShader(shader);
			return false;
		}
		GLuint prog = glCreateProgram();
		glAttachShader(prog, shader);
		glLinkProgram(prog);
		glDeleteShader(shader); //freed with the program
		glGetProgramiv(prog, GL_LINK_STATUS, &ok);
		if (ok == GL_FALSE)
		{
			GLint length = 0;
			glGetProgramiv(prog, GL_INFO_LOG_LENGTH, &length);
			std::vector<GLchar> log((size_t)std::max(length, 1), 0);
			glGetProgramInfoLog(prog, (GLsizei)log.size(), nullptr, log.data());
			LOG_ERROR("Compute shader link failed {0}\nfile: {1}\ntype: compute", String(log.data()), name);
			glDeleteProgram(prog);
			return false;
		}
		GLint size[3] = { 1, 1, 1 };
		glGetProgramiv(prog, GL_COMPUTE_WORK_GROUP_SIZE, size);
		glObjectLabel(GL_PROGRAM, prog, -1, name.c_str());
		//Made on this thread's context: done before the render thread's (shared) one uses it.
		glFinish();
		program = prog;
		localSize = Vec3u((unsigned)size[0], (unsigned)size[1], (unsigned)size[2]);
		return true;
	}

	void ComputeRuntime::RegisterShader(ComputeShader* shader)
	{
		State& s = S();
		std::lock_guard lock(s.lock);
		s.shaders.push_back(shader);
	}

	void ComputeRuntime::QueueShaderSwap(ComputeShader* shader, uint32_t program, Vec3u localSize)
	{
		State& s = S();
		std::lock_guard lock(s.lock);
		if (s.shutdown)
		{
			glDeleteProgram(program);
			return;
		}
		Cmd c;
		c.type = CmdType::SwapShader;
		c.shader = shader;
		c.program = program;
		c.localSize = localSize;
		s.lists[s.record].cmds.push_back(c);
	}

	//------------------------------------------------------------------------------------
	//ComputeRuntime: render thread

	bool ComputeRuntime::RunDispatch(const ComputeDispatch& d)
	{
		State& s = S();
		ComputeShader* shader = d.m_shader;
		if (!shader->m_program)
		{
			LogOnce("shader " + shader->GetName(), "Compute shader " + shader->GetName() + " isn't compiled: its dispatches are skipped.");
			return false;
		}

		//Every resource first: a dispatch missing one doesn't run at all.
		for (auto& b : d.m_bindings)
		{
			if (ComputeDispatch::IsEngineTexture(b.kind))
			{
				//Uploads made on another context (UpdateRegion on the main thread) land first:
				//a GPU-side wait (glWaitSync), so the render thread doesn't block on it.
				b.texture->WaitIfPendingOnGpu();
				//Its GL name now (a hot reload replaces it), and one that still exists.
				const GLuint gl = b.texture->GetId();
				if (gl == 0 || !glIsTexture(gl))
				{
					LogOnce("engine texture " + shader->GetName(), "Compute dispatch of " + shader->GetName()
						+ " binds an engine Texture that no longer has a GL texture: skipped.");
					return false;
				}
				continue;
			}
			if (b.kind == ComputeDispatch::BindKind::Layer)
			{
				if (LayerTextureGL((LayerID)b.id) == 0)
				{
					LogOnce("layer " + std::to_string(b.id), "Compute dispatch of " + shader->GetName()
						+ " binds layer " + std::to_string(b.id) + ", which isn't an offscreen layer: skipped.");
					return false;
				}
				continue;
			}
			auto it = s.gpu.find(b.id);
			const bool wantTexture = b.kind != ComputeDispatch::BindKind::Buffer;
			if (it == s.gpu.end() || it->second.texture != wantTexture)
			{
				LogOnce("missing " + std::to_string(b.id), "Compute dispatch of " + shader->GetName()
					+ " binds " + (wantTexture ? "texture " : "buffer ") + std::to_string(b.id) + ", which no longer exists: skipped.");
				return false;
			}
		}
		GLuint indirectGL = 0;
		if (d.m_isIndirect)
		{
			auto it = s.gpu.find(d.m_indirect);
			if (it == s.gpu.end() || it->second.texture)
			{
				LogOnce("missing " + std::to_string(d.m_indirect), "Compute dispatch of " + shader->GetName()
					+ " reads its group counts from buffer " + std::to_string(d.m_indirect) + ", which no longer exists: skipped.");
				return false;
			}
			indirectGL = it->second.gl;
		}

		glUseProgram(shader->m_program);
		for (auto& b : d.m_bindings)
		{
			if (ComputeDispatch::IsEngineTexture(b.kind))
			{
				const GLuint gl = b.texture->GetId();
				if (b.kind == ComputeDispatch::BindKind::TextureImage)
				{
					//Texture's storage is sized RGBA8 (Texture.cpp): an rgba8 image2D.
					glBindImageTexture(b.slot, gl, 0, GL_FALSE, 0, Access(b.access), GL_RGBA8);
				}
				else
				{
					glActiveTexture(GL_TEXTURE0 + b.slot);
					glBindTexture(GL_TEXTURE_2D, gl);
					glBindSampler(b.slot, 0); //the texture's own filter and wrapping
					if (std::find(s.samplerUnits.begin(), s.samplerUnits.end(), b.slot) == s.samplerUnits.end())
						s.samplerUnits.push_back(b.slot);
				}
				continue;
			}
			if (b.kind == ComputeDispatch::BindKind::Layer)
			{
				//Drawn by the renderer (last frame) into a framebuffer: GL orders framebuffer
				//writes before later texture fetches, no barrier needed.
				GLuint& sampler = s.layerSamplers[b.filter == ComputeFilter::Linear ? 1 : 0];
				if (!sampler)
				{
					const GLint filter = b.filter == ComputeFilter::Linear ? GL_LINEAR : GL_NEAREST;
					glGenSamplers(1, &sampler);
					glSamplerParameteri(sampler, GL_TEXTURE_MIN_FILTER, filter);
					glSamplerParameteri(sampler, GL_TEXTURE_MAG_FILTER, filter);
					glSamplerParameteri(sampler, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
					glSamplerParameteri(sampler, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
					glObjectLabel(GL_SAMPLER, sampler, -1, b.filter == ComputeFilter::Linear ? "compute layer linear" : "compute layer nearest");
				}
				glActiveTexture(GL_TEXTURE0 + b.slot);
				glBindTexture(GL_TEXTURE_2D, LayerTextureGL((LayerID)b.id));
				glBindSampler(b.slot, sampler);
				if (std::find(s.samplerUnits.begin(), s.samplerUnits.end(), b.slot) == s.samplerUnits.end())
					s.samplerUnits.push_back(b.slot);
				continue;
			}
			const GpuObject& o = s.gpu[b.id];
			switch (b.kind)
			{
			case ComputeDispatch::BindKind::Buffer:
				glBindBufferBase(GL_SHADER_STORAGE_BUFFER, b.slot, o.gl);
				break;
			case ComputeDispatch::BindKind::Image:
				glBindImageTexture(b.slot, o.gl, 0, GL_FALSE, 0, Access(b.access), GetFormat(o.format).internal);
				break;
			case ComputeDispatch::BindKind::Sampler:
				glActiveTexture(GL_TEXTURE0 + b.slot);
				glBindTexture(GL_TEXTURE_2D, o.gl);
				//A layer's sampler object on this unit from an earlier dispatch would override
				//the texture's own filter.
				glBindSampler(b.slot, 0);
				if (std::find(s.samplerUnits.begin(), s.samplerUnits.end(), b.slot) == s.samplerUnits.end())
					s.samplerUnits.push_back(b.slot);
				break;
			case ComputeDispatch::BindKind::Layer:
			case ComputeDispatch::BindKind::TextureImage:
			case ComputeDispatch::BindKind::TextureSampler:
				break;
			}
		}

		for (auto& u : d.m_uniforms)
		{
			GLint location;
			auto it = shader->m_uniforms.find(u.name);
			if (it == shader->m_uniforms.end())
			{
				location = glGetUniformLocation(shader->m_program, u.name.c_str());
				shader->m_uniforms.emplace(u.name, location);
				if (location < 0)
					LOG_WARN("Compute shader {0} has no uniform {1} (an unused one is optimized out).", shader->GetName(), u.name);
			}
			else
			{
				location = it->second;
			}
			if (location < 0)
				continue;
			switch (u.kind)
			{
			case ComputeDispatch::UniformKind::Float: glUniform1f(location, u.f[0]); break;
			case ComputeDispatch::UniformKind::Int: glUniform1i(location, u.i[0]); break;
			case ComputeDispatch::UniformKind::UInt: glUniform1ui(location, u.u); break;
			case ComputeDispatch::UniformKind::Vec2f: glUniform2f(location, u.f[0], u.f[1]); break;
			case ComputeDispatch::UniformKind::Vec2i: glUniform2i(location, u.i[0], u.i[1]); break;
			case ComputeDispatch::UniformKind::Vec3f: glUniform3f(location, u.f[0], u.f[1], u.f[2]); break;
			case ComputeDispatch::UniformKind::Vec4f: glUniform4f(location, u.f[0], u.f[1], u.f[2], u.f[3]); break;
			}
		}

		if (d.m_isIndirect)
		{
			//The counts were written by an earlier dispatch, maybe one with NoBarrier: make its
			//writes visible to the command read. Uploads (glCopyBufferSubData) need nothing.
			glMemoryBarrier(GL_COMMAND_BARRIER_BIT);
			glBindBuffer(GL_DISPATCH_INDIRECT_BUFFER, indirectGL);
			glDispatchComputeIndirect((GLintptr)d.m_indirectOffset);
			glBindBuffer(GL_DISPATCH_INDIRECT_BUFFER, 0);
		}
		else
		{
			Vec3u groups = d.m_count;
			if (d.m_threads)
			{
				const Vec3u local = shader->m_renderLocalSize;
				groups.x = (groups.x + local.x - 1) / std::max(1u, local.x);
				groups.y = (groups.y + local.y - 1) / std::max(1u, local.y);
				groups.z = (groups.z + local.z - 1) / std::max(1u, local.z);
			}
			glDispatchCompute(groups.x, groups.y, groups.z);
		}
		if (d.m_barrier)
		{
			glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT | GL_SHADER_IMAGE_ACCESS_BARRIER_BIT
				| GL_TEXTURE_FETCH_BARRIER_BIT | GL_UNIFORM_BARRIER_BIT | GL_COMMAND_BARRIER_BIT);
		}
		//An engine Texture with mipmaps that the dispatch wrote: its chain follows level 0.
		bool barrierDone = false;
		for (auto& b : d.m_bindings)
		{
			if (b.kind != ComputeDispatch::BindKind::TextureImage || b.access == ComputeAccess::Read
				|| !b.texture->m_importSettings.useMipmaps)
				continue;
			if (!barrierDone)
			{
				//glGenerateMipmap reads level 0 as the image stores left it.
				glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT | GL_TEXTURE_FETCH_BARRIER_BIT | GL_TEXTURE_UPDATE_BARRIER_BIT);
				barrierDone = true;
			}
			glBindTexture(GL_TEXTURE_2D, b.texture->GetId());
			glGenerateMipmap(GL_TEXTURE_2D);
			glBindTexture(GL_TEXTURE_2D, 0);
		}
		return true;
	}

	void ComputeRuntime::PollReadbacks()
	{
		PollFinished();
	}

#ifndef SANDCASTLE_DISTRIB
#define COMPUTE_GL_CHECK(where) if constexpr (CheckErrors) GLDebug::CheckErrors(where)
#else
#define COMPUTE_GL_CHECK(where)
#endif

	template<bool CheckErrors>
	bool ComputeRuntime::RunPass()
	{
		State& s = S();
		PollFinished();
		CommandList* list = s.run;
		if (!list || list->Empty())
			return false;

		GLint unpackAlignment = 4, packAlignment = 4;
		glGetIntegerv(GL_UNPACK_ALIGNMENT, &unpackAlignment);
		glGetIntegerv(GL_PACK_ALIGNMENT, &packAlignment);

		StagingSlot* slot = nullptr;
		const GLuint staging = UploadStaging(*list, slot);
		COMPUTE_GL_CHECK("compute readback poll and uploads");
#ifndef SANDCASTLE_DISTRIB
		//What a GL error after a command is logged with (the GL error check). A lambda: it
		//reads ComputeDispatch's private fields, as RunPass may.
		auto commandWhere = [list](const Cmd& c) -> String
			{
				switch (c.type)
				{
				case CmdType::Dispatch:
				{
					const ComputeDispatch& d = list->dispatches[c.index];
					String where = "compute dispatch";
					if (!d.m_label.empty())
						where += " '" + d.m_label + "'";
					if (d.m_shader)
						where += " (shader " + d.m_shader->GetName() + ")";
					return where;
				}
				case CmdType::CreateBuffer: return "compute CreateBuffer '" + list->names[c.index] + "'";
				case CmdType::CreateTexture: return "compute CreateTexture '" + list->names[c.index] + "'";
				case CmdType::Destroy: return "compute Destroy #" + std::to_string(c.id);
				case CmdType::WriteBuffer: return "compute WriteBuffer #" + std::to_string(c.id);
				case CmdType::WriteTexture: return "compute WriteTexture #" + std::to_string(c.id);
				case CmdType::ReadBuffer: return "compute ReadBuffer #" + std::to_string(c.id);
				case CmdType::ReadTexture: return "compute ReadTexture #" + std::to_string(c.id);
				case CmdType::SwapShader: return "compute shader hot reload";
				}
				return "compute command";
			};
#endif

		//Shader writes since the last barrier for copies (uploads and readbacks).
		bool wrote = false;
		bool dispatched = false;
		auto copyBarrier = [&wrote]()
			{
				if (!wrote)
					return;
				glMemoryBarrier(GL_BUFFER_UPDATE_BARRIER_BIT | GL_TEXTURE_UPDATE_BARRIER_BIT | GL_PIXEL_BUFFER_BARRIER_BIT
					| GL_FRAMEBUFFER_BARRIER_BIT); //a rect readback reads through a framebuffer
				wrote = false;
			};

#ifndef SANDCASTLE_DISTRIB
		//Labelled dispatches are timed in spans of their own (ComputeDispatch::Label).
		GpuProfiler& profiler = Renderer2D::Instance()->m_gpuProfiler;
#endif
		for (const Cmd& c : list->cmds)
		{
#ifndef SANDCASTLE_DISTRIB
			if (c.type == CmdType::Dispatch && !list->dispatches[c.index].m_label.empty())
				profiler.BeginSpan("compute", list->dispatches[c.index].m_label);
			else
				profiler.EndSpan();
#endif
			switch (c.type)
			{
			case CmdType::CreateBuffer:
				CreateBufferThread(c, list->names[c.index]);
				break;
			case CmdType::CreateTexture:
				CreateTextureThread(c, list->names[c.index]);
				break;
			case CmdType::Destroy:
				DestroyThread(c);
				break;
			case CmdType::WriteBuffer:
			{
				auto it = s.gpu.find(c.id);
				if (!staging || it == s.gpu.end())
					break;
				copyBarrier();
				glBindBuffer(GL_COPY_READ_BUFFER, staging);
				glBindBuffer(GL_COPY_WRITE_BUFFER, it->second.gl);
				glCopyBufferSubData(GL_COPY_READ_BUFFER, GL_COPY_WRITE_BUFFER, (GLintptr)c.staging, (GLintptr)c.offset, (GLsizeiptr)c.bytes);
				break;
			}
			case CmdType::WriteTexture:
			{
				auto it = s.gpu.find(c.id);
				if (!staging || it == s.gpu.end())
					break;
				copyBarrier();
				const FormatInfo fi = GetFormat(it->second.format);
				glBindBuffer(GL_PIXEL_UNPACK_BUFFER, staging);
				glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
				glBindTexture(GL_TEXTURE_2D, it->second.gl);
				glTexSubImage2D(GL_TEXTURE_2D, 0, (GLint)c.x, (GLint)c.y, (GLsizei)c.w, (GLsizei)c.h,
					fi.format, fi.type, (const void*)(uintptr_t)c.staging);
				glBindTexture(GL_TEXTURE_2D, 0);
				glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
				break;
			}
			case CmdType::Dispatch:
				if (RunDispatch(list->dispatches[c.index]))
				{
					wrote = true;
					dispatched = true;
				}
				break;
			case CmdType::ReadBuffer:
			case CmdType::ReadTexture:
			{
				auto it = s.gpu.find(c.id);
				if (it == s.gpu.end())
					break;
				copyBarrier();
				const GpuObject& o = it->second;
				Pbo pbo = TakePbo(c.bytes);
				if (c.type == CmdType::ReadBuffer)
				{
					glBindBuffer(GL_COPY_READ_BUFFER, o.gl);
					glBindBuffer(GL_COPY_WRITE_BUFFER, pbo.gl);
					glCopyBufferSubData(GL_COPY_READ_BUFFER, GL_COPY_WRITE_BUFFER, (GLintptr)c.offset, 0, (GLsizeiptr)c.bytes);
				}
				else if (c.x == 0 && c.y == 0 && c.w == o.width && c.h == o.height)
				{
					const FormatInfo fi = GetFormat(o.format);
					glBindBuffer(GL_PIXEL_PACK_BUFFER, pbo.gl);
					glPixelStorei(GL_PACK_ALIGNMENT, 1);
					glBindTexture(GL_TEXTURE_2D, o.gl);
					glGetTexImage(GL_TEXTURE_2D, 0, fi.format, fi.type, nullptr);
					glBindTexture(GL_TEXTURE_2D, 0);
					glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
				}
				else if (!ReadTextureRect(o, c.x, c.y, c.w, c.h, pbo.gl))
				{
					s.pbos.push_back(pbo);
					break;
				}
				PendingRead p;
				p.id = c.id;
				p.pbo = pbo.gl;
				p.capacity = pbo.capacity;
				p.fence = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
				p.bytes = c.bytes;
				p.tag = c.tag;
				p.frame = c.frame;
				if (o.texture)
				{
					p.width = c.w;
					p.height = c.h;
					p.x = c.x;
					p.y = c.y;
					p.format = o.format;
				}
				s.pending.push_back(p);
				s.inFlight++;
				break;
			}
			case CmdType::SwapShader:
				if (c.shader->m_program)
					glDeleteProgram(c.shader->m_program);
				c.shader->m_program = c.program;
				c.shader->m_renderLocalSize = c.localSize;
				c.shader->m_uniforms.clear();
				s.logged.erase("shader " + c.shader->GetName());
				break;
			}
			COMPUTE_GL_CHECK(commandWhere(c));
		}

#ifndef SANDCASTLE_DISTRIB
		profiler.EndSpan();
#endif
		//Whatever reads the results next (drawing, sampling, vertex pulling) sees them.
		if (dispatched)
			glMemoryBarrier(GL_ALL_BARRIER_BITS);
		if (slot)
			slot->fence = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);

		//Leave GL as the renderer expects it: no pixel buffer bound (a bound one would turn
		//its texture uploads' pointers into offsets), texture unit 0 active.
		for (uint32_t unit : s.samplerUnits)
		{
			glActiveTexture(GL_TEXTURE0 + unit);
			glBindTexture(GL_TEXTURE_2D, 0);
			glBindSampler(unit, 0);
		}
		s.samplerUnits.clear();
		glActiveTexture(GL_TEXTURE0);
		glUseProgram(0);
		glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
		glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
		glBindBuffer(GL_COPY_READ_BUFFER, 0);
		glBindBuffer(GL_COPY_WRITE_BUFFER, 0);
		glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);
		glPixelStorei(GL_UNPACK_ALIGNMENT, unpackAlignment);
		glPixelStorei(GL_PACK_ALIGNMENT, packAlignment);
		COMPUTE_GL_CHECK("compute pass end (barrier, state reset)");
		return true;
	}
	template bool ComputeRuntime::RunPass<false>();
#ifndef SANDCASTLE_DISTRIB
	template bool ComputeRuntime::RunPass<true>();
#endif

	uint32_t ComputeRuntime::TextureGL(uint32_t id)
	{
		if (id == 0)
			return 0;
		auto& gpu = S().gpu;
		auto it = gpu.find(id);
		return (it != gpu.end() && it->second.texture) ? it->second.gl : 0;
	}

	bool ComputeRuntime::TextureInfo(uint32_t id, uint32_t& gl, uint32_t& width, uint32_t& height, ComputeFormat& format)
	{
		auto& gpu = S().gpu;
		auto it = gpu.find(id);
		if (id == 0 || it == gpu.end() || !it->second.texture)
			return false;
		gl = it->second.gl;
		width = it->second.width;
		height = it->second.height;
		format = it->second.format;
		return true;
	}

	uint32_t ComputeRuntime::LayerTextureGL(LayerID layer)
	{
		auto renderer = Renderer2D::Instance();
		for (auto& offscreen : renderer->m_offscreenLayers)
		{
			if (offscreen.index == layer && offscreen.target)
				return offscreen.target->GetTextureId();
		}
		return 0;
	}

	void ComputeRuntime::ShutdownThread()
	{
		State& s = S();
		ShutdownDebugThread();
		for (GLuint& sampler : s.layerSamplers)
		{
			if (sampler)
				glDeleteSamplers(1, &sampler);
			sampler = 0;
		}
		if (s.readFbo)
			glDeleteFramebuffers(1, &s.readFbo);
		s.readFbo = 0;
		for (auto& p : s.pending)
		{
			glDeleteSync(p.fence);
			glDeleteBuffers(1, &p.pbo);
		}
		s.pending.clear();
		s.inFlight = 0;
		for (auto& pbo : s.pbos)
			glDeleteBuffers(1, &pbo.gl);
		s.pbos.clear();
		for (auto& [id, o] : s.gpu)
		{
			if (o.texture)
				glDeleteTextures(1, &o.gl);
			else
				glDeleteBuffers(1, &o.gl);
		}
		s.gpu.clear();
		for (auto& slot : s.staging)
		{
			if (slot.fence)
				glDeleteSync(slot.fence);
			if (slot.gl)
				glDeleteBuffers(1, &slot.gl);
			slot = StagingSlot();
		}
		for (ComputeShader* shader : s.shaders)
		{
			if (shader->m_program)
				glDeleteProgram(shader->m_program);
			shader->m_program = 0;
			shader->m_uniforms.clear();
		}
		s.ready.clear();
		s.toPublish = false;
	}
}
