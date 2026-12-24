// LAST EXIT - what the player sees while playing: objective, squad, body, weapon, markers, scores, result.

#pragma once

#include "CoreMinimal.h"
#include "UI/LEUIStyle.h"
#include "Core/LETypes.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SLeafWidget.h"

class ALECharacter;
class ALEGameState;
class ALEPlayerController;
class ALEPlayerState;

class LASTEXIT_API SLEHudView : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SLEHudView) {}
		SLATE_ARGUMENT(TWeakObjectPtr<ALEPlayerController>, Controller)
	SLATE_END_ARGS()

	void Construct(const FArguments& Args);

	bool bScores = false;
	/** The chat line is open: the log stays visible. */
	bool bChatting = false;
	/** The pause menu is open: nothing of this is drawn, except the result. */
	bool bCovered = false;

	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(1920.0, 1080.0); }
	virtual void Tick(const FGeometry& G, const double Now, const float DeltaTime) override;
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& G, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override;

private:
	struct FFrame; // everything one paint needs

	void Say(const FString& Text, const FString& Under, const FLinearColor& Color, float Seconds = 4.f);

	void PaintObjective(const FFrame& F) const;
	void PaintSquad(const FFrame& F) const;
	void PaintBody(const FFrame& F) const;
	void PaintTools(const FFrame& F) const;
	void PaintMarkers(const FFrame& F) const;
	void PaintCentre(const FFrame& F) const;
	void PaintChat(const FFrame& F) const;
	void PaintRecorder(const FFrame& F) const;
	void PaintScores(const FFrame& F) const;
	void PaintResult(const FFrame& F) const;
	void PaintDebug(const FFrame& F) const;

	/** A pointer to a place: on it while it is in view, at the edge of the screen otherwise. */
	void Marker(const FFrame& F, const FVector& Place, const FString& Name, const FLinearColor& Color, bool bEdge) const;

	TWeakObjectPtr<ALEPlayerController> Controller;

	// Looked up a few times per second, not every frame.
	double NextLook = 0.0;
	FString Prompt, PromptKey;
	bool bHookPoint = false;
	FVector HookPoint = FVector::ZeroVector;
	TWeakObjectPtr<ALECharacter> Companion;

	float LastHealth = -1.f;
	float Hurt = 0.f;
	int32 LastPower = -1;
	int32 LastBreakers = -1;
	int32 LastSurge = -1;
	ELEMatchPhase LastPhase = ELEMatchPhase::WaitingForPlayers;
	bool bPhaseKnown = false;

	FString ToastText, ToastUnder;
	FLinearColor ToastColor;
	double ToastStart = -100.0;
	float ToastTime = 0.f;
};
