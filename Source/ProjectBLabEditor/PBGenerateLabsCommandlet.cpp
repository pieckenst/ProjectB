#include "PBGenerateLabsCommandlet.h"
#include "Labs/PBLabActors.h"
#include "Labs/PBLabAI.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetToolsModule.h"
#include "Factories/AnimBlueprintFactory.h"
#include "Factories/MaterialFactoryNew.h"
#include "Factories/MaterialInstanceConstantFactoryNew.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Engine/Blueprint.h"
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
#include "BehaviorTreeGraph.h"
#include "BehaviorTreeGraphNode_Root.h"
#include "BehaviorTreeGraphNode_Composite.h"
#include "BehaviorTreeGraphNode_Task.h"
#include "EdGraphSchema_BehaviorTree.h"
#include "UObject/SavePackage.h"
#include "UObject/UnrealType.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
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
		if (auto* A = Existing(Name)) return Cast<T>(A);
		if (!CanCreate(Name)) return nullptr;
		T* A = NewObject<T>(CreatePackage(*PackagePath(Name)),FName(Name),RF_Public|RF_Standalone|RF_Transactional);
		FAssetRegistryModule::AssetCreated(A);
		return A;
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
	bool Connect(UEdGraph* G,UEdGraphPin* A,UEdGraphPin* B)
	{
		if (!A || !B || !G->GetSchema()->TryCreateConnection(A,B))
		{
			++Failures;
			UE_LOG(LogPBLabGen,Error,TEXT("Cannot connect graph pins in %s"),*G->GetName());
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
		if (auto* ExistingBP=Cast<UBlueprint>(Existing(Name))) return ExistingBP;
		if (!CanCreate(Name)) return nullptr;
		auto* BP=NewBP(Name,APBLabPulsar::StaticClass());
		if (!BP || BP->UbergraphPages.IsEmpty()) return nullptr;
		UEdGraph* G=BP->UbergraphPages[0];
		const int32 Before=Failures;
		auto* Begin=Event(G,AActor::StaticClass(),TEXT("ReceiveBeginPlay"),0,0);
		auto* Print=Call(G,APBLabPulsar::StaticClass(),TEXT("PrintLabMessage"),260,0);
		Connect(G,Then(Begin),Exec(Print));
		auto* Custom=Node<UK2Node_CustomEvent>(G,0,350,[](auto* E){ E->CustomFunctionName=TEXT("StartLabEffect"); });
		if (bLiteralTimeline)
		{
			auto* Template=FBlueprintEditorUtils::AddNewTimeline(BP,TEXT("LightTimeline"));
			if (!Template) { ++Failures; return nullptr; }
			Template->TimelineLength=10.f;
			Template->LengthMode=TL_TimelineLength;
			FTTFloatTrack Track;
			Track.SetTrackName(TEXT("Intensity"),Template);
			Track.CurveFloat=NewObject<UCurveFloat>(Template,TEXT("IntensityCurve"),RF_Transactional);
			auto& C=Track.CurveFloat->FloatCurve;
			const FKeyHandle A=C.AddKey(0,0),B=C.AddKey(10,5000);
			C.SetKeyInterpMode(A,RCIM_Cubic); C.SetKeyTangentMode(A,RCTM_Auto);
			C.SetKeyInterpMode(B,RCIM_Cubic); C.SetKeyTangentMode(B,RCTM_Auto);
			Template->FloatTracks.Add(Track);
			auto* T=Node<UK2Node_Timeline>(G,600,0,[](auto* N){ N->TimelineName=TEXT("LightTimeline"); });
			auto* Intensity=Call(G,APBLabPulsar::StaticClass(),TEXT("SetLabIntensity"),950,0);
			Connect(G,Then(Print),T->FindPin(TEXT("PlayFromStart")));
			Connect(G,Then(Custom),T->FindPin(TEXT("PlayFromStart")));
			Connect(G,T->FindPin(TEXT("Update")),Exec(Intensity));
			Connect(G,T->FindPin(TEXT("Intensity")),Intensity?Intensity->FindPin(TEXT("Intensity")):nullptr);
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
		Save(BP);
		return BP;
	}
	UBlueprint* MakeChild(const TCHAR* Name,UClass* Parent,TFunctionRef<void(UObject*)> Defaults)
	{
		if (auto* BP=Cast<UBlueprint>(Existing(Name))) return BP;
		if (!CanCreate(Name)||!Parent) return nullptr;
		auto* BP=NewBP(Name,Parent);
		if (!BP || !Compile(BP)) return nullptr;
		Defaults(BP->GeneratedClass->GetDefaultObject());
		Save(BP);
		return BP;
	}
	UMaterialInstanceConstant* MakeMaterials()
	{
		UMaterial* M=Cast<UMaterial>(Existing(TEXT("M_LabMaster")));
		if (!M && CanCreate(TEXT("M_LabMaster")))
		{
			M=NewAsset<UMaterial>(TEXT("M_LabMaster"));
			if (!M) return nullptr;
			auto* Color=Cast<UMaterialExpressionVectorParameter>(UMaterialEditingLibrary::CreateMaterialExpression(M,UMaterialExpressionVectorParameter::StaticClass(),-400,-120));
			auto* Metal=Cast<UMaterialExpressionScalarParameter>(UMaterialEditingLibrary::CreateMaterialExpression(M,UMaterialExpressionScalarParameter::StaticClass(),-400,80));
			auto* Rough=Cast<UMaterialExpressionScalarParameter>(UMaterialEditingLibrary::CreateMaterialExpression(M,UMaterialExpressionScalarParameter::StaticClass(),-400,240));
			if (!Color||!Metal||!Rough) { ++Failures; return nullptr; }
			Color->ParameterName=TEXT("BaseColor"); Color->DefaultValue=FLinearColor(0.12,0.3,0.7,1);
			Metal->ParameterName=TEXT("Metallic"); Metal->DefaultValue=0.1f;
			Rough->ParameterName=TEXT("Roughness"); Rough->DefaultValue=0.55f;
			if (!UMaterialEditingLibrary::ConnectMaterialProperty(Color,TEXT(""),MP_BaseColor)
				|| !UMaterialEditingLibrary::ConnectMaterialProperty(Metal,TEXT(""),MP_Metallic)
				|| !UMaterialEditingLibrary::ConnectMaterialProperty(Rough,TEXT(""),MP_Roughness))
				{ ++Failures; return nullptr; }
			UMaterialEditingLibrary::RecompileMaterial(M);
			Save(M);
		}
		if (!M) return nullptr;
		auto* MI=Cast<UMaterialInstanceConstant>(Existing(TEXT("MI_LabCone")));
		if (!MI && CanCreate(TEXT("MI_LabCone")))
		{
			MI=NewAsset<UMaterialInstanceConstant>(TEXT("MI_LabCone"));
			if (!MI) return nullptr;
			UMaterialEditingLibrary::SetMaterialInstanceParent(MI,M);
			UMaterialEditingLibrary::SetMaterialInstanceVectorParameterValue(MI,TEXT("BaseColor"),FLinearColor(0.8,0.25,0.08,1));
			UMaterialEditingLibrary::SetMaterialInstanceScalarParameterValue(MI,TEXT("Roughness"),0.35f);
			UMaterialEditingLibrary::SetMaterialInstanceScalarParameterValue(MI,TEXT("Metallic"),0.2f);
			UMaterialEditingLibrary::UpdateMaterialInstance(MI);
			Save(MI);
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
		if (G) for (auto* N:G->Nodes) if (auto* Result=Cast<T>(N)) return Result;
		return nullptr;
	}
	UAnimBlueprint* MakeAnimation()
	{
		const TCHAR* Name=TEXT("ABP_LabLocomotion");
		if (auto* ABP=Cast<UAnimBlueprint>(Existing(Name))) return ABP;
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
		for (auto* Candidate:BP->FunctionGraphs) if (Candidate && FindNode<UAnimGraphNode_Root>(Candidate)) { G=Candidate; break; }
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
			for (auto* N:SM->Nodes) Old.Add(N);
			if (!Connect(SM,Pin(From,EGPD_Output),Pin(To,EGPD_Input))) return;
			UAnimStateTransitionNode* New=nullptr;
			for (auto* N:SM->Nodes) if (!Old.Contains(N)) if (auto* T=Cast<UAnimStateTransitionNode>(N)) { New=T; break; }
			auto* Rule=New?GraphProperty(New,TEXT("BoundGraph")):nullptr;
			if (!Rule) { ++Failures; return; }
			auto* Result=FindNode<UAnimGraphNode_TransitionResult>(Rule);
			auto* Get=Node<UK2Node_VariableGet>(Rule,-250,0,[Condition](auto* N){N->VariableReference.SetSelfMember(Condition);});
			Connect(Rule,Get->FindPin(Condition),Pin(Result,EGPD_Input));
		};
		Transition(IdleState,RunState,TEXT("bRunning"));
		Transition(RunState,IdleState,TEXT("bIdle"));
		if (Before!=Failures || !Compile(BP)) return nullptr;
		Save(BP);
		return BP;
	}
	UBlackboardData* MakeBlackboard()
	{
		const TCHAR* Name=TEXT("BB_LabAI");
		if (auto* BB=Cast<UBlackboardData>(Existing(Name))) return BB;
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
		Save(BB);
		return BB;
	}
	UBehaviorTree* MakeTree(const TCHAR* Name,UBlackboardData* BB,bool bPatrol)
	{
		if (auto* BT=Cast<UBehaviorTree>(Existing(Name))) return BT;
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
		auto* WaitProp=FindFProperty<FStructProperty>(Wait->GetClass(),TEXT("WaitTime"));
		if (!WaitProp || !WaitProp->ImportText_Direct(TEXT("(DefaultValue=5.0)"),WaitProp->ContainerPtrToValuePtr<void>(Wait),Wait,PPF_None))
		{ ++Failures; UE_LOG(LogPBLabGen,Error,TEXT("Could not set BT WaitTime")); return nullptr; }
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
		Save(BT);
		return BT;
	}
}

UPBGenerateLabsCommandlet::UPBGenerateLabsCommandlet()
{
	IsClient=false; IsServer=false; IsEditor=true; LogToConsole=true;
}
int32 UPBGenerateLabsCommandlet::Main(const FString&)
{
	Failures=0;
	MakePulsar(TEXT("BP_LabPulsarTimeline"),0,true);
	MakePulsar(TEXT("BP_LabPulsarFourWaves"),0,false);
	MakePulsar(TEXT("BP_LabPulsarRandomLoop"),1,false);
	MakePulsar(TEXT("BP_LabPulsarRedBlue"),2,false);
	auto* MI=MakeMaterials();
	MakeChild(TEXT("BP_LabMaterialDemo"),APBLabMaterialDemo::StaticClass(),[MI](UObject* O){CastChecked<APBLabMaterialDemo>(O)->Surface=MI;});
	auto* Chest=MakeChild(TEXT("BP_LabChest"),APBLabChest::StaticClass(),[](UObject*){});
	if (Chest) MakeChild(TEXT("BP_LabChestChild"),Chest->GeneratedClass,[](UObject* O){CastChecked<APBLabChest>(O)->OpenAngle=75.f;});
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
		if (Anim && Anim->GeneratedClass) A->GetMesh()->SetAnimInstanceClass(Anim->GeneratedClass);
	};
	MakeChild(TEXT("BP_LabAgentDirectPatrol"),APBLabAgent::StaticClass(),[&](UObject* O){AgentDefaults(O,nullptr,false);});
	MakeChild(TEXT("BP_LabAgentDirectChase"),APBLabAgent::StaticClass(),[&](UObject* O){AgentDefaults(O,nullptr,true);});
	MakeChild(TEXT("BP_LabAgentBTPatrol"),APBLabAgent::StaticClass(),[&](UObject* O){AgentDefaults(O,Patrol,false);});
	MakeChild(TEXT("BP_LabAgentBTChase"),APBLabAgent::StaticClass(),[&](UObject* O){AgentDefaults(O,Chase,true);});
	UE_LOG(LogPBLabGen,Display,TEXT("Lab generator finished: %d failures. Existing packages were not overwritten."),Failures);
	return Failures ? 1 : 0;
}
