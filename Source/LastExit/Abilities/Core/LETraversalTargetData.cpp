#include "Abilities/Core/LETraversalTargetData.h"

bool FLETraversalTargetData::NetSerialize(FArchive& Ar, UPackageMap* Map, bool& bOutSuccess)
{
	bool bOk = true;
	bool bLocal = true;

	uint8 TypeByte = static_cast<uint8>(Traversal.Type);
	uint8 SpeedByte = static_cast<uint8>(Speed);
	Ar << TypeByte;
	Ar << SpeedByte;
	if (Ar.IsLoading())
	{
		Traversal.Type = TypeByte <= static_cast<uint8>(ELETraversalType::HighVault) ? static_cast<ELETraversalType>(TypeByte) : ELETraversalType::None;
		Speed = SpeedByte <= static_cast<uint8>(ELETraversalSpeed::Run) ? static_cast<ELETraversalSpeed>(SpeedByte) : ELETraversalSpeed::Run;
	}

	Traversal.RiseLocation.NetSerialize(Ar, Map, bLocal);       bOk &= bLocal;
	Traversal.CrossLocation.NetSerialize(Ar, Map, bLocal);      bOk &= bLocal;
	Traversal.EndLocation.NetSerialize(Ar, Map, bLocal);        bOk &= bLocal;
	Traversal.FrontLedgeLocation.NetSerialize(Ar, Map, bLocal); bOk &= bLocal;
	Traversal.FrontLedgeNormal.NetSerialize(Ar, Map, bLocal);   bOk &= bLocal;
	Traversal.BackLedgeLocation.NetSerialize(Ar, Map, bLocal);  bOk &= bLocal;
	Traversal.BackFloorLocation.NetSerialize(Ar, Map, bLocal);  bOk &= bLocal;
	Ar << Traversal.ObstacleHeight;
	Ar << Traversal.ObstacleDepth;
	Ar << MontageStartTime;
	Ar << ClientTimeStamp;

	if (Ar.IsLoading() && (!FMath::IsFinite(MontageStartTime) || MontageStartTime < 0.f))
	{
		MontageStartTime = 0.f;
	}
	if (Ar.IsLoading() && !FMath::IsFinite(ClientTimeStamp))
	{
		ClientTimeStamp = -1.f;
	}

	bOutSuccess = bOk;
	return true;
}
