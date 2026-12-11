#include "Abilities/Core/LEGameplayTags.h"

namespace LETags
{
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Ability_Movement_Sprint, "Ability.Movement.Sprint", "Sprint ability");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Ability_Movement_Jump, "Ability.Movement.Jump", "Jump ability");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Ability_Movement_Slide, "Ability.Movement.Slide", "Slide ability");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Ability_Movement_Crouch, "Ability.Movement.Crouch", "Crouch ability");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Ability_Movement_Landing, "Ability.Movement.Landing", "Landing reaction ability");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Ability_Movement_FallRecovery, "Ability.Movement.FallRecovery", "Dangerous-fall recovery ability");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Ability_Traversal, "Ability.Traversal", "Any traversal ability");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Ability_Traversal_LowVault, "Ability.Traversal.LowVault", "Low vault / hurdle");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Ability_Traversal_Vault, "Ability.Traversal.Vault", "Standard vault");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Ability_Traversal_HighVault, "Ability.Traversal.HighVault", "High vault");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Ability_Traversal_Mantle, "Ability.Traversal.Mantle", "Mantle onto a ledge");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Ability_Traversal_Climb, "Ability.Traversal.Climb", "Climb a tall marked structure");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Ability_Weapon_Reload, "Ability.Weapon.Reload", "Reload (future)");

	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Movement_Sprinting, "State.Movement.Sprinting", "");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Movement_Jumping, "State.Movement.Jumping", "");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Movement_Sliding, "State.Movement.Sliding", "");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Movement_Crouching, "State.Movement.Crouching", "");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Movement_Traversing, "State.Movement.Traversing", "Any traversal in progress");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Movement_Vaulting, "State.Movement.Vaulting", "");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Movement_Mantling, "State.Movement.Mantling", "");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Movement_Climbing, "State.Movement.Climbing", "");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Movement_Falling, "State.Movement.Falling", "Airborne (maintained by the character)");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Movement_Landing, "State.Movement.Landing", "Heavy landing reaction");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Movement_Recovering, "State.Movement.Recovering", "Recovering from a dangerous fall");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Dead, "State.Dead", "");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Downed, "State.Downed", "");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Weapon_Reloading, "State.Weapon.Reloading", "");

	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Event_Traversal_LowVault, "Event.Traversal.LowVault", "");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Event_Traversal_Vault, "Event.Traversal.Vault", "");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Event_Traversal_HighVault, "Event.Traversal.HighVault", "");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Event_Traversal_Mantle, "Event.Traversal.Mantle", "");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Event_Traversal_Climb, "Event.Traversal.Climb", "");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Event_Movement_Landed, "Event.Movement.Landed", "");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Event_Movement_LandingImpact, "Event.Movement.LandingImpact", "");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Event_Movement_SlideEnded, "Event.Movement.SlideEnded", "");

	UE_DEFINE_GAMEPLAY_TAG_COMMENT(SetByCaller_Stamina, "SetByCaller.Stamina", "Stamina delta for GE_LE_StaminaCost");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(SetByCaller_Damage, "SetByCaller.Damage", "Health delta for GE_LE_FallDamage");
}
