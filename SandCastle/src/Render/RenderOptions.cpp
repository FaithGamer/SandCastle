#include "pch.h"


#include <glad/glad.h>
#include "SandCastle/Render/RenderOptions.h"

namespace SandCastle
{

	RenderOptions::RenderOptions() : m_depthTest(true)
	{

	}
	void RenderOptions::Bind()
	{
		if (m_depthTest)
			glEnable(GL_DEPTH_TEST);
		else
			glDisable(GL_DEPTH_TEST);
	}
	void RenderOptions::SetDepthTest(bool active)
	{
		m_depthTest = active;
	}
	void RenderOptions::SetBlend(BlendMode blend)
	{
		m_blend = blend;
	}
	BlendMode RenderOptions::GetBlend() const
	{
		return m_blend;
	}
	uint32_t RenderOptions::GetID()
	{
		return 0;
	}
	bool RenderOptions::GetDepthTest()
	{
		return m_depthTest;
	}
}
