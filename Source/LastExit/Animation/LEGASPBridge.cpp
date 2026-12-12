#include "Animation/LEGASPBridge.h"

#include "UObject/Class.h"
#include "UObject/EnumProperty.h"
#include "UObject/StructOnScope.h"
#include "UObject/UnrealType.h"

namespace LEGASP
{
	const TCHAR* const PropertiesForAnimationStruct = TEXT("/Game/Blueprints/Data/S_CharacterPropertiesForAnimation.S_CharacterPropertiesForAnimation");
	const TCHAR* const TraversalChooserInStruct = TEXT("/Game/Blueprints/Data/S_CHT_TraversalMontages_IN.S_CHT_TraversalMontages_IN");
	const TCHAR* const TraversalChooserOutStruct = TEXT("/Game/Blueprints/Data/S_CHT_TraversalMontages_OUT.S_CHT_TraversalMontages_OUT");
	const TCHAR* const TraversalChooserTable = TEXT("/Game/Characters/UEFN_Mannequin/Animations/Traversal/CHT_TraversalMontages_CMC.CHT_TraversalMontages_CMC");

	FProperty* FindField(const UStruct* Struct, const TCHAR* AuthoredName)
	{
		if (!Struct)
		{
			return nullptr;
		}
		for (TFieldIterator<FProperty> It(Struct); It; ++It)
		{
			// User defined structs mangle names ("Gait_12_F5E6..."); GetAuthoredName returns "Gait".
			if (It->GetAuthoredName().Equals(AuthoredName, ESearchCase::IgnoreCase) || It->GetName().Equals(AuthoredName, ESearchCase::IgnoreCase))
			{
				return *It;
			}
		}
		return nullptr;
	}

	bool SetNumber(const UStruct* Struct, void* Memory, const TCHAR* Field, double Value)
	{
		FNumericProperty* Prop = CastField<FNumericProperty>(FindField(Struct, Field));
		if (!Prop || !Memory)
		{
			return false;
		}
		void* Ptr = Prop->ContainerPtrToValuePtr<void>(Memory);
		if (Prop->IsFloatingPoint())
		{
			Prop->SetFloatingPointPropertyValue(Ptr, Value);
		}
		else
		{
			Prop->SetIntPropertyValue(Ptr, static_cast<int64>(Value));
		}
		return true;
	}

	bool SetBool(const UStruct* Struct, void* Memory, const TCHAR* Field, bool bValue)
	{
		FBoolProperty* Prop = CastField<FBoolProperty>(FindField(Struct, Field));
		if (!Prop || !Memory)
		{
			return false;
		}
		Prop->SetPropertyValue_InContainer(Memory, bValue);
		return true;
	}

	template <typename T>
	static bool SetPlainStruct(const UStruct* Struct, void* Memory, const TCHAR* Field, const T& Value)
	{
		FStructProperty* Prop = CastField<FStructProperty>(FindField(Struct, Field));
		if (!Prop || !Memory || Prop->Struct != TBaseStructure<T>::Get())
		{
			return false;
		}
		*Prop->ContainerPtrToValuePtr<T>(Memory) = Value;
		return true;
	}

	bool SetVector(const UStruct* Struct, void* Memory, const TCHAR* Field, const FVector& Value)
	{
		return SetPlainStruct(Struct, Memory, Field, Value);
	}

	bool SetRotator(const UStruct* Struct, void* Memory, const TCHAR* Field, const FRotator& Value)
	{
		return SetPlainStruct(Struct, Memory, Field, Value);
	}

	bool SetTransform(const UStruct* Struct, void* Memory, const TCHAR* Field, const FTransform& Value)
	{
		return SetPlainStruct(Struct, Memory, Field, Value);
	}

	bool SetObject(const UStruct* Struct, void* Memory, const TCHAR* Field, UObject* Value)
	{
		FObjectPropertyBase* Prop = CastField<FObjectPropertyBase>(FindField(Struct, Field));
		if (!Prop || !Memory || (Value && !Value->IsA(Prop->PropertyClass)))
		{
			return false;
		}
		Prop->SetObjectPropertyValue_InContainer(Memory, Value);
		return true;
	}

	static int64 FindEnumValue(const UEnum* Enum, const TCHAR* DisplayName)
	{
		if (!Enum)
		{
			return INDEX_NONE;
		}
		for (int32 Index = 0; Index < Enum->NumEnums(); ++Index)
		{
			if (Enum->GetDisplayNameTextByIndex(Index).ToString().Equals(DisplayName, ESearchCase::IgnoreCase)
				|| Enum->GetNameStringByIndex(Index).Equals(DisplayName, ESearchCase::IgnoreCase))
			{
				return Enum->GetValueByIndex(Index);
			}
		}
		return INDEX_NONE;
	}

	bool SetEnumByName(const UStruct* Struct, void* Memory, const TCHAR* Field, const TCHAR* DisplayName)
	{
		FProperty* Prop = FindField(Struct, Field);
		if (!Prop || !Memory)
		{
			return false;
		}
		if (FEnumProperty* EnumProp = CastField<FEnumProperty>(Prop))
		{
			const int64 Value = FindEnumValue(EnumProp->GetEnum(), DisplayName);
			if (Value == INDEX_NONE)
			{
				return false;
			}
			EnumProp->GetUnderlyingProperty()->SetIntPropertyValue(EnumProp->ContainerPtrToValuePtr<void>(Memory), Value);
			return true;
		}
		if (FByteProperty* ByteProp = CastField<FByteProperty>(Prop))
		{
			const int64 Value = FindEnumValue(ByteProp->Enum, DisplayName);
			if (Value == INDEX_NONE)
			{
				return false;
			}
			ByteProp->SetPropertyValue_InContainer(Memory, static_cast<uint8>(Value));
			return true;
		}
		return false;
	}

	FString GetEnumName(const UStruct* Struct, const void* Memory, const TCHAR* Field)
	{
		FProperty* Prop = FindField(Struct, Field);
		if (!Prop || !Memory)
		{
			return FString();
		}
		const UEnum* Enum = nullptr;
		int64 Value = 0;
		if (FEnumProperty* EnumProp = CastField<FEnumProperty>(Prop))
		{
			Enum = EnumProp->GetEnum();
			Value = EnumProp->GetUnderlyingProperty()->GetSignedIntPropertyValue(EnumProp->ContainerPtrToValuePtr<void>(Memory));
		}
		else if (FByteProperty* ByteProp = CastField<FByteProperty>(Prop))
		{
			Enum = ByteProp->Enum;
			Value = ByteProp->GetPropertyValue_InContainer(Memory);
		}
		const int32 Index = Enum ? Enum->GetIndexByValue(Value) : INDEX_NONE;
		return Index != INDEX_NONE ? Enum->GetDisplayNameTextByIndex(Index).ToString() : FString();
	}

	bool SetStructRaw(const UStruct* Struct, void* Memory, const TCHAR* Field, const UScriptStruct* ValueType, const void* Value)
	{
		FStructProperty* Prop = CastField<FStructProperty>(FindField(Struct, Field));
		if (!Prop || !Memory || !Value || Prop->Struct != ValueType)
		{
			return false;
		}
		Prop->Struct->CopyScriptStruct(Prop->ContainerPtrToValuePtr<void>(Memory), Value);
		return true;
	}

	uint8* FindStructVariable(UObject* Object, FName VariableName, const UScriptStruct*& OutType)
	{
		OutType = nullptr;
		if (!Object)
		{
			return nullptr;
		}
		FStructProperty* Prop = CastField<FStructProperty>(Object->GetClass()->FindPropertyByName(VariableName));
		if (!Prop)
		{
			return nullptr;
		}
		OutType = Prop->Struct;
		return Prop->ContainerPtrToValuePtr<uint8>(Object);
	}

	bool CallGetter(UObject* Object, FName FunctionName, const UScriptStruct* ValueType, void* OutValue)
	{
		UFunction* Function = Object ? Object->FindFunction(FunctionName) : nullptr;
		if (!Function || !ValueType || !OutValue)
		{
			return false;
		}
		FStructOnScope Params(Function);
		Object->ProcessEvent(Function, Params.GetStructMemory());
		for (TFieldIterator<FProperty> It(Function); It && It->HasAnyPropertyFlags(CPF_Parm); ++It)
		{
			FStructProperty* Out = CastField<FStructProperty>(*It);
			if (Out && Out->HasAnyPropertyFlags(CPF_OutParm | CPF_ReturnParm) && Out->Struct == ValueType)
			{
				ValueType->CopyScriptStruct(OutValue, Out->ContainerPtrToValuePtr<void>(Params.GetStructMemory()));
				return true;
			}
		}
		return false;
	}

	// ---------------------------------------------------------------------------------------------

	FDynamicStruct::FDynamicStruct(const UScriptStruct* InType)
		: Type(InType)
	{
		if (Type)
		{
			Memory = static_cast<uint8*>(FMemory::Malloc(FMath::Max(1, Type->GetStructureSize()), Type->GetMinAlignment()));
			Type->InitializeStruct(Memory);
		}
	}

	FDynamicStruct::~FDynamicStruct()
	{
		if (Type && Memory)
		{
			Type->DestroyStruct(Memory);
			FMemory::Free(Memory);
		}
	}

	bool FDynamicStruct::SetNumber(const TCHAR* Field, double Value) const { return LEGASP::SetNumber(Type, Memory, Field, Value); }
	bool FDynamicStruct::SetBool(const TCHAR* Field, bool bValue) const { return LEGASP::SetBool(Type, Memory, Field, bValue); }
	bool FDynamicStruct::SetVector(const TCHAR* Field, const FVector& Value) const { return LEGASP::SetVector(Type, Memory, Field, Value); }
	bool FDynamicStruct::SetRotator(const TCHAR* Field, const FRotator& Value) const { return LEGASP::SetRotator(Type, Memory, Field, Value); }
	bool FDynamicStruct::SetTransform(const TCHAR* Field, const FTransform& Value) const { return LEGASP::SetTransform(Type, Memory, Field, Value); }
	bool FDynamicStruct::SetObject(const TCHAR* Field, UObject* Value) const { return LEGASP::SetObject(Type, Memory, Field, Value); }
	bool FDynamicStruct::SetEnumByName(const TCHAR* Field, const TCHAR* DisplayName) const { return LEGASP::SetEnumByName(Type, Memory, Field, DisplayName); }
	bool FDynamicStruct::SetStructRaw(const TCHAR* Field, const UScriptStruct* ValueType, const void* Value) const { return LEGASP::SetStructRaw(Type, Memory, Field, ValueType, Value); }
	FString FDynamicStruct::GetEnumName(const TCHAR* Field) const { return LEGASP::GetEnumName(Type, Memory, Field); }

	uint8* FDynamicStruct::GetNestedStruct(const TCHAR* Field, const UScriptStruct*& OutType) const
	{
		OutType = nullptr;
		FStructProperty* Prop = CastField<FStructProperty>(FindField(Type, Field));
		if (!Prop || !Memory)
		{
			return nullptr;
		}
		OutType = Prop->Struct;
		return Prop->ContainerPtrToValuePtr<uint8>(Memory);
	}

	double FDynamicStruct::GetNumber(const TCHAR* Field, double Default) const
	{
		FNumericProperty* Prop = CastField<FNumericProperty>(FindField(Type, Field));
		if (!Prop || !Memory)
		{
			return Default;
		}
		const void* Ptr = Prop->ContainerPtrToValuePtr<void>(Memory);
		return Prop->IsFloatingPoint() ? Prop->GetFloatingPointPropertyValue(Ptr) : static_cast<double>(Prop->GetSignedIntPropertyValue(Ptr));
	}
}
