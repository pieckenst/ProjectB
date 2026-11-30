#pragma once

#include "CoreMinimal.h"
#include "AIController.h"
#include "BehaviorTree/BTTaskNode.h"
#include "GameFramework/Character.h"
#include "PBLabAI.generated.h"

class UBehaviorTree;
class UBlackboardComponent;
class APawn;

UCLASS(Blueprintable)
class PROJECTB_API APBLabAgent : public ACharacter
{
	GENERATED_BODY()
public:
	APBLabAgent();
	UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category="Labs|AI")
	TArray<TObjectPtr<AActor>> PatrolPoints;
	// Relative to the agent's initial transform; no level actors are required.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Labs|AI")
	TArray<FVector> LocalPatrolOffsets = {FVector(350,0,0), FVector(350,350,0), FVector(0,350,0), FVector::ZeroVector};
	UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category="Labs|AI")
	TObjectPtr<AActor> ExplicitChaseTarget;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Labs|AI")
	bool bUseLocalPatrolFallback = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Labs|AI")
	bool bChasePlayer = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Labs|AI", meta=(ClampMin="0.1"))
	float WaitSeconds = 5.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Labs|AI")
	TObjectPtr<UBehaviorTree> BehaviorTree;
};

UCLASS(Blueprintable)
class PROJECTB_API APBLabAIController : public AAIController
{
	GENERATED_BODY()
public:
	APBLabAIController();
	UFUNCTION(BlueprintCallable, Category="Labs|AI")
	bool SelectPatrolPoint(FVector& Point);
protected:
	virtual void OnPossess(APawn* InPawn) override;
	virtual void OnUnPossess() override;
	virtual void OnMoveCompleted(FAIRequestID RequestID, const FPathFollowingResult& Result) override;
private:
	int32 NextIndex = 0;
	int32 NextLocalIndex = 0;
	TWeakObjectPtr<AActor> LastChaseTarget;
	bool bUsingTree = false;
	bool bTreeAttempted = false;
	bool bStartingMove = false;
	FTimerHandle NextMoveTimer;
	FTimerHandle TargetRefreshTimer;
	FTransform PatrolOrigin;
	AActor* ResolveChaseTarget() const;
	void RefreshChaseTarget();
	void NextMove();
	void Schedule(float Delay);
};

/** Used by the generated patrol Behavior Tree, not by the fallback direct AI. */
UCLASS()
class PROJECTB_API UPBLabBTSelectPatrol : public UBTTaskNode
{
	GENERATED_BODY()
public:
	UPBLabBTSelectPatrol();
	virtual EBTNodeResult::Type ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) override;
};
