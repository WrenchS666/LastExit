// LAST EXIT - player controller: teammate queries and team-message plumbing.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "Core/LETypes.h"
#include "LEPlayerController.generated.h"

class ALEPlayerState;

/** Client-side snapshot of one teammate, for HUD/UI. */
USTRUCT(BlueprintType)
struct FLETeammateInfo
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Team")
	TObjectPtr<ALEPlayerState> PlayerState = nullptr;

	UPROPERTY(BlueprintReadOnly, Category = "Team")
	FString Name;

	/** World position: the pawn if relevant, otherwise the server's ~2 Hz approximate position. */
	UPROPERTY(BlueprintReadOnly, Category = "Team")
	FVector Location = FVector::ZeroVector;

	/** Distance in metres from the local player. */
	UPROPERTY(BlueprintReadOnly, Category = "Team")
	float DistanceMeters = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Team")
	ELELifeState LifeState = ELELifeState::Alive;

	UPROPERTY(BlueprintReadOnly, Category = "Team")
	bool bExtracted = false;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FLEOnTeamMessage, const FString&, SenderName, const FString&, Message);

UCLASS()
class LASTEXIT_API ALEPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	ALEPlayerController();

	/** Teammates of the local player (excluding self). Works on clients. */
	UFUNCTION(BlueprintCallable, Category = "LastExit|Team")
	TArray<FLETeammateInfo> GetTeammates() const;

	/** Send a text message to your own team. The server routes it; future voice/pings use the same path. */
	UFUNCTION(BlueprintCallable, Category = "LastExit|Team")
	void SendTeamMessage(const FString& Message);

	UFUNCTION(Client, Reliable)
	void Client_ReceiveTeamMessage(const FString& SenderName, const FString& Message);

	UPROPERTY(BlueprintAssignable, Category = "LastExit|Team")
	FLEOnTeamMessage OnTeamMessage;

	/** Console command: TeamSay <text> */
	UFUNCTION(Exec)
	void TeamSay(const FString& Message);

	/** Last few team messages for the HUD. */
	const TArray<FString>& GetRecentTeamMessages() const { return RecentTeamMessages; }

	/** AI teammate order (keys 1-4 on the owning machine) with the point the player looked at. */
	UFUNCTION(Server, Reliable)
	void Server_CompanionOrder(uint8 OrderKey, FVector_NetQuantize Target);

	/** Presses a button (elevator, bridge, barricade) for the possessed pawn, if it is within reach. */
	UFUNCTION(Server, Reliable)
	void Server_Interact(class ALEButton* Button);

protected:
	UFUNCTION(Server, Reliable)
	void Server_SendTeamMessage(const FString& Message);

	virtual void BeginPlay() override;

private:
	TArray<FString> RecentTeamMessages;
};
