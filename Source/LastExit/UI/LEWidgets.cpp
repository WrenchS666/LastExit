#include "UI/LEWidgets.h"

#include "Core/LEGameInstance.h"
#include "Core/LEUserSettings.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/PlatformTime.h"
#include "Input/Events.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SEditableText.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

using namespace LEUI;

void LEPlayInterfaceSound(FName Name, float Volume)
{
	if (GEngine && GEngine->GameViewport)
	{
		if (ULEGameInstance* GI = Cast<ULEGameInstance>(GEngine->GameViewport->GetGameInstance()))
		{
			GI->PlayInterfaceSound(Name, Volume);
		}
	}
}

// ------------------------------------------------------------------------------------------------ focus

void SLEFocusable::OnMouseEnter(const FGeometry& G, const FPointerEvent& E)
{
	SLeafWidget::OnMouseEnter(G, E);
	if (IsEnabled())
	{
		FSlateApplication::Get().SetUserFocus(E.GetUserIndex(), AsShared(), EFocusCause::Mouse);
	}
}

FReply SLEFocusable::OnFocusReceived(const FGeometry& G, const FFocusEvent& E)
{
	if (E.GetCause() == EFocusCause::Mouse || E.GetCause() == EFocusCause::Navigation)
	{
		LEPlayInterfaceSound(TEXT("Move"), 0.35f);
	}
	return FReply::Handled();
}

bool SLEFocusable::IsAccept(const FKeyEvent& E)
{
	return E.GetKey() == EKeys::Enter || E.GetKey() == EKeys::SpaceBar || E.GetKey() == EKeys::Gamepad_FaceButton_Bottom;
}

// ------------------------------------------------------------------------------------------------ button

void SLEButton::Construct(const FArguments& Args)
{
	Look = Args._Look;
	Text = Args._Text;
	Note = Args._Note;
	Mark = Args._Mark;
	Lamp = Args._Lamp;
	Tint = Args._Tint;
	Width = Args._Width;
	Height = Args._Height;
	Sound = Args._Sound;
	OnPress = Args._OnPress;
	ForceVolatile(true);
}

FVector2D SLEButton::ComputeDesiredSize(float) const
{
	switch (Look)
	{
	case ELEButtonLook::Menu: return FVector2D(Width > 0.f ? Width : 430.f, 64.0);
	case ELEButtonLook::Row: return FVector2D(Width > 0.f ? Width : 300.f, Height);
	default: return FVector2D(FMath::Max(Width, Measure(Text.Get(), Font(EFace::Bold, 23.f, 20)).X + 56.f), 54.0);
	}
}

int32 SLEButton::OnPaint(const FPaintArgs& Args, const FGeometry& G, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const
{
	const bool bLit = IsLit();
	const float W = G.GetLocalSize().X, H = G.GetLocalSize().Y;
	FPainter Under(G, Out, Layer), On(G, Out, Layer + 1);
	const float Fade = ShouldBeEnabled(bParentEnabled) ? 1.f : 0.32f;
	Under.Opacity = On.Opacity = Fade;
	const FString Label = Text.Get(), Side = Note.Get();

	if (Look == ELEButtonLook::Menu)
	{
		const FSlateFontInfo F = Font(EFace::Bold, 34.f, 10);
		if (bLit)
		{
			const float Light = Tint == Exit ? SignLight() : 1.f;
			Under.Halo(0.f, 0.f, W, H, A(Tint, 0.40f * Light));
			Under.Slab(0.f, 0.f, W, H, FLinearColor(Tint.R * Light, Tint.G * Light, Tint.B * Light));
			On.Arrow(W - 34.f, H * 0.5f, 10.f, Ink);
		}
		else if (Mark.IsSet() && Mark.Get().A > 0.f)
		{
			Under.Slab(0.f, 0.f, 6.f, H, Mark.Get()); // its panel is open
		}
		const FVector2f Size = Measure(Label, F);
		On.Text(Label, bLit ? 28.f : 20.f, (H - Size.Y) * 0.5f, F, bLit ? Ink : Bone, 0.f, !bLit);
		if (!Side.IsEmpty())
		{
			const FSlateFontInfo N = Font(EFace::Mono, 13.f);
			On.Text(Side, W - 58.f, (H - Measure(Side, N).Y) * 0.5f, N, bLit ? Ink : Dim, 1.f, !bLit);
		}
	}
	else if (Look == ELEButtonLook::Row)
	{
		if (bLit)
		{
			Under.Slab(0.f, 0.f, W, H, Bone);
		}
		else
		{
			Under.Box(0.f, 0.f, W, H, A(Bone, 0.07f));
		}
		const FLinearColor MarkColor = Mark.IsSet() ? Mark.Get() : FLinearColor::Transparent;
		float X = 16.f;
		if (MarkColor.A > 0.f)
		{
			On.Box(0.f, 0.f, 5.f, H, MarkColor);
		}
		if (Lamp.IsSet())
		{
			if (Lamp.Get())
			{
				On.Dot(X + 6.f, H * 0.5f, 6.f, Exit);
			}
			else
			{
				On.Ring(X + 6.f, H * 0.5f, 5.f, Dim);
			}
			X += 26.f;
		}
		const FSlateFontInfo F = Font(EFace::Semi, 18.f, 10), N = Font(EFace::Mono, 13.f);
		On.Text(Label, X, (H - Measure(Label, F).Y) * 0.5f, F, bLit ? Ink : Bone);
		On.Text(Side, W - 14.f, (H - Measure(Side, N).Y) * 0.5f, N, bLit ? Ink : Dim, 1.f);
	}
	else
	{
		const FSlateFontInfo F = Font(EFace::Bold, 23.f, 20);
		const float TY = (H - Measure(Label, F).Y) * 0.5f;
		if (Look == ELEButtonLook::Action)
		{
			if (bLit)
			{
				Under.Halo(0.f, 0.f, W, H, A(Bone, 0.22f));
			}
			Under.Slab(0.f, 0.f, W, H, bLit ? Bone : Tint);
			On.Text(Label, W * 0.5f, TY, F, Ink, 0.5f);
		}
		else
		{
			if (bLit)
			{
				Under.Slab(0.f, 0.f, W, H, Bone);
			}
			else
			{
				Under.Box(0.f, 0.f, W, H, A(Ink, 0.6f));
				On.Frame(0.f, 0.f, W, H, A(Bone, 0.30f), 1.5f);
			}
			On.Text(Label, W * 0.5f, TY, F, bLit ? Ink : Bone, 0.5f);
		}
	}
	return Layer + 3;
}

void SLEButton::Press()
{
	if (IsEnabled())
	{
		LEPlayInterfaceSound(Sound, 0.8f);
		OnPress.ExecuteIfBound();
	}
}

FReply SLEButton::OnMouseButtonDown(const FGeometry& G, const FPointerEvent& E)
{
	return E.GetEffectingButton() == EKeys::LeftMouseButton ? FReply::Handled().CaptureMouse(AsShared()) : FReply::Unhandled();
}

FReply SLEButton::OnMouseButtonUp(const FGeometry& G, const FPointerEvent& E)
{
	if (E.GetEffectingButton() != EKeys::LeftMouseButton || !HasMouseCapture())
	{
		return FReply::Unhandled();
	}
	if (G.IsUnderLocation(E.GetScreenSpacePosition()))
	{
		const TSharedRef<SWidget> Keep = AsShared(); // the press may rebuild the page
		Press();
	}
	return FReply::Handled().ReleaseMouseCapture();
}

FReply SLEButton::OnKeyDown(const FGeometry& G, const FKeyEvent& E)
{
	if (IsAccept(E))
	{
		if (!E.IsRepeat())
		{
			const TSharedRef<SWidget> Keep = AsShared();
			Press();
		}
		return FReply::Handled();
	}
	return SLEFocusable::OnKeyDown(G, E);
}

// ------------------------------------------------------------------------------------------------ value row

namespace LEValueRow
{
	constexpr float Right = 330.f; // width of the value side
}

void SLEValueRow::Construct(const FArguments& Args)
{
	Text = Args._Text;
	Choices = Args._Choices;
	Value = Args._Value;
	Min = Args._Min;
	Max = Args._Max;
	Step = Args._Step;
	bPercent = Args._Percent;
	Decimals = Args._Decimals;
	OnValue = Args._OnValue;
	ForceVolatile(true);
}

int32 SLEValueRow::OnPaint(const FPaintArgs& Args, const FGeometry& G, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const
{
	const bool bLit = IsLit();
	const float W = G.GetLocalSize().X, H = G.GetLocalSize().Y, X0 = W - LEValueRow::Right;
	FPainter Under(G, Out, Layer), On(G, Out, Layer + 1);
	Under.Opacity = On.Opacity = ShouldBeEnabled(bParentEnabled) ? 1.f : 0.32f;
	const FLinearColor Fore = bLit ? Ink : Bone;
	if (bLit)
	{
		Under.Slab(0.f, 0.f, W, H, Bone);
	}
	else
	{
		Under.Box(0.f, H - 1.f, W, 1.f, A(Bone, 0.10f));
	}
	const FSlateFontInfo F = Font(EFace::Semi, 19.f, 10), M = Font(EFace::MonoBold, 15.f);
	const FString Label = Text.Get();
	On.Text(Label, 14.f, (H - Measure(Label, F).Y) * 0.5f, F, Fore);
	const float V = Value.Get();
	if (IsChoice())
	{
		const TArray<FString> List = Choices.Get();
		const int32 Index = FMath::RoundToInt(V);
		const FString Name = List.IsValidIndex(Index) ? List[Index] : FString(TEXT("-"));
		On.Text(Name, X0 + LEValueRow::Right * 0.5f, (H - Measure(Name, M).Y) * 0.5f, M, Fore, 0.5f);
		On.Arrow(X0 + 18.f, H * 0.5f, 7.f, bLit ? Ink : Dim, true);
		On.Arrow(W - 18.f, H * 0.5f, 7.f, bLit ? Ink : Dim);
	}
	else
	{
		const float Track = LEValueRow::Right - 100.f, Part = Max > Min ? FMath::Clamp((V - Min) / (Max - Min), 0.f, 1.f) : 0.f;
		On.Box(X0 + 10.f, H * 0.5f - 2.f, Track, 4.f, A(Fore, 0.25f));
		On.Box(X0 + 10.f, H * 0.5f - 2.f, Track * Part, 4.f, bLit ? Ink : Exit);
		On.Box(X0 + 10.f + Track * Part - 3.f, H * 0.5f - 10.f, 6.f, 20.f, Fore);
		const FString Number = bPercent ? FString::Printf(TEXT("%d%%"), FMath::RoundToInt(V * 100.f)) : Decimals >= 2 ? FString::Printf(TEXT("%.2f"), V) : FString::Printf(TEXT("%.0f"), V);
		On.Text(Number, W - 12.f, (H - Measure(Number, M).Y) * 0.5f, M, Fore, 1.f);
	}
	return Layer + 2;
}

void SLEValueRow::StepBy(int32 Direction)
{
	if (!IsEnabled())
	{
		return;
	}
	if (IsChoice())
	{
		const int32 Num = Choices.Get().Num();
		if (Num > 0)
		{
			OnValue.ExecuteIfBound(static_cast<float>((FMath::RoundToInt(Value.Get()) + Direction + Num) % Num));
		}
	}
	else
	{
		OnValue.ExecuteIfBound(FMath::Clamp(FMath::GridSnap(Value.Get() + Direction * Step, Step), Min, Max));
	}
	LEPlayInterfaceSound(TEXT("Move"), 0.6f);
}

void SLEValueRow::SetFromMouse(const FGeometry& G, const FPointerEvent& E)
{
	const float X0 = G.GetLocalSize().X - LEValueRow::Right + 10.f, Track = LEValueRow::Right - 100.f;
	const float X = G.AbsoluteToLocal(E.GetScreenSpacePosition()).X;
	OnValue.ExecuteIfBound(FMath::Clamp(FMath::GridSnap(Min + (Max - Min) * FMath::Clamp((X - X0) / Track, 0.f, 1.f), Step), Min, Max));
}

FReply SLEValueRow::OnMouseButtonDown(const FGeometry& G, const FPointerEvent& E)
{
	if (E.GetEffectingButton() != EKeys::LeftMouseButton)
	{
		return FReply::Unhandled();
	}
	const float X = G.AbsoluteToLocal(E.GetScreenSpacePosition()).X, X0 = G.GetLocalSize().X - LEValueRow::Right;
	if (IsChoice())
	{
		StepBy(X >= X0 && X < X0 + LEValueRow::Right * 0.5f ? -1 : 1);
		return FReply::Handled();
	}
	if (X >= X0)
	{
		SetFromMouse(G, E);
		return FReply::Handled().CaptureMouse(AsShared());
	}
	return FReply::Handled();
}

FReply SLEValueRow::OnMouseMove(const FGeometry& G, const FPointerEvent& E)
{
	if (HasMouseCapture())
	{
		SetFromMouse(G, E);
		return FReply::Handled();
	}
	return FReply::Unhandled();
}

FReply SLEValueRow::OnMouseButtonUp(const FGeometry& G, const FPointerEvent& E)
{
	return HasMouseCapture() ? FReply::Handled().ReleaseMouseCapture() : FReply::Unhandled();
}

FReply SLEValueRow::OnKeyDown(const FGeometry& G, const FKeyEvent& E)
{
	const EUINavigation Direction = FSlateApplication::Get().GetNavigationDirectionFromKey(E);
	if (Direction == EUINavigation::Left || Direction == EUINavigation::Right)
	{
		StepBy(Direction == EUINavigation::Left ? -1 : 1);
		return FReply::Handled();
	}
	if (IsAccept(E))
	{
		if (IsChoice())
		{
			StepBy(1);
		}
		return FReply::Handled();
	}
	return SLEFocusable::OnKeyDown(G, E);
}

// ------------------------------------------------------------------------------------------------ text row

void SLETextRow::Construct(const FArguments& Args)
{
	Label = Args._Text;
	LabelWidth = Args._LabelWidth;
	const int32 MaxLength = Args._MaxLength;
	const bool bNameOnly = Args._NameOnly, bClear = Args._ClearOnCommit;
	const FLEOnText Changed = Args._OnChanged, Enter = Args._OnEnter;
	const FSimpleDelegate Escape = Args._OnEscape;
	TWeakPtr<SLETextRow> Weak = SharedThis(this);
	ChildSlot.Padding(FMargin(LabelWidth + 14.f, 0.f, 14.f, 0.f)).VAlign(VAlign_Fill)
	[
		SNew(SBox).HeightOverride(48.f).VAlign(VAlign_Center)
		[
			SAssignNew(Input, SEditableText)
			.Text(FText::FromString(Args._Value))
			.HintText(FText::FromString(Args._Hint))
			.Font(Font(EFace::Mono, 15.f))
			.ColorAndOpacity(FSlateColor(Bone))
			.SelectAllTextWhenFocused(!bClear)
			.ClearKeyboardFocusOnCommit(false)
			.AllowContextMenu(false)
			.OnIsTypedCharValid_Lambda([Weak, bNameOnly, MaxLength](const TCHAR C)
			{
				const TSharedPtr<SLETextRow> Self = Weak.Pin();
				if (C < 32 || C == 127)
				{
					return true; // backspace and friends
				}
				if (!Self || (Self->GetText().Len() >= MaxLength && !Self->Input->AnyTextSelected()))
				{
					return false;
				}
				return !bNameOnly || FChar::IsAlnum(C) || C == TEXT('-') || C == TEXT('_');
			})
			.OnTextChanged_Lambda([Changed](const FText& New) { Changed.ExecuteIfBound(New.ToString()); })
			.OnTextCommitted_Lambda([Weak, Enter, bClear](const FText& New, ETextCommit::Type Type)
			{
				if (Type == ETextCommit::OnEnter)
				{
					const FString Value = New.ToString();
					if (const TSharedPtr<SLETextRow> Self = Weak.Pin(); Self && bClear)
					{
						Self->Input->SetText(FText::GetEmpty());
					}
					Enter.ExecuteIfBound(Value);
				}
			})
			.OnKeyDownHandler_Lambda([Escape](const FGeometry&, const FKeyEvent& E)
			{
				if (E.GetKey() == EKeys::Escape && Escape.IsBound())
				{
					Escape.Execute();
					return FReply::Handled();
				}
				return FReply::Unhandled();
			})
		]
	];
	ForceVolatile(true);
}

void SLETextRow::FocusInput()
{
	FSlateApplication::Get().SetAllUserFocus(Input, EFocusCause::SetDirectly);
}

FString SLETextRow::GetText() const
{
	return Input ? Input->GetText().ToString() : FString();
}

int32 SLETextRow::OnPaint(const FPaintArgs& Args, const FGeometry& G, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const
{
	const float W = G.GetLocalSize().X, H = G.GetLocalSize().Y;
	const bool bFocus = Input && Input->HasAnyUserFocus().IsSet();
	FPainter P(G, Out, Layer);
	const FSlateFontInfo F = Font(EFace::Semi, 19.f, 10);
	const FString Name = Label.Get();
	P.Text(Name, 14.f, (H - Measure(Name, F).Y) * 0.5f, F, Bone);
	P.Box(LabelWidth, 4.f, W - LabelWidth, H - 8.f, A(Bone, bFocus ? 0.14f : 0.07f));
	P.Box(LabelWidth, H - 6.f, W - LabelWidth, 2.f, bFocus ? Exit : A(Bone, 0.30f));
	return SCompoundWidget::OnPaint(Args, G, Cull, Out, Layer + 1, Style, bParentEnabled);
}

// ------------------------------------------------------------------------------------------------ text and panel

TSharedRef<SWidget> LEText(TAttribute<FString> Text, EFace Face, float Size, const FLinearColor& Color, float WrapAt, int32 Spacing)
{
	return SNew(STextBlock)
		.Text_Lambda([Text]() { return FText::FromString(Text.Get()); })
		.Font(Font(Face, Size, Spacing))
		.ColorAndOpacity(FSlateColor(Color))
		.WrapTextAt(WrapAt);
}

void SLEPanel::Construct(const FArguments& Args)
{
	Alpha = Args._Alpha;
	Accent = Args._Accent;
	Scrim = Args._Scrim;
	Noise = Args._Noise;
	ForceVolatile(Noise > 0.f);
	ChildSlot.Padding(Args._Padding)[Args._Content.Widget];
}

int32 SLEPanel::OnPaint(const FPaintArgs& Args, const FGeometry& G, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const
{
	const float W = G.GetLocalSize().X, H = G.GetLocalSize().Y;
	FPainter P(G, Out, Layer);
	if (Scrim > 0.f)
	{
		P.Box(0.f, 0.f, W, H, A(Ink, Scrim));
		FPainter(G, Out, Layer + 1).Static(W, H, Noise);
	}
	else
	{
		P.Sheet(0.f, 0.f, W, H, Alpha);
	}
	if (Accent.A > 0.f)
	{
		FPainter(G, Out, Layer + 2).Slab(0.f, 0.f, W, 7.f, Accent);
	}
	return SCompoundWidget::OnPaint(Args, G, Cull, Out, Layer + 3, Style, bParentEnabled);
}

// ------------------------------------------------------------------------------------------------ loading screen

void SLELoadingScreen::Construct(const FArguments& Args)
{
	Tip = FMath::Rand();
	Start = FPlatformTime::Seconds();
	ForceVolatile(true);
	// The movie thread draws this while the game thread is busy: load the fonts now.
	Measure(TEXT("A"), Font(EFace::Heavy, 60.f));
	Measure(TEXT("A"), Font(EFace::Mono, 13.f));
	for (const TCHAR* Name : { TEXT("Panel"), TEXT("Slab"), TEXT("Glow") })
	{
		Texture(Name);
	}
	Texture(TEXT("Static"), 512.f, 512.f);
	const float Tile = Measure(TEXT("LAST"), Font(EFace::Heavy, 92.f)).Y * 5.f;
	Texture(TEXT("Wear"), Tile, Tile * 0.5f);
}

int32 SLELoadingScreen::OnPaint(const FPaintArgs& Args, const FGeometry& G, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const
{
	static const TCHAR* Tips[] = {
		TEXT("The pistol only knocks them down. Buy time, then move."),
		TEXT("Gunshots and generators bring every zombie in earshot."),
		TEXT("Run and crouch to slide. A slope keeps you going."),
		TEXT("The whole squad has to stand on the roof when the helicopter lands."),
		TEXT("The hook holds on roof edges. Look up before you run."),
	};
	const float W = G.GetLocalSize().X, H = G.GetLocalSize().Y;
	const float Time = static_cast<float>(FPlatformTime::Seconds() - Start);
	FPainter P(G, Out, Layer), On(G, Out, Layer + 1);
	P.Box(0.f, 0.f, W, H, Ink);
		P.Layer++;
	P.Image(Texture(TEXT("Panel")), -20.f, -20.f, W + 40.f, H + 40.f, FLinearColor(0.030f, 0.036f, 0.034f, 0.7f));
	P.Layer++;
	P.Static(W, H, 0.22f);
	On.Layer += 2;
	On.Logo(110.f, H * 0.5f - 150.f, 92.f);
	On.Layer += 4;
	if (FMath::Fmod(Time, 1.2f) < 0.7f)
	{
		On.Dot(118.f, H - 188.f, 7.f, Red);
	}
	On.Text(FString(TEXT("LOOKING FOR A SIGNAL")), 138.f, H - 199.f, Font(EFace::MonoBold, 13.f), Bone);
	On.Text(Tips[Tip % UE_ARRAY_COUNT(Tips)], 110.f, H - 158.f, Font(EFace::Semi, 22.f), Dim);
	const float Bar = 620.f;
	On.Box(110.f, H - 108.f, Bar, 3.f, A(Bone, 0.18f));
	const float Head = FMath::Fmod(Time * 0.55f, 1.3f) - 0.3f;
	On.Box(110.f + Bar * FMath::Max(0.f, Head), H - 108.f, Bar * (FMath::Min(1.f, Head + 0.3f) - FMath::Max(0.f, Head)), 3.f, Exit);
	return Layer + 10;
}
