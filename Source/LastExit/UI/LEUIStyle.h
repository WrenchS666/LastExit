// LAST EXIT - look of the interface: colours, type, textures and drawing helpers.
// The theme: a recording from a dead town. Wet camera glass, soiled sheet metal, stencilled lettering that flakes, and one
// thing that still has power: the exit sign. Its light marks what moves you forward.

#pragma once

#include "CoreMinimal.h"
#include "Fonts/SlateFontInfo.h"
#include "Layout/Geometry.h"
#include "Rendering/DrawElements.h"
#include "Styling/SlateBrush.h"

namespace LEUI
{
	// Linear colours.
	inline const FLinearColor Ink(0.0052f, 0.0066f, 0.0060f);
	inline const FLinearColor Bone(0.552f, 0.527f, 0.413f);
	inline const FLinearColor Dim(0.262f, 0.270f, 0.216f);
	inline const FLinearColor Exit(0.022f, 0.310f, 0.102f);
	/** The same green for small text. */
	inline const FLinearColor Lit(0.060f, 0.520f, 0.190f);
	inline const FLinearColor Amber(0.800f, 0.350f, 0.045f);
	inline const FLinearColor Red(0.560f, 0.040f, 0.022f);

	inline FLinearColor A(const FLinearColor& C, float Alpha) { return FLinearColor(C.R, C.G, C.B, C.A * Alpha); }
	LASTEXIT_API FLinearColor Team(uint8 TeamId);
	LASTEXIT_API FString TeamName(uint8 TeamId);

	enum class EFace : uint8 { Heavy, Bold, Semi, Mono, MonoBold };
	/** Heavy, Bold: Big Shoulders Stencil (signs, orders). Semi: Barlow Condensed (reading). Mono: Share Tech Mono (camera). */
	LASTEXIT_API FSlateFontInfo Font(EFace Face, float Size, int32 LetterSpacing = 0);

	/** Brightness of the exit sign now: steady, with a stutter every few seconds. */
	LASTEXIT_API float SignLight();
	LASTEXIT_API FString Clock(float Seconds);

	LASTEXIT_API const FSlateBrush* White();
	/** /Game/LastExit/UI/Textures/T_UI_<Name>; TileW > 0: repeated at that size. */
	LASTEXIT_API const FSlateBrush* Texture(const TCHAR* Name, float TileW = 0.f, float TileH = 0.f);
	LASTEXIT_API FVector2f Measure(const FString& Text, const FSlateFontInfo& Font);

	/** Draws into one widget; every call goes on the current layer. */
	struct LASTEXIT_API FPainter
	{
		const FGeometry& G;
		FSlateWindowElementList& Out;
		int32 Layer;
		float Opacity = 1.f;

		FPainter(const FGeometry& InG, FSlateWindowElementList& InOut, int32 InLayer) : G(InG), Out(InOut), Layer(InLayer) {}

		void Box(float X, float Y, float W, float H, const FLinearColor& C) const;
		void Image(const FSlateBrush* Brush, float X, float Y, float W, float H, const FLinearColor& C) const;
		/** Worn painted slab: the selected line, the main button, a sign. */
		void Slab(float X, float Y, float W, float H, const FLinearColor& C) const { Image(Texture(TEXT("Slab")), X, Y, W, H, C); }
		/** Soiled sheet metal behind text. */
		void Sheet(float X, float Y, float W, float H, float Alpha = 0.95f) const;
		/** Light of a lit sign around a box. */
		void Halo(float X, float Y, float W, float H, const FLinearColor& C) const;
		/** Stencilled text whose paint flakes; Under: the colour behind it. */
		float Worn(const FString& S, float X, float Y, const FSlateFontInfo& F, const FLinearColor& C, const FLinearColor& Under, float Align = 0.f) const;
		/** Noise of a lost signal over an area. */
		void Static(float W, float H, float Amount) const;
		/** Lines of the recording, always four screen pixels apart. */
		void ScanLines(float W, float H, float Amount) const;
		void Frame(float X, float Y, float W, float H, const FLinearColor& C, float Thick = 1.f) const;
		void Line(TArray<FVector2f> Points, const FLinearColor& C, float Thick = 1.5f) const;
		/** Left to right, or top to bottom. */
		void Gradient(float X, float Y, float W, float H, const FLinearColor& From, const FLinearColor& To, bool bSideways) const;
		/** Align 0 left, 0.5 centred on X, 1 ends at X. Returns the width. */
		float Text(const FString& S, float X, float Y, const FSlateFontInfo& F, const FLinearColor& C, float Align = 0.f, bool bShadow = false) const;
		void Dot(float X, float Y, float Radius, const FLinearColor& C) const;
		void Ring(float X, float Y, float Radius, const FLinearColor& C, float Thick = 1.5f, float Part = 1.f) const;
		void Diamond(float X, float Y, float Radius, const FLinearColor& C) const;
		void Arrow(float X, float Y, float Size, const FLinearColor& C, bool bLeft = false) const;
		/** Four corner brackets of a viewfinder. */
		void Brackets(float X, float Y, float W, float H, float Arm, const FLinearColor& C, float Thick = 2.f) const;
		/** LAST over EXIT, the second word on an exit sign. */
		void Logo(float X, float Y, float Size) const;
	};
}
