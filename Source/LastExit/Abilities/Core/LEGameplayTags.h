// LAST EXIT - native gameplay tags (single source of truth; no ini needed).

#pragma once

#include "NativeGameplayTags.h"

namespace LETags
{
	// Ability identity tags (used for cancel/block rules)
	LASTEXIT_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Movement_Sprint);
	LASTEXIT_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Movement_Jump);
	LASTEXIT_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Movement_Slide);
	LASTEXIT_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Movement_Crouch);
	LASTEXIT_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Movement_Landing);
	LASTEXIT_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Movement_FallRecovery);
	LASTEXIT_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Traversal);
	LASTEXIT_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Traversal_LowVault);
	LASTEXIT_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Traversal_Vault);
	LASTEXIT_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Traversal_HighVault);
	LASTEXIT_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Traversal_Mantle);
	LASTEXIT_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Traversal_Climb);
	LASTEXIT_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Weapon_Reload);

	// Movement / character state tags
	LASTEXIT_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Movement_Sprinting);
	LASTEXIT_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Movement_Jumping);
	LASTEXIT_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Movement_Sliding);
	LASTEXIT_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Movement_Crouching);
	LASTEXIT_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Movement_Traversing);
	LASTEXIT_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Movement_Vaulting);
	LASTEXIT_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Movement_Mantling);
	LASTEXIT_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Movement_Climbing);
	LASTEXIT_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Movement_Falling);
	LASTEXIT_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Movement_Landing);
	LASTEXIT_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Movement_Recovering);
	LASTEXIT_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Dead);
	LASTEXIT_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Downed);
	LASTEXIT_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Weapon_Reloading);

	// Gameplay events
	LASTEXIT_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Event_Traversal_LowVault);
	LASTEXIT_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Event_Traversal_Vault);
	LASTEXIT_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Event_Traversal_HighVault);
	LASTEXIT_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Event_Traversal_Mantle);
	LASTEXIT_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Event_Traversal_Climb);
	/** Sent on server and owning client whenever the character lands (listeners only; triggers nothing). */
	LASTEXIT_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Event_Movement_Landed);
	/** Sent by the owning client only; triggers GA_Landing / GA_FallRecovery (predicted). Magnitude = impact speed. */
	LASTEXIT_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Event_Movement_LandingImpact);
	LASTEXIT_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Event_Movement_SlideEnded);

	// SetByCaller magnitudes
	LASTEXIT_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(SetByCaller_Stamina);
	LASTEXIT_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(SetByCaller_Damage);
}
