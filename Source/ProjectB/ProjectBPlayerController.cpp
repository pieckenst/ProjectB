// Copyright Epic Games, Inc. All Rights Reserved.


#include "ProjectBPlayerController.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "InputMappingContext.h"
#include "ProjectBCameraManager.h"
#include "Blueprint/UserWidget.h"
#include "ProjectB.h"
#include "Widgets/Input/SVirtualJoystick.h"
#include "UI/PBFrontEndWidget.h"
#include "UI/PBGameUserSettings.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "InputCoreTypes.h"
#include "Components/InputComponent.h"
#include "Engine/World.h"

AProjectBPlayerController::AProjectBPlayerController()
{
	// set the player camera manager class
	PlayerCameraManagerClass = AProjectBCameraManager::StaticClass();
}

void AProjectBPlayerController::BeginPlay()
{
	Super::BeginPlay();

	if (IsLocalPlayerController() && GetNetMode() == NM_Standalone)
	{
		const bool bPIE = GetWorld()->WorldType == EWorldType::PIE;
		if (!bPIE)
		{
			if (auto* Settings = UPBGameUserSettings::Get())
			{
				Settings->ApplyNonResolutionSettings();
			}
			if (UGameplayStatics::GetCurrentLevelName(this, true) == TEXT("Lvl_FirstPerson")
				&& !FParse::Param(FCommandLine::Get(), TEXT("PBNoMenu")))
			{
				OpenProjectBMenu();
			}
		}
	}

	
	// only spawn touch controls on local player controllers
	if (IsLocalPlayerController() && ShouldUseTouchControls())
	{
		// spawn the mobile controls widget
		MobileControlsWidget = CreateWidget<UUserWidget>(this, MobileControlsWidgetClass);

		if (MobileControlsWidget)
		{
			// add the controls to the player screen
			MobileControlsWidget->AddToPlayerScreen(0);

		} else {

			UE_LOG(LogProjectB, Error, TEXT("Could not spawn mobile controls widget."));

		}

	}
}

void AProjectBPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();
	if (IsLocalPlayerController() && InputComponent)
	{
		InputComponent->BindKey(EKeys::Escape, IE_Pressed, this, &AProjectBPlayerController::OpenProjectBMenu);
		InputComponent->BindKey(EKeys::F10, IE_Pressed, this, &AProjectBPlayerController::OpenProjectBMenu);
	}

	// only add IMCs for local player controllers
	if (IsLocalPlayerController())
	{
		// Add Input Mapping Context
		if (UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetLocalPlayer()))
		{
			for (UInputMappingContext* CurrentContext : DefaultMappingContexts)
			{
				Subsystem->AddMappingContext(CurrentContext, 0);
			}

			// only add these IMCs if we're not using mobile touch input
			if (!ShouldUseTouchControls())
			{
				for (UInputMappingContext* CurrentContext : MobileExcludedMappingContexts)
				{
					Subsystem->AddMappingContext(CurrentContext, 0);
				}
			}
		}
	}
	
}

bool AProjectBPlayerController::ShouldUseTouchControls() const
{
	// are we on a mobile platform? Should we force touch?
	return SVirtualJoystick::ShouldDisplayTouchInterface() || bForceTouchControls;
}

void AProjectBPlayerController::OpenProjectBMenu()
{
	if (FrontEnd || !IsLocalPlayerController() || GetNetMode() != NM_Standalone)
		return;

	FrontEnd = CreateWidget<UPBFrontEndWidget>(this, UPBFrontEndWidget::StaticClass());
	if (!FrontEnd)
		return;

	bMenuPreviousCursor = bShowMouseCursor;
	bMenuOwnsPause = !UGameplayStatics::IsGamePaused(this) && SetPause(true);
	if (!FrontEnd->AddToPlayerScreen(100))
	{
		FrontEnd = nullptr;
		if (bMenuOwnsPause) SetPause(false);
		bMenuOwnsPause = false;
		return;
	}
	bShowMouseCursor = true;
	FInputModeUIOnly Mode;
	Mode.SetWidgetToFocus(FrontEnd->TakeWidget());
	Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	SetInputMode(Mode);
	FrontEnd->SetKeyboardFocus();
}

void AProjectBPlayerController::CloseProjectBMenu()
{
	if (!FrontEnd)
		return;
	FrontEnd->CancelVideoPreview();
	FrontEnd->RemoveFromParent();
	FrontEnd = nullptr;
	if (bMenuOwnsPause)
		SetPause(false);
	bMenuOwnsPause = false;
	bShowMouseCursor = bMenuPreviousCursor;
	SetInputMode(FInputModeGameOnly());
}
