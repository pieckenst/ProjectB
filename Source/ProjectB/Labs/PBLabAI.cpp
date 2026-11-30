#include "Labs/PBLabAI.h"
#include "BehaviorTree/BehaviorTree.h"
#include "BehaviorTree/BehaviorTreeComponent.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "BrainComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Navigation/PathFollowingComponent.h"
#include "NavigationSystem.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

APBLabAgent::APBLabAgent()
{
	AIControllerClass = APBLabAIController::StaticClass();
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;
	bUseControllerRotationYaw = false;
	GetCharacterMovement()->bOrientRotationToMovement = true;
	GetCharacterMovement()->MaxWalkSpeed = 300.f;
	static ConstructorHelpers::FObjectFinder<USkeletalMesh> Body(
		TEXT("/Game/jRPGTemplate/Demo/Mannequin/Character/Mesh/SK_Mannequin.SK_Mannequin"));
	if (Body.Succeeded())
	{
		GetMesh()->SetSkeletalMesh(Body.Object);
		GetMesh()->SetRelativeLocation(FVector(0,0,-90));
		GetMesh()->SetRelativeRotation(FRotator(0,-90,0));
	}
}
APBLabAIController::APBLabAIController() {}
void APBLabAIController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);
	NextIndex = 0;
	PatrolOrigin = InPawn ? InPawn->GetActorTransform() : FTransform::Identity;
	bUsingTree = false;
	bTreeAttempted = false;
	if (Cast<APBLabAgent>(InPawn)) Schedule(0.1f);
}
void APBLabAIController::OnUnPossess()
{
	GetWorldTimerManager().ClearTimer(NextMoveTimer);
	GetWorldTimerManager().ClearTimer(TargetRefreshTimer);
	bUsingTree = true;
	if (GetBrainComponent()) GetBrainComponent()->StopLogic(TEXT("Unpossessed"));
	Super::OnUnPossess();
	bUsingTree = false;
}
bool APBLabAIController::SelectPatrolPoint(FVector& Point)
{
	const auto* Agent=Cast<APBLabAgent>(GetPawn());
	auto* Nav=FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	if (!Agent || !Nav) return false;
	auto Project=[&](const FVector& Candidate)
	{
		FNavLocation Location;
		if (!Nav->ProjectPointToNavigation(Candidate,Location,FVector(150,150,300))) return false;
		Point=Location.Location;
		return true;
	};
	const int32 Count=Agent->PatrolPoints.Num();
	for (int32 I=0;I<Count;++I)
	{
		const int32 Index=NextIndex++%Count;
		if (const auto* Target=Agent->PatrolPoints[Index].Get(); IsValid(Target) && Target->GetWorld()==GetWorld())
			if (Project(Target->GetActorLocation())) return true;
	}
	if (!Agent->bUseLocalPatrolFallback) return false;
	const int32 LocalCount=Agent->LocalPatrolOffsets.Num();
	for (int32 I=0;I<LocalCount;++I)
	{
		const int32 Index=NextIndex++%LocalCount;
		if (Project(PatrolOrigin.TransformPositionNoScale(Agent->LocalPatrolOffsets[Index]))) return true;
	}
	return false;
}
AActor* APBLabAIController::ResolveChaseTarget() const
{
	const auto* Agent=Cast<APBLabAgent>(GetPawn());
	if (!Agent) return nullptr;
	if (AActor* Explicit=Agent->ExplicitChaseTarget.Get(); IsValid(Explicit) && Explicit->GetWorld()==GetWorld() && Explicit!=Agent)
		return Explicit;
	AActor* Best=nullptr;
	double Distance=TNumericLimits<double>::Max();
	for (auto It=GetWorld()->GetPlayerControllerIterator();It;++It)
	{
		const auto* PC=It->Get();
		APawn* Pawn=PC?PC->GetPawn():nullptr;
		if (!IsValid(Pawn)||Pawn==Agent||Pawn->GetWorld()!=GetWorld()) continue;
		const double D=FVector::DistSquared(Agent->GetActorLocation(),Pawn->GetActorLocation());
		if (D<Distance) {Distance=D;Best=Pawn;}
	}
	return Best;
}
void APBLabAIController::RefreshChaseTarget()
{
	if (bUsingTree)
		if (auto* BB=GetBlackboardComponent())
		{
			AActor* Target=ResolveChaseTarget();
			if (BB->GetValueAsObject(TEXT("PlayerRef"))!=Target)
				BB->SetValueAsObject(TEXT("PlayerRef"),Target);
		}
}
void APBLabAIController::Schedule(float Delay)
{
	if (GetPawn()) GetWorldTimerManager().SetTimer(NextMoveTimer,this,&APBLabAIController::NextMove,FMath::Max(0.05f,Delay),false);
}
void APBLabAIController::NextMove()
{
	const auto* Agent = Cast<APBLabAgent>(GetPawn());
	if (!Agent || bUsingTree) return;
	// AI possession may precede the player pawn's creation. Wait instead of starting
	// a chase tree with a null PlayerRef.
	if (!bTreeAttempted && Agent->BehaviorTree && Agent->BehaviorTree->BlackboardAsset)
	{
		AActor* Player = ResolveChaseTarget();
		if (Agent->bChasePlayer && !Player) { Schedule(0.25f); return; }
		bTreeAttempted = true;
		UBlackboardComponent* BB = nullptr;
		if (UseBlackboard(Agent->BehaviorTree->BlackboardAsset,BB) && BB)
		{
			BB->SetValueAsObject(TEXT("PlayerRef"),Player);
			bUsingTree = RunBehaviorTree(Agent->BehaviorTree);
			if (bUsingTree)
			{
				if (Agent->bChasePlayer) GetWorldTimerManager().SetTimer(TargetRefreshTimer,this,&APBLabAIController::RefreshChaseTarget,0.5f,true);
				return;
			}
		}
	}
	bStartingMove = true;
	EPathFollowingRequestResult::Type Result = EPathFollowingRequestResult::Failed;
	if (Agent->bChasePlayer)
	{
		if (AActor* Player = ResolveChaseTarget())
			Result = MoveToActor(Player,100.f);
	}
	else
	{
		FVector Destination;
		if (SelectPatrolPoint(Destination)) Result = MoveToLocation(Destination,50.f);
	}
	bStartingMove = false;
	if (Result != EPathFollowingRequestResult::RequestSuccessful)
		Schedule(Result == EPathFollowingRequestResult::AlreadyAtGoal ? Agent->WaitSeconds : 1.f);
}
void APBLabAIController::OnMoveCompleted(FAIRequestID ID, const FPathFollowingResult& Result)
{
	Super::OnMoveCompleted(ID,Result);
	if (!bUsingTree && !bStartingMove)
		if (const auto* Agent = Cast<APBLabAgent>(GetPawn()))
			Schedule(Result.IsSuccess() ? Agent->WaitSeconds : 1.f);
}
UPBLabBTSelectPatrol::UPBLabBTSelectPatrol()
{
	NodeName = TEXT("Select next patrol point");
}
EBTNodeResult::Type UPBLabBTSelectPatrol::ExecuteTask(UBehaviorTreeComponent& OwnerComp,uint8*)
{
	auto* Controller = Cast<APBLabAIController>(OwnerComp.GetAIOwner());
	auto* BB = OwnerComp.GetBlackboardComponent();
	FVector Destination;
	if (!Controller || !BB || !Controller->SelectPatrolPoint(Destination)) return EBTNodeResult::Failed;
	BB->SetValueAsVector(TEXT("PatrolPoint"),Destination);
	return EBTNodeResult::Succeeded;
}
