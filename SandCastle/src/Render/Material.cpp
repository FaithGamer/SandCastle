#include "pch.h"
#include "SandCastle/Render/Material.h"
#include <algorithm>
#include "SandCastle/Core/Log.h"
#include "SandCastle/Render/RenderOptions.h"

namespace SandCastle
{
	Material::Material(Shader* shader, MaterialID id, bool isLayer)
		: m_shader(shader),
		m_id(id),
		m_isLayer(isLayer),
		m_renderOptions(new RenderOptions)

	{
		ListUniforms();
	}
	void SandCastle::Material::Bind() const
	{
		for (auto& prop_kvp : m_properties)
		{
			switch (prop_kvp.second.type)
			{
			case GL_FLOAT_VEC2:
				m_shader->SetUniform(prop_kvp.second.location, prop_kvp.second.vec2);
				break;
			case GL_FLOAT_VEC3:
				m_shader->SetUniform(prop_kvp.second.location, prop_kvp.second.vec3);
				break;
			case GL_FLOAT_VEC4:
				m_shader->SetUniform(prop_kvp.second.location, prop_kvp.second.vec4);
				break;
			case GL_FLOAT:
				m_shader->SetUniform(prop_kvp.second.location, prop_kvp.second.f);
				break;
			case GL_INT:
				m_shader->SetUniform(prop_kvp.second.location, prop_kvp.second.i);
				break;
			}
		}
		for (auto& prop_kvp : m_arrayProperties)
		{
			switch (prop_kvp.second.type)
			{
			// Upload no more than the shader declares (extra values are dropped).
			case GL_INT:
			{
				GLsizei count = (std::min)((GLsizei)prop_kvp.second.i.size(), prop_kvp.second.size);
				if (count > 0)
					m_shader->SetUniformArray(prop_kvp.second.location, prop_kvp.second.i.data(), count);
				break;
			}
			case GL_FLOAT:
			{
				GLsizei count = (std::min)((GLsizei)prop_kvp.second.f.size(), prop_kvp.second.size);
				if (count > 0)
					m_shader->SetUniformArray(prop_kvp.second.location, prop_kvp.second.f.data(), count);
				break;
			}
			}
		}
		m_shader->Bind();
		m_renderOptions->Bind();
	}
	MaterialID Material::GetID() const
	{
		return m_id;
	}
	Shader* Material::GetShader() const
	{
		return m_shader;
	}
	RenderOptions* Material::GetRenderOptions() const
	{
		return m_renderOptions;
	}
	bool Material::IsLayer() const
	{
		return m_isLayer;
	}
	void Material::ListUniforms()
	{
		//List the existing uniforms
		GLint numUniforms = 0;
		auto shaderID = m_shader->GetGLID();
		glGetProgramiv(shaderID, GL_ACTIVE_UNIFORMS, &numUniforms);

		for (GLint i = 0; i < numUniforms; ++i) {
			char nameBuffer[256];
			GLsizei length = 0;
			GLint size = 0;
			GLenum type = 0;


			glGetActiveUniform(shaderID, i, sizeof(nameBuffer), &length, &size, &type, nameBuffer);

			std::string name(nameBuffer, length);

			if (size > 1) {
				size_t pos = name.find("[0]");
				if (pos != std::string::npos) {
					name = name.substr(0, pos);
				}
			}

			GLint location = glGetUniformLocation(shaderID, name.c_str());

			if (location == -1)
				continue;

			if (name == "uLiveDepth")
			{
				m_liveDepthLocation = location;
				continue;
			}

			if (size > 1)
				AddPropertyArray(type, name, location, size);
			else
				AddProperty(type, name, location);
		}
	}
	void Material::AddProperty(GLenum type, String name, GLint location)
	{
		switch (type)
		{
		case GL_INT:
		{
			MaterialProperty property(location, GL_INT, { .i = 0 });
			m_properties.insert(std::make_pair(name, property));
		}
		break;
		case GL_FLOAT:
		{
			MaterialProperty property(location, GL_FLOAT, { .f = 0.f });
			m_properties.insert(std::make_pair(name, property));
		}
		break;
		case GL_FLOAT_VEC2:
		{
			MaterialProperty property(location, GL_FLOAT_VEC2, { .vec2 = {0, 0} });
			m_properties.insert(std::make_pair(name, property));
		}
		break;
		case GL_FLOAT_VEC3:
		{
			MaterialProperty property(location, GL_FLOAT_VEC3, { .vec3 = {0, 0, 0} });
			m_properties.insert(std::make_pair(name, property));
		}
		break;
		case GL_FLOAT_VEC4:
		{
			MaterialProperty property(location, GL_FLOAT_VEC4, { .vec4 = {0, 0, 0, 0} });
			m_properties.insert(std::make_pair(name, property));
		}
		break;
		case GL_SAMPLER_2D:
			//Sampler set by the renderer, not a material property
			//(Mesa on Steam Deck reports the uTextures array with size 1)
			break;
		default:
			LOG_ERROR("Unsupported uniform type in shader {0} type GLenum: {1}, name: {2}", m_shader->GetName(), type, name);
			break;
		}
	}

	void Material::AddPropertyArray(GLenum type, String name, GLint location, GLsizei size)
	{
		MaterialPropertyArray property;
		switch (type)
		{
		case GL_INT:
			property.type = GL_INT;
			property.location = location;
			property.size = size;
			property.i.assign(size, 0);
			m_arrayProperties.insert(std::make_pair(name, property));
			break;
		case GL_FLOAT:
			property.type = GL_FLOAT;
			property.location = location;
			property.size = size;
			property.f.assign(size, 0.f);
			m_arrayProperties.insert(std::make_pair(name, property));
			break;
		case GL_SAMPLER_2D:
			//User can't use sampler2D[], this is set to avoid error message
			//Because it's used only by the renderer
			break;
		default:
			LOG_ERROR("Unsupported uniform-array type in shader {0} type GLenum: {1}", m_shader->GetName(), type);
			break;
		}

	}
	std::unordered_map<String, MaterialProperty>::iterator Material::FindProperty(const String& name)
	{
		auto it_prop = m_properties.find(name);
		if (it_prop == m_properties.end())
		{
			LOG_ERROR("The property {0}, doesn't exists for the shader {1}", name, m_shader->GetName());
		}
		return it_prop;
	}
	std::unordered_map<String, MaterialPropertyArray>::iterator Material::FindPropertyArray(const String& name)
	{
		auto it_prop = m_arrayProperties.find(name);
		if (it_prop == m_arrayProperties.end())
		{
			LOG_ERROR("The property array {0}, doesn't exists for the shader {1}", name, m_shader->GetName());
		}
		return it_prop;

	}
	bool Material::SetFloat(String name, float value)
	{
		auto it_prop = FindProperty(name);
		if (it_prop == m_properties.end())
			return false;
		if (it_prop->second.type != GL_FLOAT)
		{
			LOG_ERROR("The property {0}, in the shader {1}, is not of type float", name, m_shader->GetName());
			return false;
		}
		it_prop->second.f = value;
		return true;
	}
	bool Material::SetInt(String name, int value)
	{
		auto it_prop = FindProperty(name);
		if (it_prop == m_properties.end())
			return false;
		if (it_prop->second.type != GL_INT)
		{
			LOG_ERROR("The property {0}, in the shader {1}, is not of type float", name, m_shader->GetName());
			return false;
		}
		it_prop->second.i = value;
		return true;
	}
	bool Material::SetVec2f(String name, Vec2f value)
	{
		auto it_prop = FindProperty(name);
		if (it_prop == m_properties.end())
			return false;
		if (it_prop->second.type != GL_FLOAT_VEC2)
		{
			LOG_ERROR("The property {0}, in the shader {1}, is not of type vec2", name, m_shader->GetName());
			return false;
		}
		it_prop->second.vec2 = value;
		return true;
	}
	bool Material::SetVec3f(String name, Vec3f value)
	{
		auto it_prop = FindProperty(name);
		if (it_prop == m_properties.end())
			return false;
		if (it_prop->second.type != GL_FLOAT_VEC3)
		{
			LOG_ERROR("The property {0}, in the shader {1}, is not of type vec3", name, m_shader->GetName());
			return false;
		}
		it_prop->second.vec3 = value;
		return true;
	}
	bool Material::SetVec4f(String name, Vec4f value)
	{
		auto it_prop = FindProperty(name);
		if (it_prop == m_properties.end())
			return false;
		if (it_prop->second.type != GL_FLOAT_VEC4)
		{
			LOG_ERROR("The property {0}, in the shader {1}, is not of type vec4", name, m_shader->GetName());
			return false;
		}
		it_prop->second.vec4 = value;
		return true;
	}

	bool Material::SetFloatArray(String name, const std::vector<float>& value)
	{
		auto it_prop = FindPropertyArray(name);
		if (it_prop == m_arrayProperties.end())
			return false;
		if (it_prop->second.type != GL_FLOAT)
		{
			LOG_ERROR("The property array {0}, in the shader {1}, is not of type float", name, m_shader->GetName());
			return false;
		}
		it_prop->second.f = value;
		return true;
	}
	float Material::GetFloat(const String& name, float fallback) const
	{
		auto it = m_properties.find(name);
		if (it == m_properties.end() || it->second.type != GL_FLOAT) return fallback;
		return it->second.f;
	}
	int Material::GetInt(const String& name, int fallback) const
	{
		auto it = m_properties.find(name);
		if (it == m_properties.end() || it->second.type != GL_INT) return fallback;
		return it->second.i;
	}
	Vec2f Material::GetVec2f(const String& name, Vec2f fallback) const
	{
		auto it = m_properties.find(name);
		if (it == m_properties.end() || it->second.type != GL_FLOAT_VEC2) return fallback;
		return it->second.vec2;
	}
	Vec3f Material::GetVec3f(const String& name, Vec3f fallback) const
	{
		auto it = m_properties.find(name);
		if (it == m_properties.end() || it->second.type != GL_FLOAT_VEC3) return fallback;
		return it->second.vec3;
	}
	Vec4f Material::GetVec4f(const String& name, Vec4f fallback) const
	{
		auto it = m_properties.find(name);
		if (it == m_properties.end() || it->second.type != GL_FLOAT_VEC4) return fallback;
		return it->second.vec4;
	}
	bool Material::SetIntArray(String name, const std::vector<int>& value)
	{
		auto it_prop = FindPropertyArray(name);
		if (it_prop == m_arrayProperties.end())
			return false;
		if (it_prop->second.type != GL_INT)
		{
			LOG_ERROR("The property array {0}, in the shader {1}, is not of type int", name, m_shader->GetName());
			return false;
		}
		it_prop->second.i = value;
		return true;
	}
}