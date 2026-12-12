#include "LEGraphTools.h"

#include "EdGraph/EdGraph.h"
#include "EdGraphSchema_K2.h"
#include "Engine/Blueprint.h"
#include "K2Node_FunctionEntry.h"
#include "K2Node_FunctionResult.h"
#include "K2Node_VariableGet.h"
#include "K2Node_VariableSet.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/CompilerResultsLog.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Settings/LevelEditorPlaySettings.h"

namespace
{
	template <typename TNode>
	TNode* FindNode(UEdGraph* Graph)
	{
		for (UEdGraphNode* Node : Graph->Nodes)
		{
			if (TNode* Typed = Cast<TNode>(Node))
			{
				return Typed;
			}
		}
		return nullptr;
	}

	bool IsDataPin(const UEdGraphPin* Pin)
	{
		return Pin && Pin->PinType.PinCategory != UEdGraphSchema_K2::PC_Exec && !Pin->bHidden;
	}

	FName MakeVarName(const FString& Prefix, const UEdGraph* Graph, const UEdGraphPin* Pin)
	{
		return FName(*FString::Printf(TEXT("%s%s_%s"), *Prefix, *Graph->GetName(), *Pin->PinName.ToString()));
	}
}

FString ULEGraphTools::ImplementInterfaceWithVariables(UBlueprint* Blueprint, UClass* InterfaceClass, const FString& VariablePrefix)
{
	if (!Blueprint || !InterfaceClass)
	{
		return TEXT("error: Blueprint or interface missing");
	}
	TArray<FString> Log;

	// 1) Implement the interface (creates one graph per interface function with entry/result nodes).
	bool bAlreadyImplemented = false;
	for (const FBPInterfaceDescription& Desc : Blueprint->ImplementedInterfaces)
	{
		bAlreadyImplemented |= Desc.Interface.Get() == InterfaceClass;
	}
	if (!bAlreadyImplemented)
	{
		if (!FBlueprintEditorUtils::ImplementNewInterface(Blueprint, InterfaceClass->GetClassPathName()))
		{
			return FString::Printf(TEXT("error: could not implement %s"), *InterfaceClass->GetName());
		}
		Log.Add(FString::Printf(TEXT("implemented %s"), *InterfaceClass->GetName()));
	}

	TArray<UEdGraph*> Graphs;
	for (const FBPInterfaceDescription& Desc : Blueprint->ImplementedInterfaces)
	{
		if (Desc.Interface.Get() == InterfaceClass)
		{
			Graphs.Append(Desc.Graphs);
		}
	}

	// 2) Member variables for every input and output (types copied from the interface pins).
	for (UEdGraph* Graph : Graphs)
	{
		UK2Node_FunctionEntry* Entry = FindNode<UK2Node_FunctionEntry>(Graph);
		UK2Node_FunctionResult* Result = FindNode<UK2Node_FunctionResult>(Graph);
		TArray<UEdGraphPin*> Pins;
		if (Entry)
		{
			Pins.Append(Entry->Pins.FilterByPredicate([](const UEdGraphPin* P) { return P->Direction == EGPD_Output && IsDataPin(P); }));
		}
		if (Result)
		{
			Pins.Append(Result->Pins.FilterByPredicate([](const UEdGraphPin* P) { return P->Direction == EGPD_Input && IsDataPin(P); }));
		}
		for (const UEdGraphPin* Pin : Pins)
		{
			const FName VarName = MakeVarName(VariablePrefix, Graph, Pin);
			if (FBlueprintEditorUtils::FindNewVariableIndex(Blueprint, VarName) == INDEX_NONE)
			{
				FEdGraphPinType Type = Pin->PinType;
				Type.bIsReference = false;
				Type.bIsConst = false;
				if (FBlueprintEditorUtils::AddMemberVariable(Blueprint, VarName, Type))
				{
					Log.Add(FString::Printf(TEXT("variable %s (%s)"), *VarName.ToString(), *Type.PinCategory.ToString()));
				}
				else
				{
					Log.Add(FString::Printf(TEXT("error: could not add variable %s"), *VarName.ToString()));
				}
			}
		}
	}
	FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint); // regenerates the skeleton class

	// 3) Graphs: entry -> (store inputs) -> result <- (return variables).
	const UEdGraphSchema_K2* K2 = GetDefault<UEdGraphSchema_K2>();
	for (UEdGraph* Graph : Graphs)
	{
		UK2Node_FunctionEntry* Entry = FindNode<UK2Node_FunctionEntry>(Graph);
		if (!Entry)
		{
			Log.Add(FString::Printf(TEXT("error: %s has no entry node"), *Graph->GetName()));
			continue;
		}
		UK2Node_FunctionResult* Result = FindNode<UK2Node_FunctionResult>(Graph);

		// Remove anything a previous run added (everything but entry/result), then rebuild.
		TArray<UEdGraphNode*> ToRemove;
		for (UEdGraphNode* Node : Graph->Nodes)
		{
			if (Node != Entry && Node != Result)
			{
				ToRemove.Add(Node);
			}
		}
		for (UEdGraphNode* Node : ToRemove)
		{
			FBlueprintEditorUtils::RemoveNode(Blueprint, Node, true);
		}

		UEdGraphPin* ExecOut = Entry->FindPin(UEdGraphSchema_K2::PN_Then);
		if (ExecOut)
		{
			ExecOut->BreakAllPinLinks();
		}
		int32 X = Entry->NodePosX + 300;

		for (UEdGraphPin* Pin : Entry->Pins)
		{
			if (Pin->Direction != EGPD_Output || !IsDataPin(Pin))
			{
				continue;
			}
			FGraphNodeCreator<UK2Node_VariableSet> Creator(*Graph);
			UK2Node_VariableSet* Set = Creator.CreateNode();
			Set->VariableReference.SetSelfMember(MakeVarName(VariablePrefix, Graph, Pin));
			Set->NodePosX = X;
			Set->NodePosY = Entry->NodePosY;
			Creator.Finalize();
			X += 300;
			K2->TryCreateConnection(Pin, Set->FindPin(Set->GetVarName()));
			if (ExecOut)
			{
				K2->TryCreateConnection(ExecOut, Set->GetExecPin());
			}
			ExecOut = Set->GetThenPin();
		}

		if (Result)
		{
			if (ExecOut)
			{
				K2->TryCreateConnection(ExecOut, Result->GetExecPin());
			}
			int32 Y = Result->NodePosY + 150;
			for (UEdGraphPin* Pin : Result->Pins)
			{
				if (Pin->Direction != EGPD_Input || !IsDataPin(Pin))
				{
					continue;
				}
				FGraphNodeCreator<UK2Node_VariableGet> Creator(*Graph);
				UK2Node_VariableGet* Get = Creator.CreateNode();
				Get->VariableReference.SetSelfMember(MakeVarName(VariablePrefix, Graph, Pin));
				Get->NodePosX = Result->NodePosX - 300;
				Get->NodePosY = Y;
				Creator.Finalize();
				Y += 100;
				UEdGraphPin* ValuePin = Get->GetValuePin();
				if (!ValuePin || !K2->TryCreateConnection(ValuePin, Pin))
				{
					Log.Add(FString::Printf(TEXT("error: could not connect %s.%s"), *Graph->GetName(), *Pin->PinName.ToString()));
				}
			}
		}
		Log.Add(FString::Printf(TEXT("graph %s wired"), *Graph->GetName()));
	}

	FBlueprintEditorUtils::MarkBlueprintAsModified(Blueprint);
	Log.Add(CompileBlueprint(Blueprint));
	return FString::Join(Log, TEXT("\n"));
}

FString ULEGraphTools::CompileBlueprint(UBlueprint* Blueprint)
{
	if (!Blueprint)
	{
		return TEXT("error: no Blueprint");
	}
	FCompilerResultsLog Results;
	FKismetEditorUtilities::CompileBlueprint(Blueprint, EBlueprintCompileOptions::None, &Results);
	if (Results.NumErrors > 0)
	{
		TArray<FString> Lines;
		for (const TSharedRef<FTokenizedMessage>& Message : Results.Messages)
		{
			if (Message->GetSeverity() == EMessageSeverity::Error)
			{
				Lines.Add(Message->ToText().ToString());
			}
		}
		return FString::Printf(TEXT("compile errors (%d): %s"), Results.NumErrors, *FString::Join(Lines, TEXT(" | ")));
	}
	return FString::Printf(TEXT("compiled ok (%d warnings)"), Results.NumWarnings);
}

FString ULEGraphTools::ConfigurePlayInEditor(int32 NumPlayers, bool bListenServer)
{
	ULevelEditorPlaySettings* Settings = GetMutableDefault<ULevelEditorPlaySettings>();
	Settings->SetPlayNetMode(bListenServer ? EPlayNetMode::PIE_ListenServer : EPlayNetMode::PIE_Standalone);
	Settings->SetPlayNumberOfClients(FMath::Clamp(NumPlayers, 1, 4));
	Settings->SetRunUnderOneProcess(true);
	Settings->PostEditChange();
	Settings->SaveConfig();

	EPlayNetMode Mode = PIE_Standalone;
	Settings->GetPlayNetMode(Mode);
	int32 Players = 0;
	Settings->GetPlayNumberOfClients(Players);
	bool bOneProcess = false;
	Settings->GetRunUnderOneProcess(bOneProcess);
	return FString::Printf(TEXT("net mode %d, players %d, one process %d"), static_cast<int32>(Mode), Players, bOneProcess ? 1 : 0);
}
