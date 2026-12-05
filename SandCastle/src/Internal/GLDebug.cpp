#include "pch.h"

#include <mutex>
#include <unordered_map>

#include "SandCastle/Internal/GLDebug.h"
#include "SandCastle/Core/Log.h"

namespace SandCastle
{
	bool GLDebug::IsVersionSupported()
	{
		return GLVersion.major > MinMajor || (GLVersion.major == MinMajor && GLVersion.minor >= MinMinor);
	}

#ifdef _DEBUG
	namespace
	{
		// One message id repeated every frame would flood the log: each id is logged this many times at most.
		constexpr int MaxRepeats = 10;
		std::mutex s_mutex;
		std::unordered_map<GLuint, int> s_counts;

		const char* SourceName(GLenum source)
		{
			switch (source)
			{
			case GL_DEBUG_SOURCE_API: return "API";
			case GL_DEBUG_SOURCE_WINDOW_SYSTEM: return "window system";
			case GL_DEBUG_SOURCE_SHADER_COMPILER: return "shader compiler";
			case GL_DEBUG_SOURCE_THIRD_PARTY: return "third party";
			case GL_DEBUG_SOURCE_APPLICATION: return "application";
			default: return "other";
			}
		}

		const char* TypeName(GLenum type)
		{
			switch (type)
			{
			case GL_DEBUG_TYPE_ERROR: return "error";
			case GL_DEBUG_TYPE_DEPRECATED_BEHAVIOR: return "deprecated";
			case GL_DEBUG_TYPE_UNDEFINED_BEHAVIOR: return "undefined behavior";
			case GL_DEBUG_TYPE_PORTABILITY: return "portability";
			case GL_DEBUG_TYPE_PERFORMANCE: return "performance";
			case GL_DEBUG_TYPE_MARKER: return "marker";
			default: return "other";
			}
		}

		void APIENTRY OnGLMessage(GLenum source, GLenum type, GLuint id, GLenum severity,
			GLsizei, const GLchar* message, const void* userParam)
		{
			if (severity == GL_DEBUG_SEVERITY_NOTIFICATION)
				return;
			int count;
			{
				std::lock_guard<std::mutex> lock(s_mutex);
				count = ++s_counts[id];
			}
			if (count > MaxRepeats)
				return;
			const char* context = userParam ? (const char*)userParam : "?";
			const char* more = count == MaxRepeats ? " (repeats of this id are no longer logged)" : "";
			if (severity == GL_DEBUG_SEVERITY_HIGH || type == GL_DEBUG_TYPE_ERROR)
			{
				LOG_ERROR("GL [{0} context] {1} {2} #{3}: {4}{5}", context, SourceName(source), TypeName(type), id, message, more);
			}
			else
			{
				LOG_WARN("GL [{0} context] {1} {2} #{3}: {4}{5}", context, SourceName(source), TypeName(type), id, message, more);
			}
		}
	}

	void GLDebug::EnableDebugOutput(const char* contextName)
	{
		GLint flags = 0;
		glGetIntegerv(GL_CONTEXT_FLAGS, &flags);
		if (!(flags & GL_CONTEXT_FLAG_DEBUG_BIT))
		{
			LOG_WARN("GL [{0} context] not a debug context: no GL debug output.", contextName);
			return;
		}
		glEnable(GL_DEBUG_OUTPUT);
		// Synchronous: the callback runs inside the failing GL call, so a breakpoint in it shows the caller.
		glEnable(GL_DEBUG_OUTPUT_SYNCHRONOUS);
		glDebugMessageCallback(OnGLMessage, contextName);
		glDebugMessageControl(GL_DONT_CARE, GL_DONT_CARE, GL_DONT_CARE, 0, nullptr, GL_TRUE);
		LOG_INFO("GL [{0} context] debug output on.", contextName);
	}
#else
	void GLDebug::EnableDebugOutput(const char*)
	{
	}
#endif
}
