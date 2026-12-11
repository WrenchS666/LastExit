// LAST EXIT - prototype canvas HUD (match phase, teammates, extraction marker, movement readout).

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "LEHUD.generated.h"

/**
 * Minimal, asset-free HUD drawn on the canvas so the prototype is readable without UMG widgets.
 * Replace with UMG later; all data comes from public Blueprint-callable getters.
 */
UCLASS()
class LASTEXIT_API ALEHUD : public AHUD
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|HUD")
	TArray<FLinearColor> TeamColors;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "LastExit|HUD")
	bool bShowMovementDebug = true;

	ALEHUD();

	virtual void DrawHUD() override;

	FLinearColor GetTeamColor(uint8 TeamId) const;

private:
	void DrawWorldMarker(const FVector& WorldLocation, const FString& Label, const FLinearColor& Colour);
};
