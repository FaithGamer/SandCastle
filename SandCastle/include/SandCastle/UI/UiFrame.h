#pragma once
#include "SandCastle/Render/Layer.h"
#include "SandCastle/Render/Sprite.h"
#include "SandCastle/Render/Rect.h"
#include "SandCastle/Render/Color.h"
#include "SandCastle/ECS/Entity.h"


namespace SandCastle
{
	class Sprite;
	class Texture;
	class Material;
	class Ui;
	class UiElem;

	/// @brief 9-slice resizable frame used to draw canvas backgrounds, button
	/// backgrounds, load-bar frames, etc. A Template holds the 4 corner sprites
	/// plus the repeating border textures; a UiFrame instances that template at
	/// a specific size and updates the geometry when the size changes.
	class UiFrame
	{
	public:

		struct BorderSprite
		{
			BorderSprite() {}
			BorderSprite(Texture* tex, Rect rect, Vec2f worldDim);
			Sprite sprite;
			Vec2f wDim;
		};

		struct BorderSprites
		{
			BorderSprites()
			{
				sprites.reserve(5);
			}
			std::vector<BorderSprite> sprites;
		};

		/// @brief Reusable 9-slice description: 4 corner sprites + repeating border textures. Build with MakeTemplate.
		struct Template
		{
			//3x3 stretchable sprites.
			//Used for buttons or frames.
			bool fixedStep = false;
			std::vector<Sprite*> cornerSpr;
			std::vector<Texture*> repeatTex;
			/// @brief True when every corner sprite and border texture loaded. A frame whose
			/// template isn't valid draws nothing (checked when it's rebuilt, not per frame).
			bool IsValid() const
			{
				if (cornerSpr.size() != 4 || repeatTex.size() != 5)
					return false;
				for (auto s : cornerSpr) if (s == nullptr) return false;
				for (auto t : repeatTex) if (t == nullptr) return false;
				return true;
			}
		};

	public:
		UiFrame();
		~UiFrame();
		UiFrame(UiFrame::Template* templ, Material* material, LayerID layer);
		enum class TexBorder : int
		{
			Top,
			Left,
			Mid,
			Right,
			Bot
		};

		enum class SpriteCorner : int
		{
			TopLeft,
			TopRight,
			BotLeft,
			BotRight
		};

		/// @brief Build a Template from a 3x3 spritesheet on disk. fixedStep clamps growth to multiples of the border textures.
		static void MakeTemplate(Template& templ, const std::string& texture, bool fixedStep);
		/// @brief Tint every slice with `tint` (rgb only). Kept: the slices Update rebuilds wear it too.
		void SetColor(Color tint);
		/// @brief Set the alpha channel only. Kept like the tint.
		void SetAlpha(unsigned int alpha);
		/// @brief The tint and alpha the slices wear (opaque white by default).
		inline Color GetColor() const { return color; }
		/// @brief Recompute the frame geometry to fit `elem` at depth z.
		/// A null or invalid template draws nothing and returns the element's size (no crash).
		Vec2f Update(UiElem* elem, float z);
	public:
		Entity root;
	private:
		void ApplyColor();
	private:
		friend Ui;
		Color color;
		Vec2f size;
		UiFrame::Template* templ = nullptr;
		Material* material = nullptr;
		LayerID layer = 0;
	};
}