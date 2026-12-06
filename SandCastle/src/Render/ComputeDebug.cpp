#include "pch.h"

#include <algorithm>
#include <cmath>
#include <cfloat>
#include "SandCastle/Render/Compute.h"
#include "SandCastle/Core/Log.h"
#include "ComputeRuntime.h"
#ifdef SC_IMGUI
#include <imgui/imgui.h>
#endif

//Compute::DebugView: an ImGui view of a storage texture (dev builds). A small compute
//program of the engine's own turns the texture into an RGBA8 picture (a channel remapped
//through a colour map), drawn with ImGui::Image. All on the render thread (OnImGui).

namespace SandCastle
{
#ifdef SC_IMGUI
	namespace
	{
		//The picture's modes (uMode) and colour maps (uMap).
		const char* const kModes[] = { "R", "G", "B", "A", "|RG|", "RG as colour", "RGB as colour" };
		const char* const kMaps[] = { "Gray", "Heat", "Signed" };

		const char* kVisSource = R"(
layout(local_size_x = 8, local_size_y = 8, local_size_z = 1) in;
#if defined(SC_INT)
layout(binding = 0) uniform isampler2D uSrc;
#elif defined(SC_UINT)
layout(binding = 0) uniform usampler2D uSrc;
#else
layout(binding = 0) uniform sampler2D uSrc;
#endif
layout(binding = 0, rgba8) uniform writeonly image2D uOut;
uniform int uMode;
uniform int uMap;
uniform vec2 uRange; // min, max

float Norm(float v) { return (v - uRange.x) / max(uRange.y - uRange.x, 1e-20); }

vec3 Map(float v)
{
    if (uMap == 2)
    {
        // Signed: blue below 0, white at 0, red above, scaled by the larger range end.
        float m = max(max(abs(uRange.x), abs(uRange.y)), 1e-20);
        float t = clamp(v / m, -1.0, 1.0);
        return t < 0.0 ? mix(vec3(1.0), vec3(0.1, 0.3, 1.0), -t) : mix(vec3(1.0), vec3(1.0, 0.15, 0.1), t);
    }
    float t = clamp(Norm(v), 0.0, 1.0);
    if (uMap == 1) // heat: black, red, yellow, white
        return clamp(vec3(3.0 * t, 3.0 * t - 1.0, 3.0 * t - 2.0), 0.0, 1.0);
    return vec3(t);
}

void main()
{
    ivec2 p = ivec2(gl_GlobalInvocationID.xy);
    ivec2 size = textureSize(uSrc, 0);
    if (p.x >= size.x || p.y >= size.y)
        return;
    vec4 v = vec4(texelFetch(uSrc, p, 0));
    vec3 c;
    if (uMode <= 3)
        c = Map(v[uMode]);
    else if (uMode == 4)
        c = Map(length(v.rg));
    else if (uMode == 5)
        c = vec3(clamp(vec2(Norm(v.r), Norm(v.g)), 0.0, 1.0), 0.0);
    else
        c = clamp(vec3(Norm(v.r), Norm(v.g), Norm(v.b)), 0.0, 1.0);
    imageStore(uOut, p, vec4(c, 1.0));
}
)";

		struct View
		{
			int mode = 0;
			int map = 0;
			float min = 0.f;
			float max = 1.f;
			float zoom = 0.f; //0: fit the window's width
			GLuint picture = 0;
			uint32_t width = 0;
			uint32_t height = 0;
		};

		struct DebugState
		{
			//0: float sampler, 1: int, 2: uint. 0 = not compiled yet; failed = don't retry.
			uint32_t programs[3] = { 0, 0, 0 };
			bool failed[3] = { false, false, false };
			std::unordered_map<String, View> views;
		};

		DebugState& D()
		{
			static DebugState state;
			return state;
		}

		int Variant(ComputeFormat format)
		{
			if (format == ComputeFormat::R32I) return 1;
			if (format == ComputeFormat::R32UI) return 2;
			return 0;
		}

		uint32_t Channels(ComputeFormat format)
		{
			switch (format)
			{
			case ComputeFormat::RG32F: case ComputeFormat::RG16F: return 2;
			case ComputeFormat::RGBA32F: case ComputeFormat::RGBA16F: case ComputeFormat::RGBA8: return 4;
			default: return 1;
			}
		}

		const char* FormatName(ComputeFormat format)
		{
			switch (format)
			{
			case ComputeFormat::R32F: return "R32F";
			case ComputeFormat::RG32F: return "RG32F";
			case ComputeFormat::RGBA32F: return "RGBA32F";
			case ComputeFormat::R16F: return "R16F";
			case ComputeFormat::RG16F: return "RG16F";
			case ComputeFormat::RGBA16F: return "RGBA16F";
			case ComputeFormat::R32I: return "R32I";
			case ComputeFormat::R32UI: return "R32UI";
			case ComputeFormat::RGBA8: return "RGBA8";
			}
			return "?";
		}

		//One texel of a readback, as floats (RGBA8 as 0..1, like the sampler gives it).
		bool ReadTexel(const ComputeReadback& rb, uint32_t x, uint32_t y, float out[4])
		{
			if (x >= rb.width || y >= rb.height)
				return false;
			const uint32_t ch = Channels(rb.format);
			const size_t i = ((size_t)y * rb.width + x) * ch;
			out[0] = out[1] = out[2] = 0.f;
			out[3] = 1.f;
			for (uint32_t c = 0; c < ch; c++)
			{
				switch (rb.format)
				{
				case ComputeFormat::R32I: out[c] = (float)rb.As<int32_t>()[i + c]; break;
				case ComputeFormat::R32UI: out[c] = (float)rb.As<uint32_t>()[i + c]; break;
				case ComputeFormat::RGBA8: out[c] = rb.As<uint8_t>()[i + c] / 255.f; break;
				default: out[c] = rb.As<float>()[i + c]; break;
				}
			}
			return true;
		}

		//The value the view's mode shows (the largest channel's for the colour modes).
		float ModeValue(const float v[4], int mode)
		{
			if (mode <= 3)
				return v[mode];
			if (mode == 4)
				return std::sqrt(v[0] * v[0] + v[1] * v[1]);
			return v[0];
		}

		void FitRange(View& view, const ComputeReadback& rb)
		{
			float lo = FLT_MAX, hi = -FLT_MAX;
			float v[4];
			for (uint32_t y = 0; y < rb.height; y++)
			{
				for (uint32_t x = 0; x < rb.width; x++)
				{
					ReadTexel(rb, x, y, v);
					const int last = view.mode == 5 ? 1 : view.mode == 6 ? 2 : 0;
					for (int c = 0; c <= last; c++)
					{
						const float m = view.mode >= 5 ? v[c] : ModeValue(v, view.mode);
						if (!std::isfinite(m))
							continue;
						lo = std::min(lo, m);
						hi = std::max(hi, m);
					}
				}
			}
			if (lo > hi)
				return;
			if (lo == hi)
				hi = lo + 1.f;
			view.min = lo;
			view.max = hi;
		}

		bool EnsureProgram(int variant)
		{
			DebugState& d = D();
			if (d.programs[variant] || d.failed[variant])
				return d.programs[variant] != 0;
			static const char* defines[3] = { "", "#define SC_INT\n", "#define SC_UINT\n" };
			String source = String("#version 430\n") + defines[variant] + kVisSource;
			Vec3u local;
			uint32_t program = 0;
			if (!ComputeRuntime::CompileProgram(source, "compute_debug_view", program, local))
			{
				d.failed[variant] = true;
				return false;
			}
			d.programs[variant] = program;
			return true;
		}

		//Draw the texture into the view's picture (render thread, inside OnImGui).
		bool Paint(View& view, GLuint source, uint32_t width, uint32_t height, ComputeFormat format)
		{
			const int variant = Variant(format);
			if (!EnsureProgram(variant))
				return false;
			if (view.picture && (view.width != width || view.height != height))
			{
				glDeleteTextures(1, &view.picture);
				view.picture = 0;
			}
			if (!view.picture)
			{
				glGenTextures(1, &view.picture);
				glBindTexture(GL_TEXTURE_2D, view.picture);
				glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, (GLsizei)width, (GLsizei)height);
				//Nearest: cells stay crisp when zoomed in.
				glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
				glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
				glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
				glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
				glBindTexture(GL_TEXTURE_2D, 0);
				glObjectLabel(GL_TEXTURE, view.picture, -1, "compute debug view");
				view.width = width;
				view.height = height;
			}

			//Leave GL as found: the program, unit 0's texture, the active unit.
			GLint oldProgram = 0, oldActive = 0, oldTexture = 0;
			glGetIntegerv(GL_CURRENT_PROGRAM, &oldProgram);
			glGetIntegerv(GL_ACTIVE_TEXTURE, &oldActive);
			glActiveTexture(GL_TEXTURE0);
			glGetIntegerv(GL_TEXTURE_BINDING_2D, &oldTexture);

			const GLuint program = D().programs[variant];
			glUseProgram(program);
			glUniform1i(glGetUniformLocation(program, "uMode"), view.mode);
			glUniform1i(glGetUniformLocation(program, "uMap"), view.map);
			glUniform2f(glGetUniformLocation(program, "uRange"), view.min, view.max);
			glBindTexture(GL_TEXTURE_2D, source);
			glBindImageTexture(0, view.picture, 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_RGBA8);
			glDispatchCompute((width + 7) / 8, (height + 7) / 8, 1);
			//ImGui samples the picture when it draws, later this frame.
			glMemoryBarrier(GL_TEXTURE_FETCH_BARRIER_BIT | GL_SHADER_IMAGE_ACCESS_BARRIER_BIT);
			glBindImageTexture(0, 0, 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_RGBA8);

			glBindTexture(GL_TEXTURE_2D, (GLuint)oldTexture);
			glActiveTexture((GLenum)oldActive);
			glUseProgram((GLuint)oldProgram);
			return true;
		}
	}
#endif

	void Compute::DebugView(ComputeTexture texture, const String& label)
	{
#ifdef SC_IMGUI
		const String key = std::to_string(texture.id) + "/" + label;
		ImGui::PushID(key.c_str());
		GLuint gl = 0;
		uint32_t width = 0, height = 0;
		ComputeFormat format = ComputeFormat::R32F;
		if (!ComputeRuntime::TextureInfo(texture.id, gl, width, height, format))
		{
			auto it = D().views.find(key);
			if (it != D().views.end())
			{
				if (it->second.picture)
					glDeleteTextures(1, &it->second.picture);
				D().views.erase(it);
			}
			ImGui::TextDisabled("%s: compute texture %u isn't there (not made yet, or destroyed).",
				label.empty() ? "Compute texture" : label.c_str(), texture.id);
			ImGui::PopID();
			return;
		}
		View& view = D().views[key];
		const ComputeReadback* rb = Compute::GetReadback(texture);
		//A rect readback (Compute::ReadTexture with a rect) gives values inside its rect only.
		if (rb && (rb->x + rb->width > width || rb->y + rb->height > height))
			rb = nullptr;

		ImGui::Text("%s%s%u x %u %s", label.c_str(), label.empty() ? "" : ": ", width, height, FormatName(format));
		ImGui::SetNextItemWidth(130.f);
		ImGui::Combo("##mode", &view.mode, kModes, IM_ARRAYSIZE(kModes));
		ImGui::SameLine();
		ImGui::SetNextItemWidth(90.f);
		ImGui::BeginDisabled(view.mode >= 5);
		ImGui::Combo("##map", &view.map, kMaps, IM_ARRAYSIZE(kMaps));
		ImGui::EndDisabled();
		ImGui::SameLine();
		ImGui::BeginDisabled(rb == nullptr);
		if (ImGui::Button("Auto") && rb)
			FitRange(view, *rb);
		ImGui::EndDisabled();
		if (rb == nullptr && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
			ImGui::SetTooltip("Needs a readback: Compute::ReadTexture this texture.");
		const float speed = std::max(std::abs(view.max - view.min) * 0.005f, 1e-4f);
		ImGui::SetNextItemWidth(220.f);
		ImGui::DragFloatRange2("range", &view.min, &view.max, speed, 0.f, 0.f, "%.4g", "%.4g");
		ImGui::SetNextItemWidth(220.f);
		ImGui::SliderFloat("zoom", &view.zoom, 0.f, 16.f, view.zoom <= 0.f ? "fit" : "%.1fx");

		if (Paint(view, gl, width, height, format))
		{
			float zoom = view.zoom;
			if (zoom <= 0.f)
				zoom = std::max(ImGui::GetContentRegionAvail().x, 64.f) / (float)width;
			const ImVec2 size((float)width * zoom, (float)height * zoom);
			const ImVec2 origin = ImGui::GetCursorScreenPos();
			//Row 0 is the bottom row: flip V so it draws at the bottom.
			ImGui::Image((ImTextureID)view.picture, size, ImVec2(0, 1), ImVec2(1, 0));
			if (ImGui::IsItemHovered())
			{
				const ImVec2 m = ImGui::GetMousePos();
				const int x = (int)((m.x - origin.x) / zoom);
				const int y = (int)height - 1 - (int)((m.y - origin.y) / zoom);
				if (x >= 0 && y >= 0 && x < (int)width && y < (int)height)
				{
					float v[4];
					//Outside a rect readback, x - rb->x wraps round and ReadTexel says no.
					if (rb && ReadTexel(*rb, (uint32_t)x - rb->x, (uint32_t)y - rb->y, v))
					{
						const uint32_t ch = Channels(format);
						if (ch == 1)
							ImGui::SetTooltip("(%d, %d): %.5g\nreadback tag %llu", x, y, v[0], (unsigned long long)rb->tag);
						else if (ch == 2)
							ImGui::SetTooltip("(%d, %d): %.5g, %.5g\nreadback tag %llu", x, y, v[0], v[1], (unsigned long long)rb->tag);
						else
							ImGui::SetTooltip("(%d, %d): %.5g, %.5g, %.5g, %.5g\nreadback tag %llu", x, y, v[0], v[1], v[2], v[3], (unsigned long long)rb->tag);
					}
					else
						ImGui::SetTooltip("(%d, %d)\nno readback: Compute::ReadTexture for values", x, y);
				}
			}
		}
		else
			ImGui::TextDisabled("The debug view's shader didn't compile (see the log).");
		ImGui::PopID();
#else
		(void)texture;
		(void)label;
#endif
	}

	void ComputeRuntime::ShutdownDebugThread()
	{
#ifdef SC_IMGUI
		DebugState& d = D();
		for (auto& [key, view] : d.views)
		{
			if (view.picture)
				glDeleteTextures(1, &view.picture);
		}
		d.views.clear();
		for (int i = 0; i < 3; i++)
		{
			if (d.programs[i])
				glDeleteProgram(d.programs[i]);
			d.programs[i] = 0;
			d.failed[i] = false;
		}
#endif
	}
}
