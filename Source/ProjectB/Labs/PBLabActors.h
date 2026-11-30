#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Components/TimelineComponent.h"
#include "Animation/AnimInstance.h"
#include "UObject/Interface.h"
#include "PBLabActors.generated.h"

class UPointLightComponent;
class UStaticMeshComponent;
class USphereComponent;
class USceneComponent;
class UCurveFloat;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class APawn;
class APlayerController;
class UInputComponent;

UINTERFACE(BlueprintType)
class PROJECTB_API UPBLabActivatable : public UInterface
{
	GENERATED_BODY()
};

class PROJECTB_API IPBLabActivatable
{
	GENERATED_BODY()
public:
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="Labs|Interaction")
	void ActivateObject(AActor* InstigatorActor);
};

UENUM(BlueprintType)
enum class EPBLabPulsarMode : uint8
{
	FourPulses, RandomColorLoop, RedBlueLoop
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FPBLabActivation, AActor*, InstigatorActor);

UCLASS(Blueprintable)
class PROJECTB_API APBLabPulsar : public AActor, public IPBLabActivatable
{
	GENERATED_BODY()
public:
	APBLabPulsar();
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Labs")
	TObjectPtr<UStaticMeshComponent> Cone;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Labs")
	TObjectPtr<UPointLightComponent> PointLight;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Labs")
	TObjectPtr<USphereComponent> Trigger;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Labs")
	EPBLabPulsarMode Mode = EPBLabPulsarMode::FourPulses;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Labs")
	bool bAutoStart = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Labs")
	bool bRandomizeOnOverlap = true;
	UPROPERTY(BlueprintAssignable, Category="Labs")
	FPBLabActivation OnActivated;

	UFUNCTION(BlueprintCallable, Category="Labs")
	void StartEffect();
	UFUNCTION(BlueprintCallable, Category="Labs")
	void StopEffect();
	UFUNCTION(BlueprintCallable, Category="Labs")
	void SetRandomColor();
	UFUNCTION(BlueprintPure, Category="Labs")
	static FLinearColor AddColors(FLinearColor Color1, FLinearColor Color2);
	UFUNCTION(BlueprintCallable, Category="Labs")
	void PrintLabMessage();
	UFUNCTION(BlueprintCallable, Category="Labs")
	void SetLabIntensity(float Intensity);
	UFUNCTION(BlueprintCallable, Category="Labs")
	void SetLabColor(FLinearColor NewColor);
	UFUNCTION(BlueprintCallable, Category="Labs")
	void EnableLabTick(bool bEnabled);
	virtual void ActivateObject_Implementation(AActor* InstigatorActor) override;
protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
	FTimeline Timeline;
	UPROPERTY(Transient)
	TObjectPtr<UCurveFloat> ActiveCurve;
	FTimerHandle StartTimer;
	UFUNCTION()
	void BeginCurve();
	UFUNCTION()
	void ApplyIntensity(float Intensity);
	UFUNCTION()
	void FinishCurve();
	UFUNCTION()
	void Overlap(UPrimitiveComponent* Overlapped, AActor* Other, UPrimitiveComponent* OtherComp,
		int32 BodyIndex, bool bSweep, const FHitResult& Hit);
	UFUNCTION()
	void HandleWorldInteraction(AActor* InstigatorActor, float Range);
};

UCLASS(Blueprintable)
class PROJECTB_API APBLabChest : public AActor, public IPBLabActivatable
{
	GENERATED_BODY()
public:
	APBLabChest();
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Labs")
	TObjectPtr<UStaticMeshComponent> Base;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Labs")
	TObjectPtr<USceneComponent> Hinge;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Labs")
	TObjectPtr<UStaticMeshComponent> Lid;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Labs")
	TObjectPtr<USphereComponent> Trigger;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Labs")
	float OpenAngle = 105.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Labs", meta=(ClampMin="0.05"))
	float Duration = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Labs")
	bool bOpenOnApproach = true;
	UPROPERTY(BlueprintReadOnly, Category="Labs")
	bool bIsOpen = false;
	UPROPERTY(BlueprintAssignable, Category="Labs")
	FPBLabActivation OnOpened;
	UFUNCTION(BlueprintCallable, Category="Labs")
	virtual void Open(AActor* InstigatorActor);
	UFUNCTION(BlueprintCallable, Category="Labs")
	virtual void Close();
	UFUNCTION(BlueprintNativeEvent, Category="Labs|Interaction")
	void AnimateLid(bool bOpen);
	virtual void AnimateLid_Implementation(bool bOpen);
	UFUNCTION(BlueprintCallable, Category="Labs|Interaction")
	void SetLidAlpha(float Value);
	UFUNCTION(BlueprintCallable, Category="Labs|Interaction")
	void CompleteLidAnimation();
	virtual void ActivateObject_Implementation(AActor* InstigatorActor) override;
protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
	float Alpha = 0.f;
	float Target = 0.f;
	bool bAnimating = false;
	FRotator ClosedRotation;
	TWeakObjectPtr<AActor> LastInstigator;
	UFUNCTION()
	void Overlap(UPrimitiveComponent* Overlapped, AActor* Other, UPrimitiveComponent* OtherComp,
		int32 BodyIndex, bool bSweep, const FHitResult& Hit);
	UFUNCTION()
	void HandleDispatcher(AActor* InstigatorActor, float Range);
};

UCLASS(Blueprintable)
class PROJECTB_API APBLabInteractionHub : public AActor
{
	GENERATED_BODY()
public:
	UPROPERTY(BlueprintAssignable, Category="Labs")
	FPBLabActivation OnInteract;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Labs")
	float Range = 350.f;
	// Optional teaching adapter. Existing input systems can call InteractFrom directly.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Labs")
	bool bBindKeyboard = true;
	UFUNCTION(BlueprintCallable, Category="Labs")
	void Interact();
	UFUNCTION(BlueprintCallable, Category="Labs")
	void InteractFrom(AActor* InstigatorActor);
protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
	TWeakObjectPtr<APlayerController> BoundController;
	FTimerHandle BindTimer;
	TWeakObjectPtr<UInputComponent> BoundInputComponent;
	void RefreshInput();
};

UCLASS(Blueprintable)
class PROJECTB_API APBLabMaterialDemo : public AActor
{
	GENERATED_BODY()
public:
	APBLabMaterialDemo();
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Labs")
	TObjectPtr<UStaticMeshComponent> Mesh;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Labs")
	TObjectPtr<UMaterialInterface> Surface;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Labs", meta=(ClampMin="0.1"))
	float CycleSeconds = 4.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Labs")
	bool bAnimateColor = true;
protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
private:
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> DynamicMaterial;
	float Elapsed = 0.f;
};

UCLASS(Blueprintable, BlueprintType)
class PROJECTB_API UPBLabAnimInstance : public UAnimInstance
{
	GENERATED_BODY()
public:
	UPROPERTY(BlueprintReadOnly, Category="Labs|Animation")
	float Anim_Velocity = 0.f;
	UPROPERTY(BlueprintReadOnly, Category="Labs|Animation")
	bool bRunning = false;
	UPROPERTY(BlueprintReadOnly, Category="Labs|Animation")
	bool bIdle = true;
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;
};
