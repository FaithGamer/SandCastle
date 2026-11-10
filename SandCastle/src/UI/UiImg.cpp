#include "pch.h"
#include "SandCastle/UI/UiImg.h"
#include "SandCastle/UI/UiCanvas.h"
#include "SandCastle/Render/Sprite.h"

namespace SandCastle
{
	UiElem::Type UiImg::GetType() const
	{
		return UiElem::Type::Image;
	}
	void UiImg::SetPosition(Vec2f pos)
	{
		position = pos;
		//Offset sprite to make top left anchor no matter the sprite origin
		auto tr = root.Get<Transform>();
		auto rd = root.Get<SpriteRender>();
		auto spr = rd->GetSprite();
		if (spr)
		{
			auto dim = spr->GetDimensions();
			pos += Vec2f{
				((float)spr->orgX + 0.5f) * dim.x,
				((float)spr->orgY - 0.5f) * dim.y
			};
		}
		

		if (parent != nullptr)
		{
			pos += parent->GetPosition();
		}

		pos = {
		std::round(pos.x + margin.x),
		std::round(pos.y - margin.y)
		};
		root.gtr()->SetPosition(pos.x, pos.y, z+zOffset);
	}
	void UiImg::SetSprite(Sprite* spr)
	{
		root.Get<SpriteRender>()->SetSprite(spr);
		sprite = spr;
		SetPosition(position);
	}
	void UiImg::SetColor(const Color& color)
	{
		root.Get<SpriteRender>()->color = color;
	}
}