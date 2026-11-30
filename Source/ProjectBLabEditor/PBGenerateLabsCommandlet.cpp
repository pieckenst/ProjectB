#include "PBGenerateLabsCommandlet.h"
#include "Labs/PBLabActors.h"
#include "Labs/PBLabAI.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetToolsModule.h"
#include "Factories/AnimBlueprintFactory.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Engine/Blueprint.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "Engine/StaticMesh.h"
#include "Components/StaticMeshComponent.h"
#include "UObject/TopLevelAssetPath.h"
#include "K2Node_IfThenElse.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Engine/TimelineTemplate.h"
#include "Curves/CurveFloat.h"
#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphNode.h"
#include "EdGraph/EdGraphPin.h"
#include "EdGraphSchema_K2.h"
#include "K2Node_Event.h"
#include "K2Node_CustomEvent.h"
#include "K2Node_CallFunction.h"
#include "K2Node_Timeline.h"
#include "K2Node_VariableGet.h"
#include "Animation/AnimBlueprint.h"
#include "Animation/AnimSequence.h"
#include "Animation/Skeleton.h"
#include "AnimGraphNode_Root.h"
#include "AnimGraphNode_StateMachine.h"
#include "AnimGraphNode_SequencePlayer.h"
#include "AnimStateNode.h"
#include "AnimStateEntryNode.h"
#include "AnimStateTransitionNode.h"
#include "AnimGraphNode_StateResult.h"
#include "AnimGraphNode_TransitionResult.h"
#include "MaterialEditingLibrary.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceConstant.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionTextureSampleParameter2D.h"
#include "Engine/Texture2D.h"
#include "BehaviorTree/BehaviorTree.h"
#include "BehaviorTree/BlackboardData.h"
#include "BehaviorTree/Blackboard/BlackboardKeyType_Vector.h"
#include "BehaviorTree/Blackboard/BlackboardKeyType_Object.h"
#include "BehaviorTree/Composites/BTComposite_Sequence.h"
#include "BehaviorTree/Tasks/BTTask_MoveTo.h"
#include "BehaviorTree/Tasks/BTTask_Wait.h"
#include "BehaviorTree/ValueOrBBKey.h"
#include "BehaviorTreeGraph.h"
#include "BehaviorTreeGraphNode_Root.h"
#include "BehaviorTreeGraphNode_Composite.h"
#include "BehaviorTreeGraphNode_Task.h"
#include "EdGraphSchema_BehaviorTree.h"
#include "UObject/SavePackage.h"
#include "UObject/UnrealType.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Misc/Parse.h"
#include "HAL/FileManager.h"
#include "Components/SkeletalMeshComponent.h"

DEFINE_LOG_CATEGORY_STATIC(LogPBLabGen, Log, All);

namespace
{
	const FString Folder = TEXT("/Game/ProjectB/Labs/Generated");
	int32 Failures = 0;

	FString PackagePath(const TCHAR* Name) { return Folder / Name; }

	UObject* Existing(const TCHAR* Name)
	{
		const FString Path = PackagePath(Name);
		if (!FPackageName::DoesPackageExist(Path)) return nullptr;
		UObject* Obj = LoadObject<UObject>(nullptr, *(Path+TEXT(".")+Name));
		// Never overwrite an existing package, even when it fails to load.
		if (!Obj) { ++Failures; UE_LOG(LogPBLabGen, Error,TEXT("Existing asset failed to load: %s"),*Path); }
		return Obj;
	}
	template<typename T> T* ExistingTyped(const TCHAR* Name)
	{
		UObject* Obj=Existing(Name);
		if (!Obj) return nullptr;
		if (T* Typed=Cast<T>(Obj)) return Typed;
		++Failures;
		UE_LOG(LogPBLabGen,Error,TEXT("Asset type conflict at %s: expected %s, found %s; not overwriting"),
			*PackagePath(Name),*T::StaticClass()->GetName(),*Obj->GetClass()->GetName());
		return nullptr;
	}
	bool CanCreate(const TCHAR* Name)
	{
		return !FPackageName::DoesPackageExist(PackagePath(Name));
	}
	bool Save(UObject* Asset)
	{
		if (!Asset) { ++Failures; return false; }
		UPackage* Package = Asset->GetOutermost();
		Asset->MarkPackageDirty();
		const FString Filename = FPackageName::LongPackageNameToFilename(Package->GetName(),FPackageName::GetAssetPackageExtension());
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(Filename),true);
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		const bool OK = UPackage::SavePackage(Package,Asset,*Filename,Args);
		if (!OK) ++Failures;
		UE_LOG(LogPBLabGen,Display,TEXT("%s %s"),OK?TEXT("Saved"):TEXT("FAILED"),*Filename);
		return OK;
	}
	// Placed actors in external packages serialize references to their timeline
	// template and float curves. Those referenced subobjects must be public.
	bool MakeTimelineReferencesPublic(UBlueprint* BP,const TCHAR* TimelineName,bool& bChanged)
	{
		const FString TemplateName=FString(TimelineName)+TEXT("_Template");
		auto MakePublic=[&bChanged](UObject* Object)
		{
			if (Object && !Object->HasAnyFlags(RF_Public))
			{
				Object->SetFlags(RF_Public);
				bChanged=true;
			}
		};
		auto FixTemplate=[&](UTimelineTemplate* Template)
		{
			if (!Template) return;
			MakePublic(Template);
			for (const FTTFloatTrack& Track:Template->FloatTracks)
			{
				if (Track.CurveFloat && Track.CurveFloat->GetOutermost()==BP->GetOutermost())
					MakePublic(Track.CurveFloat);
			}
		};
		for (UTimelineTemplate* Template:BP->Timelines)
			if (Template && Template->GetName()==TemplateName) FixTemplate(Template);
		auto* Generated=BP->GeneratedClass ? FindObject<UTimelineTemplate>(BP->GeneratedClass,*TemplateName) : nullptr;
		if (!Generated)
		{
			++Failures;
			UE_LOG(LogPBLabGen,Error,TEXT("Missing compiled timeline template %s in %s"),*TemplateName,*BP->GetPathName());
			return false;
		}
		FixTemplate(Generated);
		return true;
	}
	bool Compile(UBlueprint* BP)
	{
		FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(BP);
		FKismetEditorUtilities::CompileBlueprint(BP);
		if (BP->Status == BS_Error || !BP->GeneratedClass)
		{
			++Failures;
			UE_LOG(LogPBLabGen,Error,TEXT("Blueprint did not compile: %s"),*BP->GetPathName());
			return false;
		}
		return true;
	}
	template<typename T> T* NewAsset(const TCHAR* Name)
	{
		if (auto* A = ExistingTyped<T>(Name)) return A;
		if (!CanCreate(Name)) return nullptr;
		T* A = NewObject<T>(CreatePackage(*PackagePath(Name)),FName(Name),RF_Public|RF_Standalone|RF_Transactional);
		FAssetRegistryModule::AssetCreated(A);
		return A;
	}
	UBlueprint* ExistingBP(const TCHAR* Name,UClass* Parent,EBlueprintType Type=BPTYPE_Normal)
	{
		auto* BP=ExistingTyped<UBlueprint>(Name);
		if (!BP) return nullptr;
		if (BP->BlueprintType!=Type || !BP->GeneratedClass || BP->Status==BS_Error
			|| (Parent && !BP->GeneratedClass->IsChildOf(Parent)))
		{
			++Failures;
			UE_LOG(LogPBLabGen,Error,TEXT("Existing Blueprint is incompatible or invalid: %s; not overwriting"),*PackagePath(Name));
			return nullptr;
		}
		return BP;
	}
	bool RepairTimelineAsset(const TCHAR* Name,const TCHAR* TimelineName,UClass* Parent)
	{
		auto* BP=ExistingBP(Name,Parent);
		if (!BP) return false;
		bool bChanged=false;
		if (!MakeTimelineReferencesPublic(BP,TimelineName,bChanged)) return false;
		if (bChanged) return Save(BP);
		UE_LOG(LogPBLabGen,Display,TEXT("Timeline references already public: %s"),*BP->GetPathName());
		return true;
	}
	UBlueprint* NewBP(const TCHAR* Name,UClass* Parent,EBlueprintType Type=BPTYPE_Normal)
	{
		UPackage* P = CreatePackage(*PackagePath(Name));
		auto* BP = FKismetEditorUtilities::CreateBlueprint(Parent,P,FName(Name),Type,
			UBlueprint::StaticClass(),UBlueprintGeneratedClass::StaticClass(),FName(TEXT("PBGenerateLabs")));
		if (BP) FAssetRegistryModule::AssetCreated(BP);
		else ++Failures;
		return BP;
	}
	template<typename T, typename Init>
	T* Node(UEdGraph* Graph,int32 X,int32 Y,Init Initialize)
	{
		FGraphNodeCreator<T> Creator(*Graph);
		T* N = Creator.CreateNode();
		N->NodePosX=X; N->NodePosY=Y;
		Initialize(N);
		Creator.Finalize();
		return N;
	}
	template<typename T> T* Node(UEdGraph* Graph,int32 X,int32 Y)
	{
		return Node<T>(Graph,X,Y,[](T*){});
	}
	UEdGraphPin* Pin(UEdGraphNode* N,EEdGraphPinDirection D)
	{
		if (N) for (UEdGraphPin* P : N->Pins) if (P && P->Direction==D) return P;
		return nullptr;
	}
	bool Connect(UEdGraph* G,UEdGraphPin* A,UEdGraphPin* B,const TCHAR* Context=TEXT("graph connection"))
	{
		if (!A || !B || !G->GetSchema()->TryCreateConnection(A,B))
		{
			++Failures;
			auto Describe=[](UEdGraphPin* P)->FString
			{
				if (!P) return TEXT("<missing pin>");
				return FString::Printf(TEXT("%s.%s (%s/%s)"),*P->GetOwningNode()->GetName(),
					*P->PinName.ToString(),*P->PinType.PinCategory.ToString(),*P->PinType.PinSubCategory.ToString());
			};
			const FString Reason=A&&B?G->GetSchema()->CanCreateConnection(A,B).Message.ToString():TEXT("A required pin does not exist");
			UE_LOG(LogPBLabGen,Error,TEXT("Cannot connect graph pins in %s [%s]: %s -> %s; %s"),
				*G->GetPathName(),Context,*Describe(A),*Describe(B),*Reason);
			return false;
		}
		return true;
	}
	UK2Node_CallFunction* Call(UEdGraph* G,UClass* Owner,FName Name,int32 X,int32 Y)
	{
		UFunction* F = Owner->FindFunctionByName(Name);
		if (!F) { ++Failures; return nullptr; }
		return Node<UK2Node_CallFunction>(G,X,Y,[F](auto* N){ N->SetFromFunction(F); });
	}
	UK2Node_CallFunction* PrintHello(UEdGraph* G,int32 X,int32 Y)
	{
		auto* N=Call(G,UKismetSystemLibrary::StaticClass(),TEXT("PrintString"),X,Y);
		if (N) if (auto* P=N->FindPin(TEXT("InString"))) P->DefaultValue=TEXT("Hello");
		return N;
	}
	UK2Node_Event* Event(UEdGraph* G,UClass* Owner,FName Name,int32 X,int32 Y)
	{
		// Remove only the new asset's unconnected auto-generated event of the same name.
		for (int32 I=G->Nodes.Num()-1; I>=0; --I)
			if (auto* E=Cast<UK2Node_Event>(G->Nodes[I]); E && E->EventReference.GetMemberName()==Name)
			{
				bool Linked=false;
				for (auto* P:E->Pins) if (P && !P->LinkedTo.IsEmpty()) Linked=true;
				if (!Linked) E->DestroyNode();
				else return E;
			}
		return Node<UK2Node_Event>(G,X,Y,[Owner,Name](auto* E){
			E->EventReference.SetExternalMember(Name,Owner);
			E->bOverrideFunction=true;
		});
	}
	UEdGraphPin* Exec(UEdGraphNode* N)
	{
		return N?N->FindPin(UEdGraphSchema_K2::PN_Execute):nullptr;
	}
	UEdGraphPin* Then(UEdGraphNode* N)
	{
		return N?N->FindPin(UEdGraphSchema_K2::PN_Then):nullptr;
	}
	UBlueprint* MakePulsar(const TCHAR* Name,int32 Mode,bool bLiteralTimeline)
	{
		if (auto* BP=ExistingBP(Name,APBLabPulsar::StaticClass())) return BP;
		if (!CanCreate(Name)) return nullptr;
		auto* BP=NewBP(Name,APBLabPulsar::StaticClass());
		if (!BP || BP->UbergraphPages.IsEmpty()) { ++Failures; return nullptr; }
		UEdGraph* G=BP->UbergraphPages[0];
		const int32 Before=Failures;
		auto* Begin=Event(G,AActor::StaticClass(),TEXT("ReceiveBeginPlay"),0,0);
		auto* Print=PrintHello(G,260,0);
		Connect(G,Then(Begin),Exec(Print));
		auto* Custom=Node<UK2Node_CustomEvent>(G,0,350,[](auto* E){ E->CustomFunctionName=TEXT("StartLabEffect"); });
		if (bLiteralTimeline)
		{
			auto* Template=FBlueprintEditorUtils::AddNewTimeline(BP,TEXT("LightTimeline"));
			if (!Template) { ++Failures; return nullptr; }
			Template->SetFlags(RF_Public);
			Template->TimelineLength=10.f;
			Template->LengthMode=TL_TimelineLength;
			FTTFloatTrack Track;
			Track.SetTrackName(TEXT("Intensity"),Template);
			Track.CurveFloat=NewObject<UCurveFloat>(Template,TEXT("IntensityCurve"),RF_Public|RF_Transactional);
			auto& C=Track.CurveFloat->FloatCurve;
			const FKeyHandle A=C.AddKey(0,0),B=C.AddKey(10,5000);
			C.SetKeyInterpMode(A,RCIM_Cubic); C.SetKeyTangentMode(A,RCTM_Auto);
			C.SetKeyInterpMode(B,RCIM_Cubic); C.SetKeyTangentMode(B,RCTM_Auto);
			// Timeline nodes allocate visible output pins using the display-track order.
			const int32 TrackIndex=Template->FloatTracks.Add(Track);
			Template->AddDisplayTrack(FTTTrackId(FTTTrackBase::TT_FloatInterp,TrackIndex));
			auto* T=Node<UK2Node_Timeline>(G,600,0,[Template](auto* N){ N->TimelineName=TEXT("LightTimeline"); N->TimelineGuid=Template->TimelineGuid; });
			if (!T->FindPin(TEXT("Intensity"),EGPD_Output)) T->ReconstructNode();
			auto* Intensity=Call(G,APBLabPulsar::StaticClass(),TEXT("SetLabIntensity"),950,0);
			Connect(G,Then(Print),T->GetPlayFromStartPin());
			Connect(G,Then(Custom),T->GetPlayFromStartPin());
			Connect(G,T->GetUpdatePin(),Exec(Intensity));
			// Use the exported UEdGraphNode API: GetTrackPin is not exported by installed UE 5.8.4.
			Connect(G,T->FindPin(FName(TEXT("Intensity")), EGPD_Output),Intensity?Intensity->FindPin(TEXT("Intensity")):nullptr,TEXT("LightTimeline.Intensity -> SetLabIntensity.Intensity"));
		}
		else
		{
			auto* Start=Call(G,APBLabPulsar::StaticClass(),TEXT("StartEffect"),600,0);
			Connect(G,Then(Print),Exec(Start));
			Connect(G,Then(Custom),Exec(Start));
		}
		auto* Random=Node<UK2Node_CustomEvent>(G,0,600,[](auto* E){ E->CustomFunctionName=TEXT("RandomizeLabColor"); });
		auto* RandomCall=Call(G,APBLabPulsar::StaticClass(),TEXT("SetRandomColor"),300,600);
		Connect(G,Then(Random),Exec(RandomCall));
		if (Failures!=Before || !Compile(BP)) return nullptr;
		auto* CDO=Cast<APBLabPulsar>(BP->GeneratedClass->GetDefaultObject());
		CDO->bAutoStart=false; // generated BeginPlay owns startup
		CDO->Mode=static_cast<EPBLabPulsarMode>(Mode);
		bool bChanged=false;
		if (bLiteralTimeline && !MakeTimelineReferencesPublic(BP,TEXT("LightTimeline"),bChanged)) return nullptr;
		return Save(BP) ? BP : nullptr;
	}
	UBlueprint* MakeChild(const TCHAR* Name,UClass* Parent,TFunctionRef<void(UObject*)> Defaults)
	{
		if (auto* BP=ExistingBP(Name,Parent)) return BP;
		if (!CanCreate(Name)||!Parent) return nullptr;
		auto* BP=NewBP(Name,Parent);
		if (!BP || !Compile(BP)) return nullptr;
		Defaults(BP->GeneratedClass->GetDefaultObject());
		return Save(BP) ? BP : nullptr;
	}
	UBlueprint* MakeTickExample()
	{
		const TCHAR* Name=TEXT("BP_LabTickExample");
		if (auto* BP=ExistingBP(Name,APBLabPulsar::StaticClass())) return BP;
		if (!CanCreate(Name)) return nullptr;
		auto* BP=NewBP(Name,APBLabPulsar::StaticClass());
		if (!BP||BP->UbergraphPages.IsEmpty()) {++Failures;return nullptr;}
		UEdGraph* G=BP->UbergraphPages[0];
		const int32 Before=Failures;
		auto* Begin=Event(G,AActor::StaticClass(),TEXT("ReceiveBeginPlay"),0,0);
		auto* Enable=Call(G,APBLabPulsar::StaticClass(),TEXT("EnableLabTick"),300,0);
		if (Enable) if (auto* P=Enable->FindPin(TEXT("bEnabled"))) P->DefaultValue=TEXT("true");
		Connect(G,Then(Begin),Exec(Enable));
		auto* Tick=Event(G,AActor::StaticClass(),TEXT("ReceiveTick"),0,300);
		auto* Print=PrintHello(G,300,300);
		Connect(G,Then(Tick),Exec(Print));
		if (Before!=Failures||!Compile(BP)) return nullptr;
		CastChecked<APBLabPulsar>(BP->GeneratedClass->GetDefaultObject())->bAutoStart=false;
		return Save(BP) ? BP : nullptr;
	}
	UBlueprint* MakeInterface()
	{
		const TCHAR* Name=TEXT("BPI_LabActivateObject");
		if (auto* BP=ExistingBP(Name,UInterface::StaticClass(),BPTYPE_Interface)) return BP;
		if (!CanCreate(Name)) return nullptr;
		auto* BP=NewBP(Name,UInterface::StaticClass(),BPTYPE_Interface);
		if (!BP) return nullptr;
		auto* G=FBlueprintEditorUtils::CreateNewGraph(BP,TEXT("ActivateLabObject"),UEdGraph::StaticClass(),UEdGraphSchema_K2::StaticClass());
		FBlueprintEditorUtils::AddFunctionGraph<UClass>(BP,G,true,nullptr);
		if (!Compile(BP)) return nullptr;
		return Save(BP) ? BP : nullptr;
	}
	UBlueprint* MakeChestTimeline(UBlueprint* Interface)
	{
		const TCHAR* Name=TEXT("BP_LabChestTimeline");
		if (auto* BP=ExistingBP(Name,APBLabChest::StaticClass())) return BP;
		if (!CanCreate(Name)||!Interface||!Interface->GeneratedClass) return nullptr;
		auto* BP=NewBP(Name,APBLabChest::StaticClass());
		if (!BP||BP->UbergraphPages.IsEmpty()) {++Failures;return nullptr;}
		const int32 Before=Failures;
		if (!FBlueprintEditorUtils::ImplementNewInterface(BP,Interface->GeneratedClass->GetClassPathName()))
		{++Failures;return nullptr;}
		auto* G=BP->UbergraphPages[0].Get();
		auto* Activate=Event(G,Interface->GeneratedClass,TEXT("ActivateLabObject"),0,350);
		auto* Open=Call(G,APBLabChest::StaticClass(),TEXT("Open"),300,350);
		Connect(G,Then(Activate),Exec(Open));
		auto* Animate=Event(G,APBLabChest::StaticClass(),TEXT("AnimateLid"),0,0);
		auto* Branch=Node<UK2Node_IfThenElse>(G,300,0);
		Connect(G,Then(Animate),Exec(Branch));
		Connect(G,Animate->FindPin(TEXT("bOpen")),Branch->FindPin(TEXT("Condition")));
		auto* Template=FBlueprintEditorUtils::AddNewTimeline(BP,TEXT("LidTimeline"));
		if (!Template) {++Failures;return nullptr;}
		Template->SetFlags(RF_Public);
		Template->TimelineLength=1.f;
		Template->LengthMode=TL_TimelineLength;
		FTTFloatTrack Track;
		Track.SetTrackName(TEXT("Alpha"),Template);
		Track.CurveFloat=NewObject<UCurveFloat>(Template,TEXT("LidCurve"),RF_Public|RF_Transactional);
		Track.CurveFloat->FloatCurve.AddKey(0,0);
		Track.CurveFloat->FloatCurve.AddKey(1,1);
		// Timeline nodes allocate visible output pins using the display-track order.
		const int32 TrackIndex=Template->FloatTracks.Add(Track);
		Template->AddDisplayTrack(FTTTrackId(FTTTrackBase::TT_FloatInterp,TrackIndex));
		auto* Timeline=Node<UK2Node_Timeline>(G,600,0,[Template](auto* N){N->TimelineName=TEXT("LidTimeline");N->TimelineGuid=Template->TimelineGuid;});
		if (!Timeline->FindPin(TEXT("Alpha"),EGPD_Output)) Timeline->ReconstructNode();
		Connect(G,Branch->FindPin(UEdGraphSchema_K2::PN_Then),Timeline->GetPlayPin());
		Connect(G,Branch->FindPin(UEdGraphSchema_K2::PN_Else),Timeline->GetReversePin());
		auto* Set=Call(G,APBLabChest::StaticClass(),TEXT("SetLidAlpha"),950,0);
		Connect(G,Timeline->GetUpdatePin(),Exec(Set));
		Connect(G,Timeline->FindPin(FName(TEXT("Alpha")), EGPD_Output),Set?Set->FindPin(TEXT("Value")):nullptr,TEXT("LidTimeline.Alpha -> SetLidAlpha.Value"));
		auto* Finish=Call(G,APBLabChest::StaticClass(),TEXT("CompleteLidAnimation"),950,240);
		Connect(G,Timeline->GetFinishedPin(),Exec(Finish));
		if (Before!=Failures||!Compile(BP)) return nullptr;
		bool bChanged=false;
		if (!MakeTimelineReferencesPublic(BP,TEXT("LidTimeline"),bChanged)) return nullptr;
		return Save(BP) ? BP : nullptr;
	}
	UTexture2D* MakeTexture(const TCHAR* Name,int32 Kind)
	{
		if (auto* T=ExistingTyped<UTexture2D>(Name)) return T;
		if (!CanCreate(Name)) return nullptr;
		auto* T=NewAsset<UTexture2D>(Name);
		if (!T) return nullptr;
		constexpr int32 Size=64;
		TArray<FColor> Pixels;
		Pixels.SetNumUninitialized(Size*Size);
		for (int32 Y=0;Y<Size;++Y) for(int32 X=0;X<Size;++X)
		{
			const float U=X*2.f*PI/16.f, V=Y*2.f*PI/16.f;
			const float Height=0.5f+0.2f*FMath::Sin(U)*FMath::Cos(V);
			if (Kind==1)
			{
				const FVector N=FVector(-0.2f*FMath::Cos(U)*FMath::Cos(V),0.2f*FMath::Sin(U)*FMath::Sin(V),1).GetSafeNormal();
				Pixels[Y*Size+X]=FColor(FMath::RoundToInt((N.X*0.5+0.5)*255),FMath::RoundToInt((N.Y*0.5+0.5)*255),FMath::RoundToInt((N.Z*0.5+0.5)*255),255);
			}
			else if (Kind==2)
			{
				const uint8 H=FMath::RoundToInt(Height*255.f);
				Pixels[Y*Size+X]=FColor(H,H,H,255);
			}
			else Pixels[Y*Size+X]=FColor(100+FMath::RoundToInt(Height*100),60+FMath::RoundToInt(Height*70),35+FMath::RoundToInt(Height*50),255);
		}
		T->Source.Init(Size,Size,1,1,TSF_BGRA8,reinterpret_cast<const uint8*>(Pixels.GetData()));
		T->SRGB=Kind==0;
		T->CompressionSettings=Kind==1?TC_Normalmap:Kind==2?TC_Grayscale:TC_Default;
		T->PostEditChange();
		return Save(T) ? T : nullptr;
	}
	UMaterial* MakePBR()
	{
		const TCHAR* Name=TEXT("M_LabPBR");
		if (auto* M=ExistingTyped<UMaterial>(Name)) return M;
		if (!CanCreate(Name)) return nullptr;
		auto* Albedo=MakeTexture(TEXT("T_LabAlbedo"),0);
		auto* Normal=MakeTexture(TEXT("T_LabNormal"),1);
		auto* Height=MakeTexture(TEXT("T_LabDisplacement"),2);
		if (!Albedo||!Normal||!Height) return nullptr;
		auto* M=NewAsset<UMaterial>(Name);
		if (!M) return nullptr;
		auto Texture=[&](UTexture2D* Tex,const TCHAR* Param,EMaterialSamplerType Type,EMaterialProperty Property,int32 Y,const TCHAR* Output)
		{
			auto* E=Cast<UMaterialExpressionTextureSampleParameter2D>(UMaterialEditingLibrary::CreateMaterialExpression(M,UMaterialExpressionTextureSampleParameter2D::StaticClass(),-500,Y));
			if (!E) {++Failures;return;}
			E->Texture=Tex; E->ParameterName=FName(Param); E->SamplerType=Type;
			if (!UMaterialEditingLibrary::ConnectMaterialProperty(E,Output,Property)) ++Failures;
		};
		const int32 Before=Failures;
		Texture(Albedo,TEXT("AlbedoMap"),SAMPLERTYPE_Color,MP_BaseColor,-200,TEXT("RGB"));
		Texture(Normal,TEXT("NormalMap"),SAMPLERTYPE_Normal,MP_Normal,50,TEXT("RGB"));
		Texture(Height,TEXT("DisplacementMap"),SAMPLERTYPE_Grayscale,MP_Displacement,300,TEXT("R"));
		auto* Rough=Cast<UMaterialExpressionScalarParameter>(UMaterialEditingLibrary::CreateMaterialExpression(M,UMaterialExpressionScalarParameter::StaticClass(),-500,550));
		auto* Metal=Cast<UMaterialExpressionScalarParameter>(UMaterialEditingLibrary::CreateMaterialExpression(M,UMaterialExpressionScalarParameter::StaticClass(),-500,680));
		if (!Rough||!Metal) {++Failures;return nullptr;}
		Rough->ParameterName=TEXT("Roughness"); Rough->DefaultValue=0.7f;
		Metal->ParameterName=TEXT("Metallic"); Metal->DefaultValue=0.f;
		if (!UMaterialEditingLibrary::ConnectMaterialProperty(Rough,TEXT(""),MP_Roughness)) ++Failures;
		if (!UMaterialEditingLibrary::ConnectMaterialProperty(Metal,TEXT(""),MP_Metallic)) ++Failures;
		if (Before!=Failures) return nullptr;
		UMaterialEditingLibrary::RecompileMaterial(M);
		return Save(M) ? M : nullptr;
	}
	UMaterialInstanceConstant* MakeMaterials()
	{
		UMaterial* M=ExistingTyped<UMaterial>(TEXT("M_LabMaster"));
		if (!M && CanCreate(TEXT("M_LabMaster")))
		{
			M=NewAsset<UMaterial>(TEXT("M_LabMaster"));
			if (!M) return nullptr;
			auto* Color=Cast<UMaterialExpressionVectorParameter>(UMaterialEditingLibrary::CreateMaterialExpression(M,UMaterialExpressionVectorParameter::StaticClass(),-400,-120));
			auto* Metal=Cast<UMaterialExpressionScalarParameter>(UMaterialEditingLibrary::CreateMaterialExpression(M,UMaterialExpressionScalarParameter::StaticClass(),-400,80));
			auto* Rough=Cast<UMaterialExpressionScalarParameter>(UMaterialEditingLibrary::CreateMaterialExpression(M,UMaterialExpressionScalarParameter::StaticClass(),-400,240));
			if (!Color||!Metal||!Rough) { ++Failures; return nullptr; }
			Color->ParameterName=TEXT("BaseColor"); Color->DefaultValue=FLinearColor(0.12f,0.3f,0.7f,1.f);
			Metal->ParameterName=TEXT("Metallic"); Metal->DefaultValue=0.1f;
			Rough->ParameterName=TEXT("Roughness"); Rough->DefaultValue=0.55f;
			if (!UMaterialEditingLibrary::ConnectMaterialProperty(Color,TEXT(""),MP_BaseColor)
				|| !UMaterialEditingLibrary::ConnectMaterialProperty(Metal,TEXT(""),MP_Metallic)
				|| !UMaterialEditingLibrary::ConnectMaterialProperty(Rough,TEXT(""),MP_Roughness))
				{ ++Failures; return nullptr; }
			UMaterialEditingLibrary::RecompileMaterial(M);
			if (!Save(M)) return nullptr;
		}
		if (!M) return nullptr;
		auto* MI=ExistingTyped<UMaterialInstanceConstant>(TEXT("MI_LabCone"));
		if (!MI && CanCreate(TEXT("MI_LabCone")))
		{
			MI=NewAsset<UMaterialInstanceConstant>(TEXT("MI_LabCone"));
			if (!MI) return nullptr;
			UMaterialEditingLibrary::SetMaterialInstanceParent(MI,M);
			UMaterialEditingLibrary::SetMaterialInstanceVectorParameterValue(MI,TEXT("BaseColor"),FLinearColor(0.8f,0.25f,0.08f,1.f));
			UMaterialEditingLibrary::SetMaterialInstanceScalarParameterValue(MI,TEXT("Roughness"),0.35f);
			UMaterialEditingLibrary::SetMaterialInstanceScalarParameterValue(MI,TEXT("Metallic"),0.2f);
			UMaterialEditingLibrary::UpdateMaterialInstance(MI);
			if (!Save(MI)) return nullptr;
		}
		return MI;
	}
	// Access editor-only graph members by reflection, avoiding reliance on private field visibility.
	UEdGraph* GraphProperty(UObject* Object,FName Name)
	{
		if (auto* P=FindFProperty<FObjectPropertyBase>(Object->GetClass(),Name))
			return Cast<UEdGraph>(P->GetObjectPropertyValue_InContainer(Object));
		return nullptr;
	}
	template<typename T> T* FindNode(UEdGraph* G)
	{
		if (G) for (UEdGraphNode* N:G->Nodes) if (auto* Result=Cast<T>(N)) return Result;
		return nullptr;
	}
	UAnimBlueprint* MakeAnimation()
	{
		const TCHAR* Name=TEXT("ABP_LabLocomotion");
		if (auto* ABP=ExistingTyped<UAnimBlueprint>(Name))
		{
			if (ABP->GeneratedClass && ABP->Status!=BS_Error &&
				ABP->GeneratedClass->IsChildOf(UPBLabAnimInstance::StaticClass())) return ABP;
			++Failures;
			UE_LOG(LogPBLabGen,Error,TEXT("Invalid existing animation Blueprint: %s"),*PackagePath(Name));
			return nullptr;
		}
		if (!CanCreate(Name)) return nullptr;
		const FString Base=TEXT("/Game/jRPGTemplate/Demo/Mannequin/");
		auto* Skeleton=LoadObject<USkeleton>(nullptr,*(Base+TEXT("Character/Mesh/UE4_Mannequin_Skeleton.UE4_Mannequin_Skeleton")));
		auto* Idle=LoadObject<UAnimSequence>(nullptr,*(Base+TEXT("Animations/ThirdPersonIdle.ThirdPersonIdle")));
		auto* Run=LoadObject<UAnimSequence>(nullptr,*(Base+TEXT("Animations/ThirdPersonRun.ThirdPersonRun")));
		if (!Skeleton||!Idle||!Run||Idle->GetSkeleton()!=Skeleton||Run->GetSkeleton()!=Skeleton)
		{ ++Failures; UE_LOG(LogPBLabGen,Error,TEXT("Missing or incompatible UE4 mannequin animation assets")); return nullptr; }
		auto* Factory=NewObject<UAnimBlueprintFactory>();
		Factory->TargetSkeleton=Skeleton;
		Factory->ParentClass=UPBLabAnimInstance::StaticClass();
		auto& Tools=FModuleManager::LoadModuleChecked<FAssetToolsModule>("AssetTools").Get();
		auto* BP=Cast<UAnimBlueprint>(Tools.CreateAsset(Name,Folder,UAnimBlueprint::StaticClass(),Factory));
		if (!BP) { ++Failures; return nullptr; }
		UEdGraph* G=nullptr;
		for (UEdGraph* Candidate:BP->FunctionGraphs) if (Candidate && FindNode<UAnimGraphNode_Root>(Candidate)) { G=Candidate; break; }
		if (!G) { ++Failures; return nullptr; }
		const int32 Before=Failures;
		auto* Root=FindNode<UAnimGraphNode_Root>(G);
		auto* Machine=Node<UAnimGraphNode_StateMachine>(G,-400,0);
		Connect(G,Pin(Machine,EGPD_Output),Pin(Root,EGPD_Input));
		auto* SM=GraphProperty(Machine,TEXT("EditorStateMachineGraph"));
		if (!SM) { ++Failures; return nullptr; }
		auto* Entry=FindNode<UAnimStateEntryNode>(SM);
		auto* IdleState=Node<UAnimStateNode>(SM,200,0);
		auto* RunState=Node<UAnimStateNode>(SM,550,0);
		auto BuildPose=[&](UAnimStateNode* State,UAnimSequence* Sequence,const TCHAR* StateName)
		{
			auto* StateGraph=GraphProperty(State,TEXT("BoundGraph"));
			if (!StateGraph) { ++Failures; return; }
			FBlueprintEditorUtils::RenameGraph(StateGraph,StateName);
			auto* Result=FindNode<UAnimGraphNode_StateResult>(StateGraph);
			auto* Player=Node<UAnimGraphNode_SequencePlayer>(StateGraph,-300,0);
			Player->SetAnimationAsset(Sequence);
			Player->ReconstructNode();
			Connect(StateGraph,Pin(Player,EGPD_Output),Pin(Result,EGPD_Input));
		};
		BuildPose(IdleState,Idle,TEXT("Idle"));
		BuildPose(RunState,Run,TEXT("Running"));
		Connect(SM,Pin(Entry,EGPD_Output),Pin(IdleState,EGPD_Input));
		auto Transition=[&](UAnimStateNode* From,UAnimStateNode* To,FName Condition)
		{
			TSet<UEdGraphNode*> Old;
			for (UEdGraphNode* N:SM->Nodes) Old.Add(N);
			if (!Connect(SM,Pin(From,EGPD_Output),Pin(To,EGPD_Input))) return;
			UAnimStateTransitionNode* New=nullptr;
			for (UEdGraphNode* N:SM->Nodes) if (!Old.Contains(N)) if (auto* T=Cast<UAnimStateTransitionNode>(N)) { New=T; break; }
			auto* Rule=New?GraphProperty(New,TEXT("BoundGraph")):nullptr;
			if (!Rule) { ++Failures; return; }
			auto* Result=FindNode<UAnimGraphNode_TransitionResult>(Rule);
			auto* Get=Node<UK2Node_VariableGet>(Rule,-250,0,[Condition](auto* N){N->VariableReference.SetSelfMember(Condition);});
			Connect(Rule,Get->FindPin(Condition),Pin(Result,EGPD_Input));
		};
		Transition(IdleState,RunState,TEXT("bRunning"));
		Transition(RunState,IdleState,TEXT("bIdle"));
		if (Before!=Failures || !Compile(BP)) return nullptr;
		return Save(BP) ? BP : nullptr;
	}
	UBlackboardData* MakeBlackboard()
	{
		const TCHAR* Name=TEXT("BB_LabAI");
		if (auto* BB=ExistingTyped<UBlackboardData>(Name)) return BB;
		if (!CanCreate(Name)) return nullptr;
		auto* BB=NewAsset<UBlackboardData>(Name);
		if (!BB) return nullptr;
		FBlackboardEntry Player;
		Player.EntryName=TEXT("PlayerRef");
		auto* ObjectKey=NewObject<UBlackboardKeyType_Object>(BB);
		ObjectKey->BaseClass=AActor::StaticClass();
		Player.KeyType=ObjectKey;
		BB->Keys.Add(Player);
		FBlackboardEntry Patrol;
		Patrol.EntryName=TEXT("PatrolPoint");
		Patrol.KeyType=NewObject<UBlackboardKeyType_Vector>(BB);
		BB->Keys.Add(Patrol);
		BB->PostEditChange();
		return Save(BB) ? BB : nullptr;
	}
	UBehaviorTree* MakeTree(const TCHAR* Name,UBlackboardData* BB,bool bPatrol)
	{
		if (auto* BT=ExistingTyped<UBehaviorTree>(Name)) return BT;
		if (!CanCreate(Name)||!BB) return nullptr;
		auto* BT=NewAsset<UBehaviorTree>(Name);
		if (!BT) return nullptr;
		BT->BlackboardAsset=BB;
		auto* Sequence=NewObject<UBTComposite_Sequence>(BT,NAME_None,RF_Transactional);
		auto* Move=NewObject<UBTTask_MoveTo>(BT,NAME_None,RF_Transactional);
		auto* Wait=NewObject<UBTTask_Wait>(BT,NAME_None,RF_Transactional);
		auto* KeyProp=FindFProperty<FStructProperty>(Move->GetClass(),TEXT("BlackboardKey"));
		if (!KeyProp) { ++Failures; return nullptr; }
		auto* Key=KeyProp->ContainerPtrToValuePtr<FBlackboardKeySelector>(Move);
		Key->SelectedKeyName=bPatrol?TEXT("PatrolPoint"):TEXT("PlayerRef");
		Key->ResolveSelectedKey(*BB);
		// UE 5.8 uses FValueOrBBKey_Float for this property.
		Wait->WaitTime=FValueOrBBKey_Float(5.f);
		auto* Select=bPatrol?NewObject<UPBLabBTSelectPatrol>(BT,NAME_None,RF_Transactional):nullptr;
		BT->RootNode=Sequence;
		if (Select) Sequence->Children.AddDefaulted_GetRef().ChildTask=Select;
		Sequence->Children.AddDefaulted_GetRef().ChildTask=Move;
		Sequence->Children.AddDefaulted_GetRef().ChildTask=Wait;
		// Build an editable editor graph from the actual runtime node instances.
		auto* Graph=NewObject<UBehaviorTreeGraph>(BT,TEXT("Behavior Tree"),RF_Transactional);
		Graph->Schema=UEdGraphSchema_BehaviorTree::StaticClass();
		BT->BTGraph=Graph;
		auto* Root=Node<UBehaviorTreeGraphNode_Root>(Graph,300,0);
		if (auto* BlackboardProperty=FindFProperty<FObjectPropertyBase>(Root->GetClass(),TEXT("BlackboardAsset")))
			BlackboardProperty->SetObjectPropertyValue_InContainer(Root,BB);
		auto* Seq=Node<UBehaviorTreeGraphNode_Composite>(Graph,300,170,[Sequence](auto* N){N->NodeInstance=Sequence;});
		auto AddTask=[&](UBTTaskNode* Task,int32 X)
		{
			auto* N=Node<UBehaviorTreeGraphNode_Task>(Graph,X,340,[Task](auto* Ed){Ed->NodeInstance=Task;});
			auto* Out=Pin(Seq,EGPD_Output); auto* In=Pin(N,EGPD_Input);
			if (Out&&In) Out->MakeLinkTo(In); else ++Failures;
		};
		auto* Out=Pin(Root,EGPD_Output); auto* In=Pin(Seq,EGPD_Input);
		if (Out&&In) Out->MakeLinkTo(In); else { ++Failures; return nullptr; }
		if (Select) AddTask(Select,0);
		AddTask(Move,300);
		AddTask(Wait,600);
		Graph->UpdateAsset(0);
		if (!BT->RootNode || BT->RootNode->Children.Num()!=(bPatrol?3:2))
		{ ++Failures; return nullptr; }
		return Save(BT) ? BT : nullptr;
	}
}

UPBGenerateLabsCommandlet::UPBGenerateLabsCommandlet()
{
	IsClient=false; IsServer=false; IsEditor=true; LogToConsole=true;
}
int32 UPBGenerateLabsCommandlet::Main(const FString& Params)
{
	Failures=0;
	if (FParse::Param(*Params,TEXT("RepairTimelines")))
	{
		const bool bPulsar=RepairTimelineAsset(TEXT("BP_LabPulsarTimeline"),TEXT("LightTimeline"),APBLabPulsar::StaticClass());
		const bool bChest=RepairTimelineAsset(TEXT("BP_LabChestTimeline"),TEXT("LidTimeline"),APBLabChest::StaticClass());
		UE_LOG(LogPBLabGen,Display,TEXT("Timeline repair: %d/2 assets checked; %d failures."),int32(bPulsar)+int32(bChest),Failures);
		return bPulsar && bChest && !Failures ? 0 : 1;
	}
	MakePulsar(TEXT("BP_LabPulsarTimeline"),0,true);
	MakeTickExample();
	MakePulsar(TEXT("BP_LabPulsarFourWaves"),0,false);
	MakePulsar(TEXT("BP_LabPulsarRandomLoop"),1,false);
	MakePulsar(TEXT("BP_LabPulsarRedBlue"),2,false);
	auto* MI=MakeMaterials();
	if (MI) MakeChild(TEXT("BP_LabMaterialDemo"),APBLabMaterialDemo::StaticClass(),[MI](UObject* O){CastChecked<APBLabMaterialDemo>(O)->Surface=MI;});
	if (auto* PBR=MakePBR()) MakeChild(TEXT("BP_LabPBRDemo"),APBLabMaterialDemo::StaticClass(),[PBR](UObject* O){auto* A=CastChecked<APBLabMaterialDemo>(O);A->Surface=PBR;A->bAnimateColor=false;});
	auto* Chest=MakeChild(TEXT("BP_LabChest"),APBLabChest::StaticClass(),[](UObject*){});
	if (Chest) MakeChild(TEXT("BP_LabChestChild"),Chest->GeneratedClass,[](UObject* O){CastChecked<APBLabChest>(O)->OpenAngle=75.f;});
	MakeChestTimeline(MakeInterface());
	MakeChild(TEXT("BP_LabInteractionHub"),APBLabInteractionHub::StaticClass(),[](UObject*){});
	auto* Anim=MakeAnimation();
	auto* BB=MakeBlackboard();
	auto* Patrol=MakeTree(TEXT("BT_LabPatrol"),BB,true);
	auto* Chase=MakeTree(TEXT("BT_LabChase"),BB,false);
	auto AgentDefaults=[Anim](UObject* O,UBehaviorTree* Tree,bool bChase)
	{
		auto* A=CastChecked<APBLabAgent>(O);
		A->BehaviorTree=Tree;
		A->bChasePlayer=bChase;
		A->GetMesh()->SetAnimInstanceClass(Anim->GeneratedClass);
	};
	if (Anim && Anim->GeneratedClass)
	{
		auto MakeAgent=[&](const TCHAR* Name,UBehaviorTree* Tree,bool bChase)
		{
			auto* BP=MakeChild(Name,APBLabAgent::StaticClass(),[&](UObject* O){AgentDefaults(O,Tree,bChase);});
			if (!BP) return;
			const auto* A=Cast<APBLabAgent>(BP->GeneratedClass->GetDefaultObject());
			if (!A || !A->GetMesh() || A->GetMesh()->GetAnimClass()!=Anim->GeneratedClass ||
				A->BehaviorTree.Get()!=Tree || A->bChasePlayer!=bChase)
			{
				++Failures;
				UE_LOG(LogPBLabGen,Error,TEXT("Agent dependencies differ from generated configuration: %s; asset preserved"),*PackagePath(Name));
			}
		};
		MakeAgent(TEXT("BP_LabAgentDirectPatrol"),nullptr,false);
		MakeAgent(TEXT("BP_LabAgentDirectChase"),nullptr,true);
		if (Patrol) MakeAgent(TEXT("BP_LabAgentBTPatrol"),Patrol,false);
		if (Chase) MakeAgent(TEXT("BP_LabAgentBTChase"),Chase,true);
	}
	// Detect omitted dependency outputs and packages that were skipped or failed.
	const TCHAR* Expected[]={
		TEXT("BP_LabPulsarTimeline"),TEXT("BP_LabTickExample"),TEXT("BP_LabPulsarFourWaves"),
		TEXT("BP_LabPulsarRandomLoop"),TEXT("BP_LabPulsarRedBlue"),
		TEXT("M_LabMaster"),TEXT("MI_LabCone"),TEXT("BP_LabMaterialDemo"),
		TEXT("M_LabPBR"),TEXT("T_LabAlbedo"),TEXT("T_LabNormal"),TEXT("T_LabDisplacement"),TEXT("BP_LabPBRDemo"),
		TEXT("BP_LabChest"),TEXT("BP_LabChestChild"),TEXT("BPI_LabActivateObject"),TEXT("BP_LabChestTimeline"),
		TEXT("BP_LabInteractionHub"),TEXT("ABP_LabLocomotion"),TEXT("BB_LabAI"),
		TEXT("BT_LabPatrol"),TEXT("BT_LabChase"),TEXT("BP_LabAgentDirectPatrol"),TEXT("BP_LabAgentDirectChase"),
		TEXT("BP_LabAgentBTPatrol"),TEXT("BP_LabAgentBTChase")
	};
	int32 Present=0;
	for (const TCHAR* Name:Expected)
	{
		if (!FPackageName::DoesPackageExist(PackagePath(Name)))
		{
			++Failures;
			UE_LOG(LogPBLabGen,Error,TEXT("Missing output package: %s"),Name);
		}
		else ++Present;
	}
	UE_LOG(LogPBLabGen,Display,TEXT("Lab generator finished: %d/%d packages, %d failures. Existing packages were not overwritten."),Present,UE_ARRAY_COUNT(Expected),Failures);
	return Failures ? 1 : 0;
}
