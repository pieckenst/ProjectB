#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameUserSettings.h"
#include "PBGameUserSettings.generated.h"

UENUM(BlueprintType)
enum class EPBUpscaler : uint8
{
	Native, TAAU, TSR, FSR
};

UENUM(BlueprintType)
enum class EPBGraphicsPreset : uint8
{
	Laptop, Balanced, Desktop, Ultra
};

/** Machine-local preferences. No changes to shared project renderer capabilities. */
UCLASS(Config=GameUserSettings)
class PROJECTB_API UPBGameUserSettings : public UGameUserSettings
{
	GENERATED_BODY()
public:
	static UPBGameUserSettings* Get();

	UPROPERTY(Config, EditAnywhere, BlueprintReadWrite, Category="Graphics")
	EPBUpscaler Upscaler = EPBUpscaler::TSR;

	UPROPERTY(Config, EditAnywhere, BlueprintReadWrite, Category="Graphics")
	int32 FSRQuality = 1;

	UPROPERTY(Config, EditAnywhere, BlueprintReadWrite, Category="Graphics")
	int32 DynamicTargetFPS = 30;

	UPROPERTY(Config, EditAnywhere, BlueprintReadWrite, Category="Graphics")
	float DynamicMinPercent = 50.f;

	UPROPERTY(Config, EditAnywhere, BlueprintReadWrite, Category="Graphics")
	float DynamicMaxPercent = 100.f;

	UPROPERTY(Config, EditAnywhere, BlueprintReadWrite, Category="Graphics")
	bool bPBMotionBlur = false;

	UFUNCTION(BlueprintPure, Category="Graphics")
	static bool HasFSRPlugin();

	UFUNCTION(BlueprintCallable, Category="Graphics")
	void SetGraphicsPreset(EPBGraphicsPreset Preset);

	virtual void ApplyNonResolutionSettings() override;
};
