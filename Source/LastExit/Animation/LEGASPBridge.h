// LAST EXIT - native access to the Game Animation Sample's Blueprint data types (structs/enums are Blueprint
// assets in GASP, so C++ fills them through reflection by their authored field names).

#pragma once

#include "CoreMinimal.h"

class UObject;
class UScriptStruct;
class UFunction;
class UAnimInstance;

namespace LEGASP
{
	/** Asset paths of the GASP types LAST EXIT talks to (migrated unchanged from the Game Animation Sample 5.8). */
	extern LASTEXIT_API const TCHAR* const PropertiesForAnimationStruct; // S_CharacterPropertiesForAnimation
	extern LASTEXIT_API const TCHAR* const TraversalChooserInStruct;      // S_CHT_TraversalMontages_IN
	extern LASTEXIT_API const TCHAR* const TraversalChooserOutStruct;     // S_CHT_TraversalMontages_OUT
	extern LASTEXIT_API const TCHAR* const TraversalChooserTable;         // CHT_TraversalMontages_CMC

	/**
	 * A struct value owned by C++ whose type is a Blueprint (user defined) struct.
	 * Fields are addressed by their authored names ("Gait", "Velocity", ...), never by the mangled property names.
	 */
	class LASTEXIT_API FDynamicStruct
	{
	public:
		FDynamicStruct() = default;
		explicit FDynamicStruct(const UScriptStruct* InType);
		~FDynamicStruct();
		FDynamicStruct(const FDynamicStruct&) = delete;
		FDynamicStruct& operator=(const FDynamicStruct&) = delete;

		bool IsValid() const { return Type != nullptr && Memory != nullptr; }
		const UScriptStruct* GetType() const { return Type; }
		uint8* GetMemory() const { return Memory; }

		bool SetNumber(const TCHAR* Field, double Value) const;
		bool SetBool(const TCHAR* Field, bool bValue) const;
		bool SetVector(const TCHAR* Field, const FVector& Value) const;
		bool SetRotator(const TCHAR* Field, const FRotator& Value) const;
		bool SetTransform(const TCHAR* Field, const FTransform& Value) const;
		bool SetObject(const TCHAR* Field, UObject* Value) const;
		/** Enum fields (Blueprint enums): matched by display name, e.g. "Sprint", "OnGround". */
		bool SetEnumByName(const TCHAR* Field, const TCHAR* DisplayName) const;
		/** Copies a value of exactly the field's struct type (e.g. FPoseHistoryReference). */
		bool SetStructRaw(const TCHAR* Field, const UScriptStruct* ValueType, const void* Value) const;
		/** Nested Blueprint struct field (e.g. InputState). */
		uint8* GetNestedStruct(const TCHAR* Field, const UScriptStruct*& OutType) const;

		double GetNumber(const TCHAR* Field, double Default = 0.0) const;
		/** Display name of an enum field's current value, or empty. */
		FString GetEnumName(const TCHAR* Field) const;

	private:
		const UScriptStruct* Type = nullptr;
		uint8* Memory = nullptr;
	};

	// Field helpers on any struct memory (for nested structs and struct variables owned by Blueprints).
	LASTEXIT_API FProperty* FindField(const UStruct* Struct, const TCHAR* AuthoredName);
	LASTEXIT_API bool SetNumber(const UStruct* Struct, void* Memory, const TCHAR* Field, double Value);
	LASTEXIT_API bool SetBool(const UStruct* Struct, void* Memory, const TCHAR* Field, bool bValue);
	LASTEXIT_API bool SetVector(const UStruct* Struct, void* Memory, const TCHAR* Field, const FVector& Value);
	LASTEXIT_API bool SetRotator(const UStruct* Struct, void* Memory, const TCHAR* Field, const FRotator& Value);
	LASTEXIT_API bool SetTransform(const UStruct* Struct, void* Memory, const TCHAR* Field, const FTransform& Value);
	LASTEXIT_API bool SetObject(const UStruct* Struct, void* Memory, const TCHAR* Field, UObject* Value);
	LASTEXIT_API bool SetEnumByName(const UStruct* Struct, void* Memory, const TCHAR* Field, const TCHAR* DisplayName);
	LASTEXIT_API bool SetStructRaw(const UStruct* Struct, void* Memory, const TCHAR* Field, const UScriptStruct* ValueType, const void* Value);
	LASTEXIT_API FString GetEnumName(const UStruct* Struct, const void* Memory, const TCHAR* Field);

	/**
	 * A struct member variable of a Blueprint object (e.g. the variable the editor tool LEGraphTools created to back an
	 * interface function). Returns its memory and type, or null when the object has no such struct variable.
	 */
	LASTEXIT_API uint8* FindStructVariable(UObject* Object, FName VariableName, const UScriptStruct*& OutType);

	/**
	 * Calls a parameterless Blueprint function (e.g. an interface getter implemented in an Anim Blueprint) and copies
	 * its return value into OutValue when its type is ValueType. Game thread only.
	 */
	LASTEXIT_API bool CallGetter(UObject* Object, FName FunctionName, const UScriptStruct* ValueType, void* OutValue);
}
