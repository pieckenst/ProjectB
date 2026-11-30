#include "Labs/PBLabActors.h"
#include "Labs/PBLabInteractionSubsystem.h"
#include "UI/PBMenuSubsystem.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SphereComponent.h"
#include "Components/SceneComponent.h"
#include "Components/InputComponent.h"
#include "Curves/CurveFloat.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"
#include "InputCoreTypes.h"

namespace
{
	bool IsPlayer(AActor* Actor)
	{
		const APawn* Pawn = Cast<APawn>(Actor);
		return Pawn && Pawn->IsPlayerControlled();
	}
	void SetupTrigger(USphereComponent* Sphere, USceneComponent* Parent, float Radius)
	{
		Sphere->SetupAttachment(Parent);
		Sphere->InitSphereRadius(Radius);
		Sphere->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		Sphere->SetCollisionResponseToAllChannels(ECR_Ignore);
		Sphere->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
		Sphere->SetGenerateOverlapEvents(true);
	}
}

APBLabPulsar::APBLabPulsar()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	Cone = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Cone"));
	SetRootComponent(Cone);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> ConeAsset(TEXT("/Engine/BasicShapes/Cone.Cone"));
	if (ConeAsset.Succeeded()) Cone->SetStaticMesh(ConeAsset.Object);
	Cone->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	PointLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("PointLight"));
	PointLight->SetupAttachment(Cone);
	PointLight->SetRelativeLocation(FVector(0,0,100));
	PointLight->SetMobility(EComponentMobility::Movable);
	PointLight->SetIntensity(0.f);
	PointLight->SetLightColor(FLinearColor(0.1f,0.3f,1.f));
	PointLight->SetAttenuationRadius(600.f);
	Trigger = CreateDefaultSubobject<USphereComponent>(TEXT("Trigger"));
	SetupTrigger(Trigger, Cone, 160.f);
}
void APBLabPulsar::BeginPlay()
{
	Super::BeginPlay();
	Trigger->OnComponentBeginOverlap.AddDynamic(this, &APBLabPulsar::Overlap);
	if (auto* S = GetWorld()->GetSubsystem<UPBLabInteractionSubsystem>())
		S->OnInteract.AddUniqueDynamic(this, &APBLabPulsar::HandleWorldInteraction);
	if (bAutoStart) StartEffect();
}
void APBLabPulsar::PrintLabMessage()
{
	UKismetSystemLibrary::PrintString(this, TEXT("Hello - ProjectB laboratory Pulsar"), true, true);
}
FLinearColor APBLabPulsar::AddColors(FLinearColor A, FLinearColor B)
{
	return FLinearColor(A.R+B.R, A.G+B.G, A.B+B.B, A.A+B.A);
}
void APBLabPulsar::SetLabIntensity(float Intensity)
{
	PointLight->SetIntensity(FMath::Max(0.f, Intensity));
}
void APBLabPulsar::EnableLabTick(bool bEnabled)
{
	SetActorTickEnabled(bEnabled);
}
void APBLabPulsar::SetLabColor(FLinearColor NewColor)
{
	PointLight->SetLightColor(NewColor);
}
void APBLabPulsar::SetRandomColor()
{
	PointLight->SetLightColor(FLinearColor(FMath::FRand(),FMath::FRand(),FMath::FRand(),1));
}
void APBLabPulsar::StartEffect()
{
	StopEffect();
	Timeline = FTimeline();
	ActiveCurve = NewObject<UCurveFloat>(this);
	auto& Curve = ActiveCurve->FloatCurve;
	if (Mode == EPBLabPulsarMode::FourPulses)
	{
		for (int32 I=0; I<=8; ++I)
		{
			const FKeyHandle Key = Curve.AddKey(I*1.25f, I%2 ? 10000.f : 0.f);
			Curve.SetKeyInterpMode(Key, RCIM_Cubic);
			Curve.SetKeyTangentMode(Key, RCTM_Auto);
		}
	}
	else if (Mode == EPBLabPulsarMode::RandomColorLoop)
	{
		Curve.AddKey(0,1000); Curve.AddKey(3,10000); Curve.AddKey(6,1000);
	}
	else
	{
		Curve.AddKey(0,0); Curve.AddKey(3,20000); Curve.AddKey(6,0);
		PointLight->SetLightColor(FLinearColor::Red);
	}
	FOnTimelineFloat Update;
	Update.BindUFunction(this, GET_FUNCTION_NAME_CHECKED(APBLabPulsar, ApplyIntensity));
	Timeline.AddInterpFloat(ActiveCurve, Update);
	FOnTimelineEvent Finished;
	Finished.BindUFunction(this, GET_FUNCTION_NAME_CHECKED(APBLabPulsar, FinishCurve));
	Timeline.SetTimelineFinishedFunc(Finished);
	Timeline.SetTimelineLengthMode(TL_LastKeyFrame);
	if (Mode == EPBLabPulsarMode::FourPulses)
		GetWorldTimerManager().SetTimer(StartTimer, this, &APBLabPulsar::BeginCurve, 5.f, false);
	else BeginCurve();
}
void APBLabPulsar::BeginCurve()
{
	SetActorTickEnabled(true);
	Timeline.PlayFromStart();
	ApplyIntensity(ActiveCurve->FloatCurve.Eval(0.f));
}
void APBLabPulsar::ApplyIntensity(float Value)
{
	PointLight->SetIntensity(FMath::Max(0.f,Value));
	if (Mode == EPBLabPulsarMode::RedBlueLoop)
		PointLight->SetLightColor(Timeline.GetPlaybackPosition() < 3.f ? FLinearColor::Red : FLinearColor::Blue);
}
void APBLabPulsar::FinishCurve()
{
	if (Mode == EPBLabPulsarMode::FourPulses)
	{
		PointLight->SetIntensity(0);
		SetActorTickEnabled(false);
	}
	else
	{
		if (Mode == EPBLabPulsarMode::RandomColorLoop) SetRandomColor();
		else PointLight->SetLightColor(FLinearColor::Red);
		Timeline.PlayFromStart();
	}
}
void APBLabPulsar::StopEffect()
{
	GetWorldTimerManager().ClearTimer(StartTimer);
	Timeline.Stop();
	SetActorTickEnabled(false);
	PointLight->SetIntensity(0);
}
void APBLabPulsar::Tick(float Delta)
{
	Super::Tick(Delta);
	Timeline.TickTimeline(Delta);
}
void APBLabPulsar::EndPlay(const EEndPlayReason::Type Reason)
{
	if (auto* S = GetWorld()->GetSubsystem<UPBLabInteractionSubsystem>())
		S->OnInteract.RemoveDynamic(this, &APBLabPulsar::HandleWorldInteraction);
	StopEffect();
	Super::EndPlay(Reason);
}
void APBLabPulsar::ActivateObject_Implementation(AActor* InstigatorActor)
{
	SetRandomColor();
	OnActivated.Broadcast(InstigatorActor);
}
void APBLabPulsar::Overlap(UPrimitiveComponent*, AActor* Other, UPrimitiveComponent*, int32, bool, const FHitResult&)
{
	if (bRandomizeOnOverlap && IsPlayer(Other))
	{
		SetRandomColor();
		UKismetSystemLibrary::PrintString(this, GetName(), true, true);
	}
}

void APBLabPulsar::HandleWorldInteraction(AActor* InstigatorActor, float Range)
{
	if (IsValid(InstigatorActor) && FVector::DistSquared(GetActorLocation(),InstigatorActor->GetActorLocation()) <= FMath::Square(Range))
		IPBLabActivatable::Execute_ActivateObject(this, InstigatorActor);
}

APBLabChest::APBLabChest()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	Base = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Base"));
	SetRootComponent(Base);
	Hinge = CreateDefaultSubobject<USceneComponent>(TEXT("Hinge"));
	Hinge->SetupAttachment(Base);
	Hinge->SetRelativeLocation(FVector(-45,0,55));
	Lid = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Lid"));
	Lid->SetupAttachment(Hinge);
	Lid->SetRelativeLocation(FVector(45,0,5));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (Cube.Succeeded())
	{
		Base->SetStaticMesh(Cube.Object);
		Lid->SetStaticMesh(Cube.Object);
	}
	// Keep root scale at one so hinge rotation and trigger radius are not distorted.
	// Cube placeholders are intentionally replaceable with two separate authored meshes.
	Base->SetMobility(EComponentMobility::Movable);
	Lid->SetMobility(EComponentMobility::Movable);
	Lid->SetRelativeScale3D(FVector(1,1,0.12));
	Lid->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Trigger = CreateDefaultSubobject<USphereComponent>(TEXT("Trigger"));
	SetupTrigger(Trigger, Base, 150.f);
}
void APBLabChest::BeginPlay()
{
	Super::BeginPlay();
	ClosedRotation = Hinge->GetRelativeRotation();
	Trigger->OnComponentBeginOverlap.AddDynamic(this, &APBLabChest::Overlap);
	if (auto* S = GetWorld()->GetSubsystem<UPBLabInteractionSubsystem>())
		S->OnInteract.AddUniqueDynamic(this, &APBLabChest::HandleDispatcher);
}
void APBLabChest::EndPlay(const EEndPlayReason::Type Reason)
{
	if (auto* S = GetWorld()->GetSubsystem<UPBLabInteractionSubsystem>())
		S->OnInteract.RemoveDynamic(this, &APBLabChest::HandleDispatcher);
	Super::EndPlay(Reason);
}
void APBLabChest::Open(AActor* InstigatorActor)
{
	if (Target == 1.f) return;
	LastInstigator = InstigatorActor;
	Target = 1.f;
	AnimateLid(true);
}
void APBLabChest::Close()
{
	if (Target == 0.f) return;
	Target = 0.f;
	AnimateLid(false);
}
void APBLabChest::ActivateObject_Implementation(AActor* InstigatorActor)
{
	if (Target == 1.f) Close(); else Open(InstigatorActor);
}
void APBLabChest::AnimateLid_Implementation(bool)
{
	bAnimating = true;
	SetActorTickEnabled(true);
}
void APBLabChest::SetLidAlpha(float Value)
{
	Alpha = FMath::Clamp(Value,0.f,1.f);
	FRotator Rotation = ClosedRotation;
	Rotation.Pitch += FMath::InterpEaseInOut(0.f, OpenAngle, Alpha, 2.f);
	Hinge->SetRelativeRotation(Rotation);
}
void APBLabChest::CompleteLidAnimation()
{
	SetLidAlpha(Target);
	bAnimating = false;
	bIsOpen = Target == 1.f;
	SetActorTickEnabled(false);
	if (bIsOpen) OnOpened.Broadcast(LastInstigator.Get());
}
void APBLabChest::Tick(float Delta)
{
	Super::Tick(Delta);
	if (!bAnimating) return;
	SetLidAlpha(FMath::FInterpConstantTo(Alpha, Target, Delta, 1.f/FMath::Max(0.05f,Duration)));
	if (FMath::IsNearlyEqual(Alpha,Target)) CompleteLidAnimation();
}
void APBLabChest::Overlap(UPrimitiveComponent*, AActor* Other, UPrimitiveComponent*, int32, bool, const FHitResult&)
{
	if (bOpenOnApproach && IsPlayer(Other)) Open(Other);
}
void APBLabChest::HandleDispatcher(AActor* InstigatorActor, float Range)
{
	if (IsValid(InstigatorActor) && Trigger->IsOverlappingActor(InstigatorActor)
		&& FVector::DistSquared(GetActorLocation(),InstigatorActor->GetActorLocation()) <= FMath::Square(Range))
		IPBLabActivatable::Execute_ActivateObject(this, InstigatorActor);
}
void APBLabInteractionHub::BeginPlay()
{
	Super::BeginPlay();
	RefreshInput();
	// The pawn/controller may appear later or be replaced during gameplay.
	GetWorldTimerManager().SetTimer(BindTimer,this,&APBLabInteractionHub::RefreshInput,0.5f,true);
}
void APBLabInteractionHub::RefreshInput()
{
	APlayerController* PC = nullptr;
	if (bBindKeyboard && GetNetMode() == NM_Standalone)
		for (auto It=GetWorld()->GetPlayerControllerIterator(); It; ++It)
			if (auto* Candidate=It->Get(); IsValid(Candidate) && Candidate->IsLocalPlayerController())
			{ PC=Candidate; break; }
	if (PC == BoundController.Get() && (PC == nullptr || InputComponent)) return;
	if (auto* Old=BoundController.Get()) DisableInput(Old);
	BoundController.Reset();
	if (!PC) return;
	EnableInput(PC);
	if (InputComponent)
	{
		// EnableInput may reuse the component; do not add duplicate bindings.
		if (BoundInputComponent.Get()!=InputComponent)
		{
			auto& Binding = InputComponent->BindKey(EKeys::E,IE_Pressed,this,&APBLabInteractionHub::Interact);
			Binding.bConsumeInput = false;
			BoundInputComponent=InputComponent;
		}
		BoundController=PC;
	}
}
void APBLabInteractionHub::EndPlay(const EEndPlayReason::Type Reason)
{
	GetWorldTimerManager().ClearTimer(BindTimer);
	if (auto* PC=BoundController.Get()) DisableInput(PC);
	BoundController.Reset();
	Super::EndPlay(Reason);
}
void APBLabInteractionHub::Interact()
{
	auto* PC=BoundController.Get();
	if (!PC) return;
	if (auto* Menu=UPBMenuSubsystem::FromController(PC); Menu && Menu->IsMenuOpen()) return;
	InteractFrom(PC->GetPawn());
}
void APBLabInteractionHub::InteractFrom(AActor* InstigatorActor)
{
	if (auto* S=GetWorld()->GetSubsystem<UPBLabInteractionSubsystem>())
		if (S->DispatchInteraction(InstigatorActor,Range))
			OnInteract.Broadcast(InstigatorActor);
}

APBLabMaterialDemo::APBLabMaterialDemo()
{
	PrimaryActorTick.bCanEverTick = true;
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	SetRootComponent(Mesh);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Shape(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	if (Shape.Succeeded()) Mesh->SetStaticMesh(Shape.Object);
}
void APBLabMaterialDemo::BeginPlay()
{
	Super::BeginPlay();
	if (Surface) Mesh->SetMaterial(0,Surface);
	DynamicMaterial = Mesh->CreateDynamicMaterialInstance(0);
	SetActorTickEnabled(bAnimateColor && DynamicMaterial != nullptr);
}
void APBLabMaterialDemo::Tick(float Delta)
{
	Super::Tick(Delta);
	if (!DynamicMaterial || !bAnimateColor) return;
	Elapsed += Delta;
	const float V = 0.5f - 0.5f * FMath::Cos(2.f*PI*Elapsed/FMath::Max(0.1f,CycleSeconds));
	DynamicMaterial->SetVectorParameterValue(TEXT("BaseColor"),FLinearColor(V,V,V,1));
}
void UPBLabAnimInstance::NativeUpdateAnimation(float Delta)
{
	Super::NativeUpdateAnimation(Delta);
	const APawn* Pawn = TryGetPawnOwner();
	Anim_Velocity = Pawn ? Pawn->GetVelocity().Size() : 0.f;
	if (!Pawn || Anim_Velocity < 0.1f) bRunning = false;
	else if (Anim_Velocity >= 0.2f) bRunning = true;
	bIdle = !bRunning;
}
