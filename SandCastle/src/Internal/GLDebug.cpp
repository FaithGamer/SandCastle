#include "pch.h"

#include <mutex>
#include <string>
#include <unordered_map>
#include <unordered_set>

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

	namespace
	{
		const char* ErrorName(GLenum error)
		{
			switch (error)
			{
			case GL_INVALID_ENUM: return "GL_INVALID_ENUM";
			case GL_INVALID_VALUE: return "GL_INVALID_VALUE";
			case GL_INVALID_OPERATION: return "GL_INVALID_OPERATION";
			case GL_STACK_OVERFLOW: return "GL_STACK_OVERFLOW";
			case GL_STACK_UNDERFLOW: return "GL_STACK_UNDERFLOW";
			case GL_OUT_OF_MEMORY: return "GL_OUT_OF_MEMORY";
			case GL_INVALID_FRAMEBUFFER_OPERATION: return "GL_INVALID_FRAMEBUFFER_OPERATION";
			case GL_CONTEXT_LOST: return "GL_CONTEXT_LOST";
			default: return "unknown GL error";
			}
		}

		// Render thread only: no lock. Keys are "<error> @ <where>".
		std::unordered_set<std::string> s_seenErrors;
	}

	bool GLDebug::CheckErrors(const char* where)
	{
		GLenum error = glGetError();
		if (error == GL_NO_ERROR)
			return false;
		// glGetError keeps one flag per error kind: a few reads empty them. A lost context
		// returns GL_CONTEXT_LOST forever, hence the cap.
		for (int i = 0; i < 32 && error != GL_NO_ERROR; i++, error = glGetError())
		{
			std::string key = std::string(ErrorName(error)) + " @ " + where;
			if (s_seenErrors.insert(key).second)
				LOG_ERROR("GL error {0} (0x{1:x}) after {2} (logged once; Renderer2D::SetGlErrorCheck).",
					ErrorName(error), (unsigned)error, where);
			if (error == GL_CONTEXT_LOST)
				break;
		}
		return true;
	}

	bool GLDebug::CheckErrors(const String& where)
	{
		return CheckErrors(where.c_str());
	}

	void GLDebug::LogLimits()
	{
		// Nothing pending from before is blamed on the queries below.
		while (glGetError() != GL_NO_ERROR) {}

		auto one = [](const char* name, GLenum pname)
			{
				GLint64 v = 0;
				glGetInteger64v(pname, &v);
				LOG_INFO("  {0}: {1}", name, (long long)v);
			};
		auto three = [](const char* name, GLenum pname)
			{
				GLint64 v[3] = { 0, 0, 0 };
				for (GLuint i = 0; i < 3; i++)
					glGetInteger64i_v(pname, i, &v[i]);
				LOG_INFO("  {0}: {1} x {2} x {3}", name, (long long)v[0], (long long)v[1], (long long)v[2]);
			};
		const GLubyte* glsl = glGetString(GL_SHADING_LANGUAGE_VERSION);
		LOG_INFO("GLSL: {0}", glsl ? (const char*)glsl : "?");
		LOG_INFO("GL limits:");
		one("GL_MAX_TEXTURE_SIZE", GL_MAX_TEXTURE_SIZE);
		one("GL_MAX_ARRAY_TEXTURE_LAYERS", GL_MAX_ARRAY_TEXTURE_LAYERS);
		one("GL_MAX_RENDERBUFFER_SIZE", GL_MAX_RENDERBUFFER_SIZE);
		one("GL_MAX_FRAMEBUFFER_WIDTH", GL_MAX_FRAMEBUFFER_WIDTH);
		one("GL_MAX_FRAMEBUFFER_HEIGHT", GL_MAX_FRAMEBUFFER_HEIGHT);
		one("GL_MAX_COLOR_ATTACHMENTS", GL_MAX_COLOR_ATTACHMENTS);
		one("GL_MAX_TEXTURE_IMAGE_UNITS (fragment)", GL_MAX_TEXTURE_IMAGE_UNITS);
		one("GL_MAX_VERTEX_TEXTURE_IMAGE_UNITS", GL_MAX_VERTEX_TEXTURE_IMAGE_UNITS);
		one("GL_MAX_COMPUTE_TEXTURE_IMAGE_UNITS", GL_MAX_COMPUTE_TEXTURE_IMAGE_UNITS);
		one("GL_MAX_COMBINED_TEXTURE_IMAGE_UNITS", GL_MAX_COMBINED_TEXTURE_IMAGE_UNITS);
		one("GL_MAX_TEXTURE_BUFFER_SIZE", GL_MAX_TEXTURE_BUFFER_SIZE);
		one("GL_MAX_VERTEX_ATTRIBS", GL_MAX_VERTEX_ATTRIBS);
		one("GL_MAX_ELEMENTS_VERTICES (hint)", GL_MAX_ELEMENTS_VERTICES);
		one("GL_MAX_ELEMENTS_INDICES (hint)", GL_MAX_ELEMENTS_INDICES);
		one("GL_MAX_UNIFORM_BLOCK_SIZE", GL_MAX_UNIFORM_BLOCK_SIZE);
		one("GL_MAX_UNIFORM_BUFFER_BINDINGS", GL_MAX_UNIFORM_BUFFER_BINDINGS);
		three("GL_MAX_COMPUTE_WORK_GROUP_COUNT", GL_MAX_COMPUTE_WORK_GROUP_COUNT);
		three("GL_MAX_COMPUTE_WORK_GROUP_SIZE", GL_MAX_COMPUTE_WORK_GROUP_SIZE);
		one("GL_MAX_COMPUTE_WORK_GROUP_INVOCATIONS", GL_MAX_COMPUTE_WORK_GROUP_INVOCATIONS);
		one("GL_MAX_COMPUTE_SHARED_MEMORY_SIZE", GL_MAX_COMPUTE_SHARED_MEMORY_SIZE);
		one("GL_MAX_IMAGE_UNITS", GL_MAX_IMAGE_UNITS);
		one("GL_MAX_COMPUTE_IMAGE_UNIFORMS", GL_MAX_COMPUTE_IMAGE_UNIFORMS);
		one("GL_MAX_FRAGMENT_IMAGE_UNIFORMS", GL_MAX_FRAGMENT_IMAGE_UNIFORMS);
		one("GL_MAX_SHADER_STORAGE_BUFFER_BINDINGS", GL_MAX_SHADER_STORAGE_BUFFER_BINDINGS);
		one("GL_MAX_SHADER_STORAGE_BLOCK_SIZE", GL_MAX_SHADER_STORAGE_BLOCK_SIZE);
		one("GL_MAX_COMPUTE_SHADER_STORAGE_BLOCKS", GL_MAX_COMPUTE_SHADER_STORAGE_BLOCKS);
		one("GL_MAX_VERTEX_SHADER_STORAGE_BLOCKS", GL_MAX_VERTEX_SHADER_STORAGE_BLOCKS);
		one("GL_MAX_FRAGMENT_SHADER_STORAGE_BLOCKS", GL_MAX_FRAGMENT_SHADER_STORAGE_BLOCKS);
		one("GL_MAX_COMBINED_SHADER_STORAGE_BLOCKS", GL_MAX_COMBINED_SHADER_STORAGE_BLOCKS);
		one("GL_SHADER_STORAGE_BUFFER_OFFSET_ALIGNMENT", GL_SHADER_STORAGE_BUFFER_OFFSET_ALIGNMENT);
		one("GL_MAX_ATOMIC_COUNTER_BUFFER_BINDINGS", GL_MAX_ATOMIC_COUNTER_BUFFER_BINDINGS);
		const GLenum error = glGetError();
		if (error != GL_NO_ERROR)
			LOG_WARN("GL limits: a query failed ({0}): its value above reads 0.", ErrorName(error));
		while (glGetError() != GL_NO_ERROR) {}
	}
}
