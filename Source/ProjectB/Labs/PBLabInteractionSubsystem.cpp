#include "Labs/PBLabInteractionSubsystem.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "CoreGlobals.h"

bool UPBLabInteractionSubsystem::DoesSupportWorldType(EWorldType::Type Type) const
{
	return Type==EWorldType::Game || Type==EWorldType::PIE || Type==EWorldType::GamePreview;
}
bool UPBLabInteractionSubsystem::DispatchInteraction(AActor* InstigatorActor,float Range)
{
	if (!IsValid(InstigatorActor)||InstigatorActor->GetWorld()!=GetWorld()||GetWorld()->bIsTearingDown
		|| !FMath::IsFinite(Range)||Range<=0.f) return false;
	if (DispatchFrame!=GFrameCounter)
	{
		DispatchFrame=GFrameCounter;
		DispatchedThisFrame.Reset();
	}
	const TWeakObjectPtr<AActor> Key(InstigatorActor);
	if (DispatchedThisFrame.Contains(Key)) return false;
	DispatchedThisFrame.Add(Key);
	OnInteract.Broadcast(InstigatorActor,Range);
	return true;
}
