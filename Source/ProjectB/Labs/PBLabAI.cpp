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
	bUsingTree = false;
	bTreeAttempted = false;
	if (Cast<APBLabAgent>(InPawn)) Schedule(0.1f);
}
void APBLabAIController::OnUnPossess()
{
	GetWorldTimerManager().ClearTimer(NextMoveTimer);
	bUsingTree = true;
	if (GetBrainComponent()) GetBrainComponent()->StopLogic(TEXT("Unpossessed"));
	Super::OnUnPossess();
	bUsingTree = false;
}
bool APBLabAIController::SelectPatrolPoint(FVector& Point)
{
	const auto* Agent = Cast<APBLabAgent>(GetPawn());
	if (!Agent || Agent->PatrolPoints.IsEmpty()) return false;
	for (int32 I=0; I<Agent->PatrolPoints.Num(); ++I)
	{
		const int32 Index = NextIndex % Agent->PatrolPoints.Num();
		NextIndex = (Index+1)%Agent->PatrolPoints.Num();
		if (const auto* Target = Agent->PatrolPoints[Index].Get(); IsValid(Target))
		{
			Point = Target->GetActorLocation();
			return true;
		}
	}
	return false;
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
		APawn* Player = UGameplayStatics::GetPlayerPawn(this,0);
		if (Agent->bChasePlayer && !Player) { Schedule(0.25f); return; }
		bTreeAttempted = true;
		UBlackboardComponent* BB = nullptr;
		if (UseBlackboard(Agent->BehaviorTree->BlackboardAsset,BB) && BB)
		{
			BB->SetValueAsObject(TEXT("PlayerRef"),Player);
			bUsingTree = RunBehaviorTree(Agent->BehaviorTree);
			if (bUsingTree) return;
		}
	}
	bStartingMove = true;
	EPathFollowingRequestResult::Type Result = EPathFollowingRequestResult::Failed;
	if (Agent->bChasePlayer)
	{
		if (APawn* Player = UGameplayStatics::GetPlayerPawn(this,0))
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
