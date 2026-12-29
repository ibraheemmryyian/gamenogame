// One square of the pack, a box or the recipe list: a picture, a name, how many, how worn. Painted by hand so it
// needs no textures. Click picks, right or double click does the main thing, shift click moves it across, and it
// drags onto other squares.
#pragma once

#include "CoreMinimal.h"
#include "Input/DragAndDrop.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SLeafWidget.h"
#include "UI/Rules/Z1Icons.h"
#include <vector>

struct FZ1CellLook
{
	std::vector<z1::hud::Stroke> Icon;
	FString Name, Corner;              // Corner: how many, or rounds in the gun
	float Condition = -1.f;            // 0..1, under 0 for things that do not wear
	int32 Key = 0;                     // belt number to show, 0 for none
	bool bEmpty = false, bHeld = false, bDim = false;
};

class FZ1CellDrag : public FDragDropOperation
{
public:
	DRAG_DROP_OPERATOR_TYPE(FZ1CellDrag, FDragDropOperation)

	bool bBox = false;
	int32 Index = 0;
	FString Name;

	static TSharedRef<FZ1CellDrag> Make(bool bFromBox, int32 From, const FString& What);
	virtual TSharedPtr<SWidget> GetDefaultDecorator() const override;
};

class SZ1Cell : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SZ1Cell) : _Size(FVector2D(88, 78)) {}
		SLATE_ARGUMENT(FZ1CellLook, Look)
		SLATE_ARGUMENT(FVector2D, Size)
	SLATE_END_ARGS()

	void Construct(const FArguments& Args);

	TFunction<void()> OnPick, OnMain, OnAcross;
	TFunction<void(bool)> OnHover;
	TFunction<void(const FZ1CellDrag&)> OnDropped;
	TFunction<bool()> IsPicked;
	bool bBox = false;
	int32 Index = 0;

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Culling, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override;
	virtual FVector2D ComputeDesiredSize(float) const override { return Size; }
	virtual FReply OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual FReply OnMouseButtonUp(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual FReply OnMouseButtonDoubleClick(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual void OnMouseEnter(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual void OnMouseLeave(const FPointerEvent& Event) override;
	virtual FReply OnDragDetected(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual FReply OnDrop(const FGeometry& Geometry, const FDragDropEvent& Event) override;
	virtual void OnDragEnter(const FGeometry& Geometry, const FDragDropEvent& Event) override;
	virtual void OnDragLeave(const FDragDropEvent& Event) override;

private:
	FZ1CellLook Look;
	FVector2D Size = FVector2D(88, 78);
	bool bOver = false;
};
