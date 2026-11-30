#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Containers/Ticker.h"
#include "GenericPlatform/GenericWindow.h"
#include "PBFrontEndWidget.generated.h"

class UVerticalBox;
class UComboBoxString;
class UTextBlock;
class UButton;
class UPBGameUserSettings;

/** Native UMG frontend: works without a .uasset or editor-created widget tree. */
UCLASS()
class PROJECTB_API UPBFrontEndWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	void CancelVideoPreview();
	void HandleMenuBack();
protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeDestruct() override;
	virtual FReply NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
private:
	UPROPERTY(Transient)
	TObjectPtr<UVerticalBox> Page;
	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> Notice;
	UPROPERTY(Transient)
	TMap<FName, TObjectPtr<UComboBoxString>> Choices;

	TArray<FIntPoint> Resolutions;
	FTSTicker::FDelegateHandle VideoTicker;
	double VideoDeadline = 0.0;
	bool bVideoPending = false;
	bool bSettingsPage = false;
	FIntPoint OldResolution = FIntPoint::ZeroValue;
	TEnumAsByte<EWindowMode::Type> OldWindowMode = EWindowMode::Windowed;

	void ResetPage(const FText& Title);
	UTextBlock* AddText(const FText& Text, int32 Size = 18);
	UButton* AddButton(const FText& Text, FName Handler);
	void AddChoice(FName Id, const FText& Label, const TArray<FString>& Options, int32 Index);
	int32 Choice(FName Id, int32 Fallback = 0) const;
	void SetNotice(const FText& Text);
	bool TickVideo(float DeltaSeconds);

	UFUNCTION() void ShowMain();
	UFUNCTION() void ShowDisplay();
	UFUNCTION() void ShowGraphics();
	UFUNCTION() void Resume();
	UFUNCTION() void Quit();
	UFUNCTION() void ApplyDisplay();
	UFUNCTION() void ApplyGraphics();
	UFUNCTION() void KeepVideo();
	UFUNCTION() void RevertVideo();
	UFUNCTION() void Laptop();
	UFUNCTION() void Balanced();
	UFUNCTION() void Desktop();
	UFUNCTION() void Ultra();
	void ApplyPreset(int32 Preset);
};
