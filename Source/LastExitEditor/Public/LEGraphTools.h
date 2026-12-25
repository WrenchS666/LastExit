// LAST EXIT - editor helpers that author small Blueprint graphs (callable from editor Python as unreal.LEGraphTools).

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "LEGraphTools.generated.h"

class UBlueprint;
class USkeletalMesh;

UCLASS()
class ULEGraphTools : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/**
	 * Makes Blueprint implement InterfaceClass (a Blueprint interface such as GASP's BPI_SandboxCharacter_Pawn) with
	 * plain data plumbing, so native code can feed it:
	 *  - every output of an interface function returns a member variable named "<VariablePrefix><Function>_<Output>"
	 *    (created with the output's type if missing);
	 *  - every input of an interface function is stored into a member variable "<VariablePrefix><Function>_<Input>".
	 * Native code then reads/writes those variables by name (ALECharacter does, through reflection).
	 * Existing implementations of the interface are rebuilt. Compiles the Blueprint. Returns a log of what was done.
	 */
	UFUNCTION(BlueprintCallable, Category = "LastExit|Editor")
	static FString ImplementInterfaceWithVariables(UBlueprint* Blueprint, UClass* InterfaceClass, const FString& VariablePrefix);

	/**
	 * Play-In-Editor network settings for scripted multiplayer tests: NumPlayers windows, listen server (or standalone
	 * when false), all in one process. Saved to the user's editor settings. Returns the values now in effect.
	 */
	UFUNCTION(BlueprintCallable, Category = "LastExit|Editor")
	static FString ConfigurePlayInEditor(int32 NumPlayers, bool bListenServer);

	/** Compiles a Blueprint and returns "ok" or the compiler's error summary. */
	UFUNCTION(BlueprintCallable, Category = "LastExit|Editor")
	static FString CompileBlueprint(UBlueprint* Blueprint);

	/**
	 * Builds (or rebuilds) the physics asset at AssetPath from Tools/zombie/physics_body.py's file - capsules, weights, joints
	 * with their limits, which parts touch each other - in the bone space of Meshes[0], and gives it to all Meshes.
	 * The caller saves. Returns "ok ..." or what is wrong.
	 */
	UFUNCTION(BlueprintCallable, Category = "LastExit|Editor")
	static FString BuildPhysicsBody(const TArray<USkeletalMesh*>& Meshes, const FString& AssetPath, const FString& JsonFile);
};
