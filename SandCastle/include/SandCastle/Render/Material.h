#pragma once

#include <atomic>
#include <vector>
#include "SandCastle/Core/Vec.h"
#include "SandCastle/Core/std_macros.h"
#include "SandCastle/Render/Shader.h"
#include "SandCastle/Render/Compute.h"

namespace SandCastle
{
	class RenderOptions;
	class Renderer2D;
	typedef uint16_t MaterialID;
	struct MaterialProperty
	{
		GLint location;
		GLenum type;
		union {
			Vec4f vec4;
			Vec3f vec3;
			Vec2f vec2;
			float f;
			int i;
		};
	};
	struct MaterialPropertyArray
	{
		GLint location;
		GLenum type;
		/// @brief Element count the shader declares; Bind uploads at most this many.
		GLsizei size = 0;

		std::vector<int> i;
		std::vector<float> f;
	};
	/// @brief A Shader plus a named-uniform value table.
	/// Materials are created by Renderer2D::CreateMaterial and shared between
	/// SpriteRender components / UI elements. Setters return false when the
	/// uniform doesn't exist or has the wrong type.
	class Material
	{
	public:
		/// @brief Set a float uniform by name. Returns false if no such uniform.
		bool SetFloat(String name, float value);
		bool SetInt(String name, int value);
		bool SetVec2f(String name, Vec2f value);
		bool SetVec3f(String name, Vec3f value);
		bool SetVec4f(String name, Vec4f value);
		/// @brief Set a `uniform float name[N]` array (uploaded on Bind; values past N are dropped).
		bool SetFloatArray(String name, const std::vector<float>& value);
		/// @brief Set a `uniform int name[N]` array (uploaded on Bind; values past N are dropped).
		bool SetIntArray(String name, const std::vector<int>& value);

		/// @brief Sample a compute storage texture (a GPU simulation's grid: heat, air...)
		/// through the shader's `uniform sampler2D <uniform>` (isampler2D / usampler2D for
		/// the integer formats). Bound on texture units reserved from 16 up (the quad batch
		/// uses 0-15), one per sim texture of the material, up to 8 and the GPU's
		/// GL_MAX_TEXTURE_IMAGE_UNITS. The compute pass runs before any drawing and ends
		/// with a memory barrier, so the frame draws what this frame's dispatches wrote.
		/// Filtered as the texture was created (ComputeFilter); texel (0, 0) is uv (0, 0),
		/// the bottom-left. Any thread; set it again to swap textures (ping-pong), an
		/// invalid handle unbinds it. A destroyed texture samples as zero.
		/// Returns false (and logs) when the shader has no such sampler or no unit is left.
		bool SetTexture(ComputeTexture texture, const String& uniform);
		/// @brief The compute texture SetTexture gave this sampler ({} when none).
		ComputeTexture GetTexture(const String& uniform) const;

		/// @brief Read a uniform value. Returns the fallback if no such uniform
		/// exists or it has the wrong type. Silent on miss (unlike the setters).
		float GetFloat(const String& name, float fallback = 0.f) const;
		int GetInt(const String& name, int fallback = 0) const;
		Vec2f GetVec2f(const String& name, Vec2f fallback = {0.f, 0.f}) const;
		Vec3f GetVec3f(const String& name, Vec3f fallback = {0.f, 0.f, 0.f}) const;
		Vec4f GetVec4f(const String& name, Vec4f fallback = {0.f, 0.f, 0.f, 0.f}) const;

		/// @brief Direct access to the uniform table for generic iteration
		/// (e.g. dev panels rendering one widget per uniform).
		const std::unordered_map<String, MaterialProperty>& GetProperties() const { return m_properties; }

		/// @brief Bind this material's shader and upload all of its uniform values.
		void Bind() const;
		MaterialID GetID() const;
		Shader* GetShader() const;
		RenderOptions* GetRenderOptions() const;
		/// @brief True if this material is meant to composite a render layer (vs. drawing quads).
		bool IsLayer() const;
	private:
		friend Renderer2D;
		Material(Shader* shader, MaterialID id, bool isLayer);
		void ListUniforms();
		void AddProperty(GLenum type, String name, GLint location);
		void AddPropertyArray(GLenum type, String name, GLint location, GLsizei);
		std::unordered_map<String, MaterialProperty>::iterator FindProperty(const String& name);
		std::unordered_map<String, MaterialPropertyArray>::iterator FindPropertyArray(const String& name);
		void BindSimTextures() const;
		//to do, add render options
		std::unordered_map<String, MaterialProperty> m_properties;
		std::unordered_map<String, MaterialPropertyArray> m_arrayProperties;
		Shader* m_shader = nullptr;
		//Location of uLiveDepth, a uniform the renderer writes on every layer composite
		//(see Renderer2D::BindLayerDepth): not a property, -1 when the shader lacks it.
		GLint m_liveDepthLocation = -1;
		RenderOptions* m_renderOptions = nullptr;

		//Sim textures (SetTexture). The shader's own single samplers, listed once at
		//construction (read-only afterwards), and the bindings: a fixed array so the render
		//thread's Bind can read it while SetTexture (any thread) writes. An entry's location
		//and unit are written once, before m_simCount publishes it; its id changes freely.
		static constexpr uint32_t kMaxSimTextures = 8;
		static constexpr uint32_t kFirstSimUnit = 16;
		struct SimTexture
		{
			GLint location = -1;
			GLint unit = 0;
			std::atomic<uint32_t> id{ 0 };
		};
		std::unordered_map<String, GLint> m_samplers;
		SimTexture m_simTextures[kMaxSimTextures];
		std::atomic<uint32_t> m_simCount{ 0 };

		MaterialID m_id = 0;
		bool m_isLayer = false;
	};
}