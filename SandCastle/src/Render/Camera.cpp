#include "pch.h"

#include <glm/gtc/matrix_transform.hpp>

#include "SandCastle/Core/Vec.h"
#include "SandCastle/Render/Camera.h"
#include "SandCastle/Core/Log.h"
#include "SandCastle/Core/Math.h"
#include "SandCastle/Render/Window.h"

namespace SandCastle
{
	Camera* Camera::main = nullptr;
	Camera::Camera()
		:m_position(0, 0, -1), m_target(0, 0, 0), m_worldUp(0, 1, 0), m_localBack(0, 0, 1), m_localRight(1, 0, 0), m_localUp(0, 1, 0),
		m_yaw(0), m_pitch(0), m_roll(0),
		m_fieldOfView(45.f), m_aspectRatio(1), m_nearClippingPlane(-98), m_farClippingPlane(98),
		m_needComputeProjectionMatrix(true), m_needComputeViewMatrix(true), m_projectionMatrix(1.f),
		m_viewMatrix(1.f), m_orthographic(true),
		zoom(0.02f)
	{
		m_targetSize = (Vec2f)Window::GetSize();
	}

	Camera::~Camera()
	{

	}

	void Camera::SetOrthographic(bool orthographic)
	{
		m_orthographic = orthographic;
		m_needComputeProjectionMatrix = true;
	}

	void Camera::SetPosition(Vec3f position)
	{
		m_position = position;
		m_needComputeViewMatrix = true;
	}

	void Camera::SetRotation(Vec3f eulerAngles)
	{
		m_yaw = eulerAngles.x;
		m_pitch = eulerAngles.y;
		m_roll = eulerAngles.z;
		ComputeDirection();
		m_needComputeViewMatrix = true;
	}

	void Camera::SetTarget(Vec3f target)
	{
		m_target = target;
		m_needComputeViewMatrix = true;
	}

	void Camera::SetPosition(float x, float y, float z)
	{
		m_position = Vec3f(x, y, z);
		m_needComputeViewMatrix = true;
	}

	void Camera::SetRotation(float x, float y, float z)
	{
		m_yaw = x;
		m_pitch = y;
		m_roll = z;
		ComputeDirection();
		m_needComputeViewMatrix = true;
	}

	void Camera::SetTarget(float x, float y, float z)
	{
		m_target = Vec3f(x, y, z);
		m_needComputeViewMatrix = true;
	}

	void Camera::SetFieldOfView(float fieldOfView)
	{
		m_fieldOfView = fieldOfView;
		m_needComputeProjectionMatrix = true;
	}

	void Camera::SetAspectRatio(float aspectRatio)
	{
		ComputePixelPerfect();
		if (m_px.targetRatio > 0)
		{

		}
		m_aspectRatio = aspectRatio;
		m_needComputeViewMatrix = true;
		m_needComputeProjectionMatrix = true;
	}

	void Camera::SetAspectRatio(Vec2u xOverY)
	{
		m_targetSize = xOverY;
		SetAspectRatio((float)xOverY.x / (float)xOverY.y);
	}

	void Camera::SetNearClippingPlane(float nearClippingPlane)
	{
		//Range recommended for compatibility with AMD 6750XT
		//-96 to +96 = 0.2 min distance for Z buffer)
		m_nearClippingPlane = nearClippingPlane;
		m_needComputeProjectionMatrix = true;
		m_needComputeViewMatrix = true;
	}

	void Camera::SetFarClippingPlane(float farClippingPlane)
	{
		//Range recommended for compatibility with AMD 6750XT
		//-96 to +96 = 0.2 min distance for Z buffer)
		m_farClippingPlane = farClippingPlane;
		m_needComputeProjectionMatrix = true;
		m_needComputeViewMatrix = true;
	}

	void Camera::SetPxZoom(float scale)
	{
		if (m_px.pxStep <= 0)
		{
			LOG_WARN("Setting camera PxZoom but no pxStep constraints set.");
			return;
		}
		m_px.pxZoom = scale;
		m_pxUnsnapped = false;
		zoom = SnapPxZoom(scale) / (float)m_px.pxStep;
		m_needComputeViewMatrix = true;
	}

	float Camera::SnapPxZoom(float scale) const
	{
		if (m_px.pxStep <= 0)
			return scale;
		//Screen pixels per world unit is zoom * targetSize.y / pxStep: it must
		//stay a whole number or nearest sampling drops/doubles texel rows.
		//Unzoom therefore snaps to multiples of 1/(targetSize.y/pxStep) - a
		//power of two like 0.5 lands on 1.5 px per texel when that quotient is
		//odd (e.g. 1080p at pxStep 360).
		float steps = std::max(1.f, (float)m_targetSize.y / (float)m_px.pxStep);
		if (scale < 1.f)
			return std::max(1.f, std::round(scale * steps)) / steps;
		return std::round(scale);
	}

	void Camera::SetPxZoomUnsnapped(float scale)
	{
		if (m_px.pxStep <= 0)
		{
			LOG_WARN("Setting camera PxZoom but no pxStep constraints set.");
			return;
		}
		m_px.pxZoom = scale;
		m_pxUnsnapped = true;
		zoom = scale / (float)m_px.pxStep;
		m_needComputeViewMatrix = true;
	}

	float Camera::GetPxZoom() const
	{
		if (m_px.pxStep <= 0)
			return 0.f;
		return zoom * (float)m_px.pxStep;
	}

	float Camera::GetNearClippingPlane()
	{
		return m_nearClippingPlane;
	}

	float Camera::GetFarClippingPlane()
	{
		return m_farClippingPlane;
	}

	void Camera::SetConstraints(Constraints constraints)
	{
		m_px = constraints;
		m_pxUnsnapped = false;
		ComputePixelPerfect();
	}

	void Camera::MoveWorld(Vec3f offset)
	{
		m_position += offset;
		m_needComputeViewMatrix = true;
	}

	void Camera::MoveWorld(float x, float y, float z)
	{
		m_position += Vec3f(x, y, z);
		m_needComputeProjectionMatrix = true;
	}

	void Camera::MoveLocalX(float offset)
	{
		m_position += Vec3f(m_localRight.x * offset,
			m_localRight.y * offset,
			m_localRight.z * offset);
		m_needComputeViewMatrix = true;
	}

	void Camera::MoveLocalZ(float offset)
	{
		m_position += Vec3f(m_localBack.x * offset,
			m_localBack.y * offset,
			m_localBack.z * offset);
		m_needComputeViewMatrix = true;
	}
	void Camera::Yaw(float yaw)
	{
		m_yaw += yaw;
		ComputeDirection();
		m_needComputeViewMatrix = true;
	}

	void Camera::Pitch(float pitch)
	{
		m_pitch += pitch;
		ComputeDirection();
		m_needComputeViewMatrix = true;

	}

	void Camera::Roll(float roll)
	{
		m_roll += roll;
		ComputeDirection();
		m_needComputeViewMatrix = true;
	}

	void Camera::SetYaw(float yaw)
	{
		m_yaw = yaw;
		ComputeDirection();
		m_needComputeViewMatrix = true;
	}

	void Camera::SetPitch(float pitch)
	{
		m_pitch = pitch;
		ComputeDirection();
		m_needComputeViewMatrix = true;
	}

	void Camera::SetRoll(float roll)
	{
		m_roll = roll;
		ComputeDirection();
		m_needComputeViewMatrix = true;
	}
	Vec3f Camera::GetPosition() const
	{
		return m_position;
	}
	float Camera::GetAspectRatio() const
	{
		return m_aspectRatio;
	}
	Mat4 Camera::GetViewMatrix() const
	{
		if (m_needComputeViewMatrix)
		{
			ComputeViewMatrix();
			m_needComputeViewMatrix = false;
		}
		return m_viewMatrix;
	}

	Mat4 Camera::GetProjectionMatrix() const
	{
		if (m_needComputeProjectionMatrix)
		{
			ComputeProjectionMatrix();
			m_needComputeProjectionMatrix = false;
		}
		return m_projectionMatrix;
	}

	Mat4 Camera::GetTargetViewMatrix() const
	{
		return glm::lookAt((glm::vec3)m_position, (glm::vec3)m_target, (glm::vec3)m_worldUp);
	}
	Vec2u Camera::GetTargetSize() const
	{
		return m_targetSize;
	}
	float Camera::GetReduction() const
	{
		return m_reduction;
	}
	Camera::Constraints Camera::GetConstraints() const
	{
		return m_px;
	}
	Vec2f Camera::WorldToScreen(Vec3f worldPosition, Vec2u screenSize) const
	{
		if (m_orthographic)
		{
			//Exact inverse of ScreenToWorld: the renderer scales world by
			//zoom * reduction, so dividing by the reduction here put every point
			//1/reduction^2 too far from the centre whenever the view is letterboxed.
			Vec2f screenNorm =
				Vec2f(-worldPosition.x / m_aspectRatio * zoom * m_reduction, worldPosition.y * zoom * m_reduction)
				- Vec2f(-m_position.x / m_aspectRatio * zoom * m_reduction, m_position.y * zoom * m_reduction);
			return Vec2f((-screenNorm.x + 0.5f) * screenSize.x, (-screenNorm.y + 0.5f) * screenSize.y);
		}
		else
		{
			LOG_ERROR("WorldToScreen not implemented for perspective camera");
			return Vec2f(0, 0);
		}

	}
	Vec3f Camera::ScreenToWorld(Vec2f screenPosition, Vec2u screenSize) const
	{
		//todo perspective
		if (m_orthographic)
		{
			Vec2f screenNorm = { screenPosition.x / screenSize.x - 0.5f, screenPosition.y / screenSize.y - 0.5f };
			return{ screenNorm.x * m_aspectRatio / zoom / m_reduction + m_position.x,
			-screenNorm.y / zoom / m_reduction + m_position.y, 0 };
		}
		else
		{
			LOG_WARN("ScreenToWorld not implemented for perspective camera");
			return Vec3f(0, 0, 0);
		}
	}

	void Camera::ComputeViewMatrix() const
	{
		m_viewMatrix = glm::lookAt(
			(glm::vec3)m_position * zoom * m_reduction * 2.f,
			(glm::vec3)m_position * zoom * m_reduction * 2.f + (glm::vec3)m_localBack, (glm::vec3)m_localUp);

		//view matrix will be composed like this
		// 
		//		r = localRight
		//		u = localUp
		//		d = localBack
		//		p = position

		/*

		r.x, r.y, r.z, p.x
		u.x, u.y, u.z, p.y
		d.x, d.y, d.z, p.z
		0.0, 0.0, 0.0, 1.0

		*/
	}

	void Camera::ComputeDirection()
	{
		//Calculate view direction (in fact the opposite this is why it's called back here)
		Vec3f back;
		back.x = cos(glm::radians(m_yaw - 90.0f)) * cos(glm::radians(m_pitch));
		back.y = sin(glm::radians(m_pitch));
		back.z = sin(glm::radians(m_yaw - 90.0f)) * cos(glm::radians(m_pitch));

		// normalize the vectors, because their length gets closer to 0 the more you look up or down which results in slower movement.
		m_localBack = back.Normalized();
		m_localRight = (m_localBack.Cross(m_worldUp)).Normalized();
		//m_localRight = glm::normalize(glm::cross((glm::vec3)m_localBack, (glm::vec3)m_worldUp));
		/*Vec3f rightWithRoll = m_localRight;
		rightWithRoll.x += cos(glm::radians(m_roll));
		rightWithRoll.y -= sin(glm::radians(m_roll));*/
		m_localUp = (m_localRight.Cross(m_localBack)).Normalized();
		//m_localUp = glm::normalize(glm::cross((glm::vec3)m_localRight, (glm::vec3)m_localBack));
	}

	void Camera::ComputePixelPerfect()
	{
		//Even-floored to match the viewport the renderer actually uses
		//(Window::Bind / RenderTexture::Bind floor to even).
		unsigned int ww = (unsigned int)Math::FloorToEven(Window::GetSize().x);
		unsigned int wh = (unsigned int)Math::FloorToEven(Window::GetSize().y);
		m_reduction = 1.f; // reset
		if (m_px.pxStep > 0)
		{
			//Find the nearest/inferior multiple
			m_targetSize.y = std::max(m_px.pxStep, Math::FloorMultiple(wh, m_px.pxStep));
			ComputeReduction();
			//Make sure window is at least the target size
			if (wh < m_targetSize.y)
				Window::SetSize(ww, m_targetSize.y);
		}
		if (m_px.targetRatio > 0.01f)
		{
			//Match targetX with targetY
			m_targetSize.x = (unsigned int)std::round((float)m_targetSize.y * m_px.targetRatio);
			int safe = 0;

			while (m_px.pxStep > 0 && m_targetSize.x > ww)
			{
				//Reduce targetY by stepping
				if (m_targetSize.y > m_px.pxStep)
				{
					m_targetSize.y -= m_px.pxStep;
					ComputeReduction();
					m_targetSize.x = (unsigned int)std::round((float)m_targetSize.y * m_px.targetRatio);
				}
				else
				{
					//Only enforcing the window width can make the constraints match.
					m_targetSize.y = m_px.pxStep;
					ComputeReduction();
					m_targetSize.x = (unsigned int)std::round((float)m_targetSize.y * m_px.targetRatio);
					Window::SetSize(m_targetSize.x, wh);
					break;
				}
			}
			if (m_targetSize.x > ww)
			{
				//If stepping wasn't enabled
				//Set targetY with the largest possible that respect both the enforced ratio and the current window size
				m_targetSize.y = std::min(wh, (unsigned int)std::round((float)ww / m_px.targetRatio));
				ComputeReduction();
				//And inffer targetX
				m_targetSize.x = (unsigned int)std::round((float)m_targetSize.y * m_px.targetRatio);
			}
			if (m_px.pxStep > 0)
			{
				if (m_pxUnsnapped)
					SetPxZoomUnsnapped(m_px.pxZoom);
				else
					SetPxZoom(m_px.pxZoom);
			}
			m_needComputeViewMatrix = true;
		}
	}

	void Camera::ComputeReduction()
	{
		//Even-floored so the reduction cancels exactly against the even-floored
		//viewport height and the world->pixel scale stays whole.
		m_reduction = (float)m_targetSize.y / (float)Math::FloorToEven(Window::GetSize().y);
	}

	void Camera::ComputeProjectionMatrix() const
	{
		if (m_orthographic)
		{
			m_projectionMatrix = glm::ortho(
				m_aspectRatio,
				-m_aspectRatio,
				-1.f,
				1.f,
				m_nearClippingPlane,
				m_farClippingPlane);
		}
		else
		{
			m_projectionMatrix = glm::perspective(m_fieldOfView, m_aspectRatio, m_nearClippingPlane, m_farClippingPlane);
		}
	}
}