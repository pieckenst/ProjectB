#include "UI/PBMenuSubsystem.h"
#include "UI/PBFrontEndWidget.h"
#include "UI/PBGameUserSettings.h"
#include "Engine/LocalPlayer.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "Input/Events.h"
#include "InputCoreTypes.h"
#include "Layout/WidgetPath.h"
#include "Widgets/SViewport.h"
#include "Widgets/SWindow.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace
{
	class FPBMenuInputProcessor final : public IInputProcessor
	{
	public:
		explicit FPBMenuInputProcessor(UPBMenuSubsystem* InMenu) : Menu(InMenu) {}
		virtual void Tick(const float, FSlateApplication&, TSharedRef<ICursor>) override {}
		virtual bool HandleKeyDownEvent(FSlateApplication&, const FKeyEvent& Event) override
		{
			if (auto* M = Menu.Get())
				return M->HandleMenuKey(Event.GetKey(), Event.GetUserIndex(), Event.IsRepeat());
			return false;
		}
	private:
		TWeakObjectPtr<UPBMenuSubsystem> Menu;
	};

	bool FocusIsInside(FSlateApplication& Slate, const TSharedPtr<SWidget>& Focus,
		const TSharedPtr<SWidget>& Root)
	{
		if (!Focus || !Root) return false;
		if (Focus == Root) return true;
		FWidgetPath Path;
		if (!Slate.GeneratePathToWidgetUnchecked(Focus.ToSharedRef(), Path)) return false;
		for (int32 I=0; I<Path.Widgets.Num(); ++I)
			if (&Path.Widgets[I].Widget.Get() == Root.Get()) return true;
		return false;
	}
}

void UPBMenuSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	// A real-time ticker also works when a standalone world is paused.
	TickHandle = FTSTicker::GetCoreTicker().AddTicker(
		FTickerDelegate::CreateUObject(this, &UPBMenuSubsystem::Tick), 0.1f);
	CleanupHandle = FWorldDelegates::OnWorldCleanup.AddUObject(this, &UPBMenuSubsystem::OnWorldCleanup);
}

void UPBMenuSubsystem::Deinitialize()
{
	if (TickHandle.IsValid()) FTSTicker::GetCoreTicker().RemoveTicker(TickHandle);
	TickHandle.Reset();
	FWorldDelegates::OnWorldCleanup.Remove(CleanupHandle);
	if (InputProcessor && FSlateApplication::IsInitialized())
		FSlateApplication::Get().UnregisterInputPreProcessor(InputProcessor);
	InputProcessor.Reset();
	CloseInternal(false);
	Super::Deinitialize();
}

UPBMenuSubsystem* UPBMenuSubsystem::FromController(APlayerController* Controller)
{
	if (!IsValid(Controller)) return nullptr;
	if (ULocalPlayer* LP = Controller->GetLocalPlayer())
		return LP->GetSubsystem<UPBMenuSubsystem>();
	return nullptr;
}

UGameViewportClient* UPBMenuSubsystem::ResolveViewport() const
{
	const ULocalPlayer* LP = GetLocalPlayer();
	return LP ? LP->ViewportClient.Get() : nullptr;
}

bool UPBMenuSubsystem::IsPrimaryPlayer() const
{
	const ULocalPlayer* LP = GetLocalPlayer();
	auto* Viewport = ResolveViewport();
	UGameInstance* GI = Viewport ? Viewport->GetGameInstance() : nullptr;
	return LP && GI && GI->GetFirstGamePlayer() == LP;
}

APlayerController* UPBMenuSubsystem::ResolveController() const
{
	ULocalPlayer* LP = GetLocalPlayer();
	UGameViewportClient* Viewport = ResolveViewport();
	UWorld* World = Viewport ? Viewport->GetWorld() : nullptr;
	if (!LP || !World || !World->IsGameWorld() || !World->HasBegunPlay()
		|| World->bIsTearingDown || World->GetNetMode() == NM_DedicatedServer)
		return nullptr;
	auto* PC = LP->GetPlayerController(World);
	return IsValid(PC) && PC->IsLocalPlayerController() && PC->HasActorBegunPlay() ? PC : nullptr;
}

bool UPBMenuSubsystem::Tick(float)
{
	if (!IsPrimaryPlayer() || !FSlateApplication::IsInitialized()) return true;
	if (!InputProcessor)
	{
		InputProcessor = MakeShared<FPBMenuInputProcessor>(this);
		FSlateApplication::Get().RegisterInputPreProcessor(InputProcessor, 0);
	}

	auto* PC = ResolveController();
	if (FrontEnd && (PC != MenuController.Get() || !PC || PC->GetWorld() != MenuWorld.Get()
		|| !FrontEnd->IsInViewport()))
		CloseInternal(false);

	if (!PC || bStartupHandled || !ResolveViewport()->GetGameViewportWidget()) return true;
	// Never rely on the name of a level or a specific GameMode.
	// Open once per local-player session, not on every level transition.
	bStartupHandled = true;
	const bool bPIE = PC->GetWorld()->WorldType == EWorldType::PIE;
	if (!bPIE)
	{
		if (auto* Settings = UPBGameUserSettings::Get())
			Settings->ApplyNonResolutionSettings();
		if (bOpenAtStartup && !FParse::Param(FCommandLine::Get(), TEXT("PBNoMenu")))
			OpenMenu();
	}
	return true;
}

bool UPBMenuSubsystem::OpenMenu()
{
	if (FrontEnd) return true;
	auto* PC = ResolveController();
	auto* Viewport = ResolveViewport();
	if (!IsPrimaryPlayer() || !PC || !Viewport || !Viewport->GetGameViewportWidget()
		|| !FSlateApplication::IsInitialized()) return false;
	auto* Widget = CreateWidget<UPBFrontEndWidget>(PC, UPBFrontEndWidget::StaticClass());
	if (!Widget) return false;

	PreviousFocus = FSlateApplication::Get().GetUserFocusedWidget(0);
	bPreviousCursor = PC->bShowMouseCursor;
	bPreviousIgnoreInput = Viewport->IgnoreInput();
	bPreviousHideCursor = Viewport->HideCursorDuringCapture();
	PreviousCapture = Viewport->GetMouseCaptureMode();
	PreviousLock = Viewport->GetMouseLockMode();
	if (!Widget->AddToPlayerScreen(10000)) return false;

	FrontEnd = Widget;
	MenuController = PC;
	MenuWorld = PC->GetWorld();
	MenuViewport = Viewport;
	// Local menu in multiplayer never pauses the server or other players.
	bOwnsPause = PC->GetNetMode() == NM_Standalone
		&& !UGameplayStatics::IsGamePaused(PC) && PC->SetPause(true);
	PC->SetIgnoreMoveInput(true);
	PC->SetIgnoreLookInput(true);
	bAddedInputBlock = true;
	PC->bShowMouseCursor = true;
	FInputModeUIOnly Mode;
	Mode.SetWidgetToFocus(Widget->TakeWidget());
	Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	PC->SetInputMode(Mode);
	Widget->SetKeyboardFocus();
	return true;
}

void UPBMenuSubsystem::CloseInternal(bool bRestoreFocus)
{
	if (!FrontEnd) return;
	auto* PC = MenuController.Get();
	auto* Viewport = MenuViewport.Get();
	const bool bSameController = PC && PC == ResolveController() && PC->GetWorld() == MenuWorld.Get();
	const TSharedPtr<SWidget> Focus = PreviousFocus.Pin();

	// Clear ownership before destruction; callbacks may attempt to close again.
	UPBFrontEndWidget* Widget = FrontEnd.Get();
	FrontEnd = nullptr;
	Widget->CancelVideoPreview();
	Widget->RemoveFromParent();
	if (IsValid(PC))
	{
		if (bOwnsPause) PC->SetPause(false);
		if (bAddedInputBlock)
		{
			PC->SetIgnoreMoveInput(false);
			PC->SetIgnoreLookInput(false);
		}
		PC->bShowMouseCursor = bPreviousCursor;

		if (Viewport && bSameController)
		{
			// Restore both game and UI-only cases, including RPG menus that already owned focus.
			if (bPreviousIgnoreInput)
			{
				FInputModeUIOnly Mode;
				Mode.SetLockMouseToViewportBehavior(PreviousLock);
				if (Focus && bRestoreFocus) Mode.SetWidgetToFocus(Focus);
				PC->SetInputMode(Mode);
			}
			else if (bPreviousCursor)
			{
				FInputModeGameAndUI Mode;
				Mode.SetLockMouseToViewportBehavior(PreviousLock);
				Mode.SetHideCursorDuringCapture(bPreviousHideCursor);
				if (Focus && bRestoreFocus) Mode.SetWidgetToFocus(Focus);
				PC->SetInputMode(Mode);
			}
			else PC->SetInputMode(FInputModeGameOnly());
		}
	}
	// The viewport often survives travel. Undo our modal input policy even if the old PC is gone.
	if (Viewport)
	{
		Viewport->SetIgnoreInput(bPreviousIgnoreInput);
		Viewport->SetMouseCaptureMode(PreviousCapture);
		Viewport->SetMouseLockMode(PreviousLock);
		Viewport->SetHideCursorDuringCapture(bPreviousHideCursor);
	}
	if (bRestoreFocus && bSameController && Focus && FSlateApplication::IsInitialized())
	{
		FWidgetPath Path;
		auto& Slate = FSlateApplication::Get();
		if (Slate.GeneratePathToWidgetUnchecked(Focus.ToSharedRef(), Path))
			Slate.SetUserFocus(0, Focus, EFocusCause::SetDirectly);
	}
	bOwnsPause = false;
	bAddedInputBlock = false;
	MenuController.Reset();
	MenuWorld.Reset();
	MenuViewport.Reset();
	PreviousFocus.Reset();
}

void UPBMenuSubsystem::CloseMenu() { CloseInternal(true); }
void UPBMenuSubsystem::ToggleMenu()
{
	if (FrontEnd) CloseMenu(); else OpenMenu();
}

void UPBMenuSubsystem::OnWorldCleanup(UWorld* World, bool, bool)
{
	if (FrontEnd && MenuWorld.Get() == World) CloseInternal(false);
}

bool UPBMenuSubsystem::HandleMenuKey(const FKey& Key, int32 UserIndex, bool bRepeat)
{
	if (UserIndex != 0 || !IsPrimaryPlayer() || (Key != EKeys::F10 && Key != EKeys::Escape))
		return false;
	auto* PC = ResolveController();
	auto* Viewport = ResolveViewport();
	if (!PC || !Viewport || !FSlateApplication::IsInitialized()) return false;
	auto& Slate = FSlateApplication::Get();
	const auto Focus = Slate.GetUserFocusedWidget(UserIndex);
	const auto ViewportWidget = Viewport->GetGameViewportWidget();
	if (!Focus || !ViewportWidget) return false;

	const bool bInViewport = FocusIsInside(Slate,Focus,ViewportWidget);
	// Player overlays are normally siblings of SViewport under SGameLayerManager.
	// Locate that common ancestor without casting to a private engine implementation.
	bool bInGameLayer = false;
	FWidgetPath ViewportPath;
	if (Slate.GeneratePathToWidgetUnchecked(ViewportWidget.ToSharedRef(), ViewportPath))
	{
		for (int32 I=ViewportPath.Widgets.Num()-1; I>=0; --I)
		{
			const auto& Candidate = ViewportPath.Widgets[I].Widget;
			if (Candidate->GetType() == FName(TEXT("SGameLayerManager")))
			{
				bInGameLayer = FocusIsInside(Slate, Focus, Candidate);
				break;
			}
		}
	}
	const bool bInMenu = FrontEnd && FocusIsInside(Slate,Focus,FrontEnd->GetCachedWidget());
	// In packaged/standalone game windows, a UMG layer may be a sibling of SViewport.
	// Never use a shared editor window as a fallback for embedded PIE.
	const bool bPIE = PC->GetWorld()->WorldType == EWorldType::PIE;
	const auto GameWindow = Viewport->GetWindow();
	const bool bInGameWindow = !bPIE && GameWindow && Slate.FindWidgetWindow(Focus.ToSharedRef()) == GameWindow;
	if (!bInViewport && !bInGameLayer && !bInMenu && !bInGameWindow) return false;

	// Do not reopen, close, or revert a menu on auto-repeat. Swallow repeats in our modal UI.
	if (bRepeat) return FrontEnd != nullptr;

	if (FrontEnd)
	{
		// Back actions also cancel a pending display preview, if one is active.
		FrontEnd->HandleMenuBack();
		return true;
	}
	// F10 is reserved for the global frontend. Esc belongs to an existing modal
	// RPG/UI screen when it has focus; in ordinary gameplay Esc opens our menu.
	if (Key == EKeys::Escape && (Viewport->IgnoreInput() || !bInViewport || (PC->bShowMouseCursor && Focus.Get() != ViewportWidget.Get())))
		return false;
	return OpenMenu();
}
