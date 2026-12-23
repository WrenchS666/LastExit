// LAST EXIT - building blocks of the menus. All of them work with mouse, keyboard and gamepad; whatever the mouse is over
// takes the focus, so exactly one thing is highlighted at a time.

#pragma once

#include "CoreMinimal.h"
#include "UI/LEUIStyle.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/SLeafWidget.h"

class SEditableText;

/** Plays through the game instance of the first game world (Move, Accept, Back, Start, Alert). */
LASTEXIT_API void LEPlayInterfaceSound(FName Name, float Volume = 1.f);

/** Everything that can be focused. */
class LASTEXIT_API SLEFocusable : public SLeafWidget
{
public:
	virtual bool SupportsKeyboardFocus() const override { return IsEnabled(); }
	virtual void OnMouseEnter(const FGeometry& G, const FPointerEvent& E) override;
	virtual FReply OnFocusReceived(const FGeometry& G, const FFocusEvent& E) override;
	virtual const FSlateBrush* GetFocusBrush() const override { return nullptr; }
	virtual TOptional<EMouseCursor::Type> GetCursor() const override { return EMouseCursor::Hand; }

protected:
	bool IsLit() const { return IsEnabled() && HasAnyUserFocus().IsSet(); }
	static bool IsAccept(const FKeyEvent& E);
};

enum class ELEButtonLook : uint8
{
	/** Big line of the menu column. */
	Menu,
	/** Solid button of a panel. */
	Action,
	/** Quiet button with a frame. */
	Quiet,
	/** Line of a list: text left, second text right. */
	Row
};

class LASTEXIT_API SLEButton : public SLEFocusable
{
public:
	SLATE_BEGIN_ARGS(SLEButton) : _Look(ELEButtonLook::Action), _Tint(LEUI::Exit), _Width(0.f), _Height(46.f), _Sound(TEXT("Accept")) {}
		SLATE_ARGUMENT(ELEButtonLook, Look)
		SLATE_ATTRIBUTE(FString, Text)
		/** Small line under a menu entry, or the right side of a row. */
		SLATE_ATTRIBUTE(FString, Note)
		/** Colour of the bar at the left of a row; transparent: none. */
		SLATE_ATTRIBUTE(FLinearColor, Mark)
		SLATE_ATTRIBUTE(bool, Lamp)
		SLATE_ARGUMENT(FLinearColor, Tint)
		SLATE_ARGUMENT(float, Width)
		/** Of a row. */
		SLATE_ARGUMENT(float, Height)
		SLATE_ARGUMENT(FName, Sound)
		SLATE_EVENT(FSimpleDelegate, OnPress)
	SLATE_END_ARGS()

	void Construct(const FArguments& Args);
	void Press();

	virtual FVector2D ComputeDesiredSize(float) const override;
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& G, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override;
	virtual FReply OnMouseButtonDown(const FGeometry& G, const FPointerEvent& E) override;
	virtual FReply OnMouseButtonUp(const FGeometry& G, const FPointerEvent& E) override;
	virtual FReply OnKeyDown(const FGeometry& G, const FKeyEvent& E) override;

private:
	ELEButtonLook Look = ELEButtonLook::Action;
	TAttribute<FString> Text, Note;
	TAttribute<FLinearColor> Mark;
	TAttribute<bool> Lamp;
	FLinearColor Tint;
	float Width = 0.f;
	float Height = 46.f;
	FName Sound;
	FSimpleDelegate OnPress;
};

DECLARE_DELEGATE_OneParam(FLEOnValue, float);

/** One setting: name on the left, value on the right; left and right change it. With Choices a selector, without a slider. */
class LASTEXIT_API SLEValueRow : public SLEFocusable
{
public:
	SLATE_BEGIN_ARGS(SLEValueRow) : _Min(0.f), _Max(1.f), _Step(0.05f), _Percent(false), _Decimals(0) {}
		SLATE_ATTRIBUTE(FString, Text)
		SLATE_ATTRIBUTE(TArray<FString>, Choices)
		SLATE_ATTRIBUTE(float, Value)
		SLATE_ARGUMENT(float, Min)
		SLATE_ARGUMENT(float, Max)
		SLATE_ARGUMENT(float, Step)
		SLATE_ARGUMENT(bool, Percent)
		SLATE_ARGUMENT(int32, Decimals)
		SLATE_EVENT(FLEOnValue, OnValue)
	SLATE_END_ARGS()

	void Construct(const FArguments& Args);

	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(720.0, 52.0); }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& G, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override;
	virtual FReply OnMouseButtonDown(const FGeometry& G, const FPointerEvent& E) override;
	virtual FReply OnMouseMove(const FGeometry& G, const FPointerEvent& E) override;
	virtual FReply OnMouseButtonUp(const FGeometry& G, const FPointerEvent& E) override;
	virtual FReply OnKeyDown(const FGeometry& G, const FKeyEvent& E) override;

private:
	void StepBy(int32 Direction);
	void SetFromMouse(const FGeometry& G, const FPointerEvent& E);
	bool IsChoice() const { return Choices.IsSet(); }

	TAttribute<FString> Text;
	TAttribute<TArray<FString>> Choices;
	TAttribute<float> Value;
	float Min = 0.f, Max = 1.f, Step = 0.05f;
	bool bPercent = false;
	int32 Decimals = 0;
	FLEOnValue OnValue;
};

DECLARE_DELEGATE_OneParam(FLEOnText, const FString&);

/** One line of text input with its name on the left. */
class LASTEXIT_API SLETextRow : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SLETextRow) : _MaxLength(40), _NameOnly(false), _ClearOnCommit(false), _LabelWidth(300.f) {}
		SLATE_ATTRIBUTE(FString, Text)
		SLATE_ARGUMENT(FString, Value)
		SLATE_ARGUMENT(FString, Hint)
		SLATE_ARGUMENT(int32, MaxLength)
		/** Only characters a player or match name may have. */
		SLATE_ARGUMENT(bool, NameOnly)
		SLATE_ARGUMENT(bool, ClearOnCommit)
		SLATE_ARGUMENT(float, LabelWidth)
		/** Every change. */
		SLATE_EVENT(FLEOnText, OnChanged)
		/** Enter. */
		SLATE_EVENT(FLEOnText, OnEnter)
		SLATE_EVENT(FSimpleDelegate, OnEscape)
	SLATE_END_ARGS()

	void Construct(const FArguments& Args);
	void FocusInput();
	FString GetText() const;

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& G, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override;

private:
	TAttribute<FString> Label;
	float LabelWidth = 300.f;
	TSharedPtr<SEditableText> Input;
};

/** Heading in flaking stencil letters. */
class LASTEXIT_API SLETitle : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SLETitle) : _Size(32.f), _Color(LEUI::Bone) {}
		SLATE_ATTRIBUTE(FString, Text)
		SLATE_ARGUMENT(float, Size)
		SLATE_ARGUMENT(FLinearColor, Color)
	SLATE_END_ARGS()

	void Construct(const FArguments& Args) { Text = Args._Text; Size = Args._Size; Color = Args._Color; }
	virtual FVector2D ComputeDesiredSize(float) const override { const FVector2f M = LEUI::Measure(Text.Get(), LEUI::Font(LEUI::EFace::Heavy, Size)); return FVector2D(M.X, M.Y); }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& G, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override
	{
		LEUI::FPainter P(G, Out, Layer);
		P.Opacity = ShouldBeEnabled(bParentEnabled) ? 1.f : 0.32f;
		P.Worn(Text.Get(), 0.f, 0.f, LEUI::Font(LEUI::EFace::Heavy, Size), Color, FLinearColor(0.012f, 0.014f, 0.013f, 0.9f));
		return Layer + 2;
	}

private:
	TAttribute<FString> Text;
	float Size = 32.f;
	FLinearColor Color;
};

/** Text of a panel. */
LASTEXIT_API TSharedRef<SWidget> LEText(TAttribute<FString> Text, LEUI::EFace Face, float Size, const FLinearColor& Color = LEUI::Bone, float WrapAt = 0.f, int32 Spacing = 0);

/** Sheet of soiled metal; the accent is a painted stripe along its top. */
class LASTEXIT_API SLEPanel : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SLEPanel) : _Padding(FMargin(36.f, 28.f)), _Alpha(0.95f), _Accent(FLinearColor::Transparent), _Scrim(0.f), _Noise(0.f) {}
		SLATE_ARGUMENT(FMargin, Padding)
		SLATE_ARGUMENT(float, Alpha)
		SLATE_ARGUMENT(FLinearColor, Accent)
		/** Instead of a sheet: darkens everything behind it, with noise. */
		SLATE_ARGUMENT(float, Scrim)
		SLATE_ARGUMENT(float, Noise)
		SLATE_DEFAULT_SLOT(FArguments, Content)
	SLATE_END_ARGS()

	void Construct(const FArguments& Args);
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& G, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override;

private:
	float Alpha = 0.86f;
	FLinearColor Accent;
	float Scrim = 0.f;
	float Noise = 0.f;
};

/** Shown while a map loads (standalone game only: the editor has no loading screen). */
class LASTEXIT_API SLELoadingScreen : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SLELoadingScreen) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& Args);
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(1920.0, 1080.0); }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& G, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override;

private:
	int32 Tip = 0;
	double Start = 0.0;
};
