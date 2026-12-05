#include "pch.h"

#include "SandCastle/Render/ComputeShader.h"
#include "SandCastle/Render/Shader.h"
#include "SandCastle/Core/Log.h"
#include "ComputeRuntime.h"

namespace SandCastle
{
	ComputeShader::ComputeShader(const String& path, const String& name)
		: m_name(name), m_path(path)
	{
		uint32_t program = 0;
		Vec3u localSize = { 1, 1, 1 };
		m_compiled = ComputeRuntime::CompileProgram(Shader::LoadShaderSourceFromFile(path), name, program, localSize);
		//Made before any compute pass can run (Assets' load), so both views are set here.
		m_program = program;
		m_localSize = localSize;
		m_renderLocalSize = localSize;
		ComputeRuntime::RegisterShader(this);
	}

	void ComputeShader::Reload()
	{
		uint32_t program = 0;
		Vec3u localSize = { 1, 1, 1 };
		if (!ComputeRuntime::CompileProgram(Shader::LoadShaderSourceFromFile(m_path), m_name, program, localSize))
		{
			if (m_compiled)
				LOG_ERROR("Compute shader {0} didn't compile: the previous version keeps running.", m_name);
			return;
		}
		m_compiled = true;
		m_localSize = localSize;
		ComputeRuntime::QueueShaderSwap(this, program, localSize);
	}
}
