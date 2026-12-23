#include "UI/LEUIStyle.h"

#include "Brushes/SlateColorBrush.h"
#include "Engine/Texture2D.h"
#include "Fonts/CompositeFont.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/PlatformTime.h"
#include "Misc/Paths.h"
#include "Rendering/SlateRenderer.h"

namespace LEUI
{

FLinearColor Team(uint8 TeamId)
{
	static const FLinearColor Colors[] = {
		FLinearColor(0.584f, 0.082f, 0.055f), FLinearColor(0.107f, 0.258f, 0.527f), FLinearColor(0.178f, 0.386f, 0.120f), FLinearColor(0.612f, 0.386f, 0.054f) };
	return TeamId < UE_ARRAY_COUNT(Colors) ? Colors[TeamId] : Bone;
}

FString TeamName(uint8 TeamId)
{
	static const TCHAR* Names[] = { TEXT("RED"), TEXT("BLUE"), TEXT("GREEN"), TEXT("YELLOW") };
	return TeamId < UE_ARRAY_COUNT(Names) ? FString(Names[TeamId]) : FString(TEXT("-"));
}

FSlateFontInfo Font(EFace Face, float Size, int32 LetterSpacing)
{
	static TMap<EFace, TSharedPtr<const FCompositeFont>> Fonts;
	TSharedPtr<const FCompositeFont>& Found = Fonts.FindOrAdd(Face);
	if (!Found)
	{
		static const TCHAR* Files[] = { TEXT("BigShouldersStencil-ExtraBold"), TEXT("BigShouldersStencil-Bold"), TEXT("BarlowCondensed-SemiBold"), TEXT("ShareTechMono-Regular"), TEXT("ShareTechMono-Regular") };
		const FString Path = FPaths::ProjectContentDir() / TEXT("LastExit/UI/Fonts") / (FString(Files[static_cast<int32>(Face)]) + TEXT(".ttf"));
		Found = MakeShared<FStandaloneCompositeFont>(FName(TEXT("Regular")), Path, EFontHinting::Default, EFontLoadingPolicy::LazyLoad);
	}
	FSlateFontInfo Info(Found, Size, FName(TEXT("Regular")));
	Info.LetterSpacing = LetterSpacing;
	return Info;
}

float SignLight()
{
	// A tube near its end: every few seconds it drops out two or three times within a quarter of a second.
	const double Now = FPlatformTime::Seconds();
	const double Phase = FMath::Fmod(Now, 7.3);
	const float Hum = 0.96f + 0.04f * static_cast<float>(FMath::Sin(Now * 41.0));
	const bool bOut = (Phase > 5.10 && Phase < 5.16) || (Phase > 5.22 && Phase < 5.25) || (Phase > 5.34 && Phase < 5.44) || (Phase > 1.90 && Phase < 1.93);
	return bOut ? 0.38f : Hum;
}

FString Clock(float Seconds)
{
	const int32 S = FMath::Max(0, FMath::CeilToInt(Seconds));
	return FString::Printf(TEXT("%d:%02d"), S / 60, S % 60);
}

const FSlateBrush* White()
{
	static const FSlateColorBrush Brush(FLinearColor::White);
	return &Brush;
}

const FSlateBrush* Texture(const TCHAR* Name, float TileW, float TileH)
{
	static TMap<FString, FSlateBrush*> Brushes; // live as long as the program
	const FString Key = FString::Printf(TEXT("%s|%.2f"), Name, TileW);
	if (FSlateBrush** Found = Brushes.Find(Key))
	{
		return *Found;
	}
	UTexture2D* Picture = LoadObject<UTexture2D>(nullptr, *FString::Printf(TEXT("/Game/LastExit/UI/Textures/T_UI_%s.T_UI_%s"), Name, Name));
	FSlateBrush* Brush = new FSlateBrush();
	Brush->DrawAs = ESlateBrushDrawType::Image;
	if (Picture)
	{
		Picture->AddToRoot();
		Brush->SetResourceObject(Picture);
		Brush->ImageSize = TileW > 0.f ? FVector2D(TileW, TileH) : FVector2D(Picture->GetSizeX(), Picture->GetSizeY());
		Brush->Tiling = TileW > 0.f ? ESlateBrushTileType::Both : ESlateBrushTileType::NoTile;
	}
	else
	{
		Brush->DrawAs = ESlateBrushDrawType::NoDrawType;
	}
	Brushes.Add(Key, Brush);
	return Brush;
}

FVector2f Measure(const FString& Text, const FSlateFontInfo& Font)
{
	const auto Size = FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(FStringView(Text), Font);
	return FVector2f(static_cast<float>(Size.X), static_cast<float>(Size.Y));
}

void FPainter::Box(float X, float Y, float W, float H, const FLinearColor& C) const
{
	if (W > 0.f && H > 0.f)
	{
		FSlateDrawElement::MakeBox(Out, Layer, G.ToPaintGeometry(FVector2f(W, H), FSlateLayoutTransform(FVector2f(X, Y))), White(), ESlateDrawEffect::None, A(C, Opacity));
	}
}

void FPainter::Image(const FSlateBrush* Brush, float X, float Y, float W, float H, const FLinearColor& C) const
{
	if (W > 0.f && H > 0.f && Brush->DrawAs != ESlateBrushDrawType::NoDrawType)
	{
		FSlateDrawElement::MakeBox(Out, Layer, G.ToPaintGeometry(FVector2f(W, H), FSlateLayoutTransform(FVector2f(X, Y))), Brush, ESlateDrawEffect::None, A(C, Opacity));
	}
}

void FPainter::Sheet(float X, float Y, float W, float H, float Alpha) const
{
	Box(X + 3.f, Y + 3.f, W - 6.f, H - 6.f, A(Ink, Alpha * 0.9f));
	FPainter On = *this;
	On.Layer++;
	On.Image(Texture(TEXT("Panel")), X, Y, W, H, FLinearColor(0.055f, 0.066f, 0.062f, 0.80f * Alpha));
}

void FPainter::Halo(float X, float Y, float W, float H, const FLinearColor& C) const
{
	const float R = FMath::Max(H * 1.5f, 60.f);
	Image(Texture(TEXT("Glow")), X - R, Y - R, W + 2.f * R, H + 2.f * R, C);
}

float FPainter::Worn(const FString& S, float X, float Y, const FSlateFontInfo& F, const FLinearColor& C, const FLinearColor& Under, float Align) const
{
	const FVector2f Size = Measure(S, F);
	Text(S, X, Y, F, C, Align);
	FPainter On = *this;
	On.Layer++;
	const float Tile = Size.Y * 5.f; // flakes in proportion to the letters
	On.Image(Texture(TEXT("Wear"), Tile, Tile * 0.5f), X - Size.X * Align, Y, Size.X, Size.Y, Under);
	return Size.X;
}

void FPainter::Static(float W, float H, float Amount) const
{
	if (Amount <= 0.01f)
	{
		return;
	}
	Image(Texture(TEXT("Static"), 512.f, 512.f), -FMath::FRand() * 512.f, -FMath::FRand() * 512.f, W + 512.f, H + 512.f, A(Bone, 0.42f * Amount));
	for (int32 I = 0; I < 5; ++I) // torn lines
	{
		Box(0.f, FMath::FRand() * H, W, 2.f + FMath::FRand() * FMath::FRand() * 46.f, A(Bone, 0.10f * Amount * FMath::FRand()));
	}
}

void FPainter::ScanLines(float W, float H, float Amount) const
{
	const float Pixel = 1.f / FMath::Max(0.1f, G.GetAccumulatedLayoutTransform().GetScale());
	for (float Y = 0.f; Y < H; Y += 4.f * Pixel)
	{
		Box(0.f, Y, W, Pixel, FLinearColor(0.f, 0.f, 0.f, Amount));
	}
}

void FPainter::Frame(float X, float Y, float W, float H, const FLinearColor& C, float Thick) const
{
	Box(X, Y, W, Thick, C);
	Box(X, Y + H - Thick, W, Thick, C);
	Box(X, Y + Thick, Thick, H - 2.f * Thick, C);
	Box(X + W - Thick, Y + Thick, Thick, H - 2.f * Thick, C);
}

void FPainter::Line(TArray<FVector2f> Points, const FLinearColor& C, float Thick) const
{
	FSlateDrawElement::MakeLines(Out, Layer, G.ToPaintGeometry(), MoveTemp(Points), ESlateDrawEffect::None, A(C, Opacity), true, Thick);
}

void FPainter::Gradient(float X, float Y, float W, float H, const FLinearColor& From, const FLinearColor& To, bool bSideways) const
{
	TArray<FSlateGradientStop> Stops;
	Stops.Emplace(FVector2f(0.f, 0.f), A(From, Opacity));
	Stops.Emplace(FVector2f(W, H), A(To, Opacity));
	FSlateDrawElement::MakeGradient(Out, Layer, G.ToPaintGeometry(FVector2f(W, H), FSlateLayoutTransform(FVector2f(X, Y))), MoveTemp(Stops), bSideways ? Orient_Vertical : Orient_Horizontal);
}

float FPainter::Text(const FString& S, float X, float Y, const FSlateFontInfo& F, const FLinearColor& C, float Align, bool bShadow) const
{
	if (S.IsEmpty())
	{
		return 0.f;
	}
	const FVector2f Size = Measure(S, F);
	const float Left = X - Size.X * Align;
	if (bShadow)
	{
		FSlateDrawElement::MakeText(Out, Layer, G.ToPaintGeometry(Size, FSlateLayoutTransform(FVector2f(Left + 1.5f, Y + 1.5f))), S, F, ESlateDrawEffect::None, FLinearColor(0.f, 0.f, 0.f, 0.75f * C.A * Opacity));
	}
	FSlateDrawElement::MakeText(Out, bShadow ? Layer + 1 : Layer, G.ToPaintGeometry(Size, FSlateLayoutTransform(FVector2f(Left, Y))), S, F, ESlateDrawEffect::None, A(C, Opacity));
	return Size.X;
}

void FPainter::Ring(float X, float Y, float Radius, const FLinearColor& C, float Thick, float Part) const
{
	const int32 Steps = FMath::Max(2, FMath::CeilToInt(28.f * Part));
	TArray<FVector2f> Points;
	for (int32 I = 0; I <= Steps; ++I)
	{
		const float Angle = -UE_HALF_PI + UE_TWO_PI * Part * I / Steps;
		Points.Emplace(X + Radius * FMath::Cos(Angle), Y + Radius * FMath::Sin(Angle));
	}
	Line(MoveTemp(Points), C, Thick);
}

void FPainter::Dot(float X, float Y, float Radius, const FLinearColor& C) const
{
	Ring(X, Y, Radius * 0.5f, C, Radius);
}

void FPainter::Diamond(float X, float Y, float Radius, const FLinearColor& C) const
{
	Line({ FVector2f(X, Y - Radius), FVector2f(X + Radius, Y), FVector2f(X, Y + Radius), FVector2f(X - Radius, Y), FVector2f(X, Y - Radius) }, C, 2.f);
	Box(X - Radius * 0.3f, Y - Radius * 0.3f, Radius * 0.6f, Radius * 0.6f, C);
}

void FPainter::Arrow(float X, float Y, float Size, const FLinearColor& C, bool bLeft) const
{
	const float S = bLeft ? -Size : Size;
	Line({ FVector2f(X - S * 0.35f, Y - Size), FVector2f(X + S * 0.65f, Y), FVector2f(X - S * 0.35f, Y + Size) }, C, 2.5f);
}

void FPainter::Brackets(float X, float Y, float W, float H, float Arm, const FLinearColor& C, float Thick) const
{
	for (int32 I = 0; I < 4; ++I)
	{
		const bool bRight = (I & 1) != 0, bLow = (I & 2) != 0;
		Box(bRight ? X + W - Arm : X, bLow ? Y + H - Thick : Y, Arm, Thick, C);
		Box(bRight ? X + W - Thick : X, bLow ? Y + H - Arm : Y, Thick, Arm, C);
	}
}

void FPainter::Logo(float X, float Y, float Size) const
{
	const FSlateFontInfo F = Font(EFace::Heavy, Size, 0);
	const FVector2f Last = Measure(TEXT("LAST"), F), Exit2 = Measure(TEXT("EXIT"), F);
	const float Cap = Last.Y * 0.665f, Top = Last.Y * 0.165f; // the letters inside their line
	Worn(TEXT("LAST"), X, Y - Top, F, Bone, Ink);

	// The sign: housing, lit pane, lettering, arrow.
	const float Light = SignLight(), Pad = Size * 0.20f, SignY = Y + Cap + Size * 0.30f, SignH = Cap + Pad * 2.f, SignW = Exit2.X + Pad * 2.f + Size * 1.02f;
	Halo(X, SignY, SignW, SignH, A(Exit, 0.55f * Light));
	FPainter On(G, Out, Layer + 1);
	On.Opacity = Opacity;
	On.Box(X - 5.f, SignY - 5.f, SignW + 10.f, SignH + 10.f, Ink);
	On.Layer++;
	On.Slab(X, SignY, SignW, SignH, FLinearColor(Exit.R * Light, Exit.G * Light * 1.12f, Exit.B * Light));
	On.Layer++;
	On.Text(TEXT("EXIT"), X + Pad, SignY + Pad - Top, F, Ink);
	const float S = Size * 0.50f, AX = X + Pad * 1.9f + Exit2.X + Size * 0.12f, AY = SignY + SignH * 0.5f;
	const float Head = S * 0.62f, Half = S * 0.58f, Shaft = S * 0.15f;
	On.Box(AX, AY - Shaft, S * 1.12f - Head + 1.f, Shaft * 2.f, Ink);
	for (float D = 0.f; D < Head; D += 0.5f) // the head as thin columns: a clean point at every size
	{
		const float Tall = Half * (1.f - D / Head);
		On.Box(AX + S * 1.12f - Head + D, AY - Tall, 0.75f, Tall * 2.f, Ink);
	}
}

}
