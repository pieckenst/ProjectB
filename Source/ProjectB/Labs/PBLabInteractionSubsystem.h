#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "PBLabInteractionSubsystem.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FPBLabWorldInteraction, AActor*, InstigatorActor, float, Range);

/** Per-world interaction bus. No map, GameMode, controller class or required placed hub. */
UCLASS(BlueprintType)
class PROJECTB_API UPBLabInteractionSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()
public:
	virtual bool DoesSupportWorldType(EWorldType::Type WorldType) const override;
	UFUNCTION(BlueprintPure, Category="Labs|Interaction", meta=(WorldContext="WorldContextObject"))
	static UPBLabInteractionSubsystem* GetLabInteraction(const UObject* WorldContextObject);
	UPROPERTY(BlueprintAssignable, Category="Labs|Interaction")
	FPBLabWorldInteraction OnInteract;
	UFUNCTION(BlueprintCallable, Category="Labs|Interaction")
	bool DispatchInteraction(AActor* InstigatorActor, float Range=350.f);
private:
	uint64 DispatchFrame=MAX_uint64;
	TSet<TWeakObjectPtr<AActor>> DispatchedThisFrame;
};
