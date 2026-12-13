#pragma once

#include "SandCastle/UI/UiElem.h"
#include "SandCastle/UI/UiFrame.h"
#include "SandCastle/UI/UiEnum.h"
#include "SandCastle/Core/Bitmask.h"
#include "SandCastle/UI/UiContext.h"

namespace SandCastle
{
	class Ui;
	/// @brief Layout container holding child UiElems. Children are arranged
	/// according to the canvas's CanvasContext (padding/spacing/direction/alignment).
	/// Root canvases (no parent) honor the rootAnchor; nested canvases anchor top-left.
	class UiCanvas : public UiElem
	{
	public:
		/// @brief Per-axis flags marking which axes are fixed-size (vs auto-sizing
		/// to fit content). Used as a bitmask in `fixedSize`.
		typedef enum : uint8_t
		{
			Horizontal = 1,
			Vertical = 2
		}SizeLimit;
		
	public:
		~UiCanvas();
		/// @brief Will Update layout and parent layout on the next Ui::Update
		void MustUpdate();
		UiElem::Type GetType() const override;
		Vec2f GetPosition() const override;
		void SetPosition(Vec2f pos) override;
		inline CanvasAnchor GetAnchor() const
		{
			return anchor;
		}
		Vec2f GetAnchoredPosition() const;
		void AddElem(UiElem* elem);
		void RemoveElem(UiElem* elem);
		/// @brief Spacing between element inside the canvas
		void SetSpacing(Vec2f spacing);
		void SetMargin(Vec2f margin);
		/// @brief Set the canvas size. A positive component fixes that axis to
		/// the given size; a component <= 0 lets that axis stretch to fit content.
		void SetSize(Vec2f size);
		/// @brief Tint the canvas frame (rgb, multiplied into its art). Kept across resizes
		/// and Ui::ChangeFrame. No-op on a canvas built without a frame.
		void SetFrameColor(Color color);
		/// @brief Set the canvas frame's alpha (0-255), on top of its art's own. Kept across
		/// resizes and Ui::ChangeFrame. No-op on a canvas built without a frame.
		void SetFrameAlpha(unsigned int alpha);
		/// @brief Display-only root canvas (e.g. a HUD bar over the play area): true, and the mouse over it no
		/// longer counts as over UI, so left clicks pressed or released over it are not swallowed and reach
		/// Inputs as on empty screen. Draws as before. Only read on root canvases (nested ones are covered by
		/// their root's bounds). Hoverable widgets inside it still hover and get clicks. Default false.
		void SetClickThrough(bool clickThrough);
		/// @brief True if set display-only by SetClickThrough.
		inline bool IsClickThrough() const
		{
			return clickThrough;
		}

	public:
		Signal<UiCanvas*> mustUpdateSignal;
	private:
		friend Ui;
		void OnChildMustUpdate(UiCanvas* child);
		void OnDestroy(UiElem* elem);
		void UpdateLayout();
		Vec2f AnchorOffset() const;
	private:
		bool hasDestroyed = false;
		CanvasContext context;
		std::optional<UiFrame> frame;
		Bitmask8 fixedSize = 0;
		std::unordered_map<UiElem::ID, UiElem*> children;
		Vec2f sizeLimit = Vec2f(9999999.f, 9999999.f);
		CanvasAnchor anchor;
		bool mustUpdate = false;
		bool clickThrough = false;
	};
}