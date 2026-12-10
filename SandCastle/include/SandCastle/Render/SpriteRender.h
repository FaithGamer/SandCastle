#pragma once

#include <vector>
#include "SandCastle/Core/std_macros.h"
#include "SandCastle/Render/Rect.h"
#include "SandCastle/Render/Texture.h"
#include "SandCastle/Render/Material.h"
#include "SandCastle/Render/Sprite.h"
#include "SandCastle/Render/Layer.h"
#include "SandCastle/Render/Color.h"

namespace SandCastle
{
	/// @brief ECS component that draws a Sprite at the entity's Transform.
	/// Pair with a Transform on the same entity. The SpriteRenderSystem submits
	/// it to the renderer each frame using the material/layer/color set here.
	class SpriteRender
	{
	public:
		SpriteRender();
		SpriteRender(Sprite* sprite, MaterialID material = 0);

		/// @brief Replace the displayed sprite.
		void SetSprite(Sprite* sprite);
		/// @brief Override the material used to render the sprite.
		void SetMaterial(MaterialID Material);
		/// @brief Override the render layer this sprite is drawn on.
		void SetLayer(LayerID Layer);

		/// @brief Hide or show the sprite without destroying the entity. A hidden sprite is skipped by
		/// SpriteRenderSystem before it reaches the batcher (no quad pushed, no cost there). Everything else
		/// keeps running: an Animator still advances frames (shown again, it's on the current frame), and
		/// Transform, physics and other components are untouched. Visible by default.
		inline void SetVisible(bool visible)
		{
			m_visible = visible;
		}

		/// @brief True unless hidden with SetVisible(false).
		inline bool IsVisible() const
		{
			return m_visible;
		}

		inline Sprite* GetSprite() const
		{
			return m_sprite;
		}

		inline const Texture* GetTexture() const
		{
			return m_sprite->GetTexture();
		}

		inline MaterialID GetMaterialID() const
		{
			return m_material;
		}

		inline LayerID GetLayer() const
		{
			return m_layer;
		}

	public:
		Color color;
		LayerID m_layer;
		static LayerID defaultLayer;
	
	protected:
		MaterialID m_material = 0;
		Sprite* m_sprite;
		bool m_visible = true;

	};
}
