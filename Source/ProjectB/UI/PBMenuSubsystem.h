#pragma once

#include "CoreMinimal.h"
#include "Subsystems/LocalPlayerSubsystem.h"
#include "Containers/Ticker.h"
#include "Engine/EngineBaseTypes.h"
#include "PBMenuSubsystem.generated.h"

class APlayerController;
class UPBFrontEndWidget;
class UGameViewportClient;
class IInputProcessor;
class SWidget;
struct FKey;
class UWorld;

/**
 * Shared frontend for the primary local player, independent of maps, pawns and game modes.
 * Existing controllers may call the Blueprint API; they do not have to inherit ProjectB's PC.
 */
UCLASS(Config=Game)
class PROJECTB_API UPBMenuSubsystem : public ULocalPlayerSubsystem
{
	GENERATED_BODY()
public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	UFUNCTION(BlueprintPure, Category="ProjectB|Menu")
	static UPBMenuSubsystem* FromController(APlayerController* Controller);

	UFUNCTION(BlueprintCallable, Category="ProjectB|Menu")
	bool OpenMenu();

	UFUNCTION(BlueprintCallable, Category="ProjectB|Menu")
	void CloseMenu();

	UFUNCTION(BlueprintCallable, Category="ProjectB|Menu")
	void ToggleMenu();

	UFUNCTION(BlueprintPure, Category="ProjectB|Menu")
	bool IsMenuOpen() const { return FrontEnd != nullptr; }

	// Called by the scoped Slate preprocessor on the game thread.
	bool HandleMenuKey(const FKey& Key, int32 UserIndex, bool bRepeat);

private:
	UPROPERTY(Config)
	bool bOpenAtStartup = true;

	UPROPERTY(Transient)
	TObjectPtr<UPBFrontEndWidget> FrontEnd;

	TWeakObjectPtr<APlayerController> MenuController;
	TWeakObjectPtr<UWorld> MenuWorld;
	TWeakObjectPtr<UGameViewportClient> MenuViewport;
	TWeakPtr<SWidget> PreviousFocus;
	TSharedPtr<IInputProcessor> InputProcessor;
	FTSTicker::FDelegateHandle TickHandle;
	FDelegateHandle CleanupHandle;

	bool bStartupHandled = false;
	bool bOwnsPause = false;
	bool bPreviousCursor = false;
	bool bPreviousIgnoreInput = false;
	bool bPreviousHideCursor = false;
	bool bAddedInputBlock = false;
	EMouseCaptureMode PreviousCapture = EMouseCaptureMode::NoCapture;
	EMouseLockMode PreviousLock = EMouseLockMode::DoNotLock;

	bool Tick(float DeltaSeconds);
	void OnWorldCleanup(UWorld* World, bool bSessionEnded, bool bCleanupResources);
	APlayerController* ResolveController() const;
	UGameViewportClient* ResolveViewport() const;
	bool IsPrimaryPlayer() const;
	void CloseInternal(bool bRestoreFocus);
};
