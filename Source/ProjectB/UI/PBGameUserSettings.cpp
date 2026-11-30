#include "UI/PBGameUserSettings.h"
#include "Engine/Engine.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace
{
	IConsoleVariable* Find(const TCHAR* Name)
	{
		return IConsoleManager::Get().FindConsoleVariable(Name);
	}
	void Set(const TCHAR* Name, int32 Value)
	{
		if (auto* Var = Find(Name))
			Var->Set(Value, ECVF_SetByGameOverride);
	}
	void SetFloat(const TCHAR* Name, float Value)
	{
		if (auto* Var = Find(Name))
			Var->Set(Value, ECVF_SetByGameOverride);
	}
}

UPBGameUserSettings* UPBGameUserSettings::Get()
{
	return GEngine ? Cast<UPBGameUserSettings>(GEngine->GetGameUserSettings()) : nullptr;
}

bool UPBGameUserSettings::HasFSRPlugin()
{
	return Find(TEXT("r.FidelityFX.FSR.Enabled")) && Find(TEXT("r.FidelityFX.FSR.QualityMode"));
}

void UPBGameUserSettings::SetGraphicsPreset(EPBGraphicsPreset Preset)
{
	const int32 Level = FMath::Clamp(static_cast<int32>(Preset), 0, 3);
	SetOverallScalabilityLevel(Level);
	Upscaler = Level == 0 ? EPBUpscaler::TAAU : EPBUpscaler::TSR;
	SetResolutionScaleValueEx(Level == 0 ? 55.f : Level == 1 ? 67.f : Level == 2 ? 80.f : 100.f);
	SetFrameRateLimit(Level == 0 ? 30.f : 60.f);
	SetDynamicResolutionEnabled(false);
	DynamicTargetFPS = Level == 0 ? 30 : 60;
	DynamicMinPercent = 50.f;
	DynamicMaxPercent = Level == 0 ? 75.f : 100.f;
	bPBMotionBlur = false;
	// UE's standard GI/reflection scalability levels 0/1 disable Lumen.
	// Keep the project-wide Lumen, VSM, Substrate and shader settings unchanged.
}

void UPBGameUserSettings::ApplyNonResolutionSettings()
{
	// Explicit rescue profile for a slow machine. Once per process, not a global project change.
	static bool bCheckedLaptopArg = false;
	if (!bCheckedLaptopArg && GEngine)
	{
		bCheckedLaptopArg = true;
		if (FParse::Param(FCommandLine::Get(), TEXT("PBLaptop")))
			SetGraphicsPreset(EPBGraphicsPreset::Laptop);
	}
	FSRQuality = FMath::Clamp(FSRQuality, 0, 4);
	DynamicTargetFPS = FMath::Clamp(DynamicTargetFPS, 20, 120);
	DynamicMinPercent = FMath::Clamp(DynamicMinPercent, 50.f, 100.f);
	DynamicMaxPercent = FMath::Clamp(DynamicMaxPercent, DynamicMinPercent, 100.f);
	const bool bFSR = Upscaler == EPBUpscaler::FSR && HasFSRPlugin();
	const EPBUpscaler Effective = Upscaler == EPBUpscaler::FSR && !bFSR ? EPBUpscaler::TSR : Upscaler;
	if (Effective == EPBUpscaler::Native)
		SetResolutionScaleValueEx(100.f);

	// FSR's quality preset owns screen percentage; do not fight it with dynamic resolution.
	if (bFSR || Effective == EPBUpscaler::Native)
		SetDynamicResolutionEnabled(false);

	// Disable the external upscaler before changing methods.
	Set(TEXT("r.FidelityFX.FSR.Enabled"), 0);
	Set(TEXT("r.FidelityFX.FI.Enabled"), 0);
	// UE: 0=disabled, 1=follow GameUserSettings, 2=force enabled.
	// Keep mode 1 so the saved flag (including Native/FSR conflict guards) is authoritative.
	Set(TEXT("r.DynamicRes.OperationMode"), 1);
	SetFloat(TEXT("r.DynamicRes.MinScreenPercentage"), DynamicMinPercent);
	SetFloat(TEXT("r.DynamicRes.MaxScreenPercentage"), DynamicMaxPercent);
	SetFloat(TEXT("r.DynamicRes.FrameTimeBudget"), 1000.f / DynamicTargetFPS);
	Super::ApplyNonResolutionSettings();

	Set(TEXT("r.AntiAliasingMethod"), Effective == EPBUpscaler::Native || Effective == EPBUpscaler::TAAU ? 2 : 4);
	Set(TEXT("r.TemporalAA.Upsampling"), Effective == EPBUpscaler::Native ? 0 : 1);
	Set(TEXT("r.DefaultFeature.MotionBlur"), bPBMotionBlur ? 1 : 0);
	Set(TEXT("r.MotionBlurQuality"), bPBMotionBlur ? FMath::Clamp(GetPostProcessingQuality(), 1, 4) : 0);
	if (bFSR)
	{
		Set(TEXT("r.FidelityFX.FSR.QualityMode"), FSRQuality);
		Set(TEXT("r.FidelityFX.FSR.Enabled"), 1);
	}
}
