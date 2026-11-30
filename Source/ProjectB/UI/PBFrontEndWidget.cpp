#include "UI/PBFrontEndWidget.h"
#include "UI/PBGameUserSettings.h"
#include "UI/PBMenuSubsystem.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/ComboBoxString.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/World.h"
#include "HAL/PlatformTime.h"
#include "Input/Reply.h"
#include "Input/Events.h"
#include "Fonts/SlateFontInfo.h"
#include "InputCoreTypes.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Styling/SlateColor.h"

#define LOCTEXT_NAMESPACE "PBFrontEnd"

namespace
{
	const TArray<FString> PBQualityOptions = {TEXT("Low"), TEXT("Medium"), TEXT("High"), TEXT("Epic")};
	const TArray<FString> PBToggleOptions = {TEXT("Off"), TEXT("On")};
	const TArray<FString> PBFrameRateOptions = {TEXT("Unlimited"), TEXT("30"), TEXT("45"), TEXT("60"), TEXT("90"), TEXT("120"), TEXT("144")};
	const TArray<FString> PBRenderScaleOptions = {TEXT("50"), TEXT("55"), TEXT("60"), TEXT("67"), TEXT("75"), TEXT("80"), TEXT("90"), TEXT("100")};
	template<typename T>
	const T& SafeOption(const TArray<T>& Options,int32 Index,int32 Fallback=0)
	{
		check(!Options.IsEmpty());
		return Options[Options.IsValidIndex(Index)?Index:FMath::Clamp(Fallback,0,Options.Num()-1)];
	}
	int32 Nearest(const TArray<FString>& Options, float Value)
	{
		int32 Best = 0;
		float Distance = TNumericLimits<float>::Max();
		for (int32 I = 0; I < Options.Num(); ++I)
		{
			const float D = FMath::Abs(FCString::Atof(*Options[I]) - Value);
			if (D < Distance) { Distance = D; Best = I; }
		}
		return Best;
	}
}

TSharedRef<SWidget> UPBFrontEndWidget::RebuildWidget()
{
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		SetIsFocusable(true);
		auto* Back = WidgetTree->ConstructWidget<UBorder>();
		Back->SetBrushColor(FLinearColor(0.012f, 0.018f, 0.03f, 0.93f));
		Back->SetPadding(FMargin(24.f));
		Back->SetHorizontalAlignment(HAlign_Center);
		Back->SetVerticalAlignment(VAlign_Fill);
		WidgetTree->RootWidget = Back;

		auto* Size = WidgetTree->ConstructWidget<USizeBox>();
		Size->SetWidthOverride(680.f);
		Back->SetContent(Size);
		auto* Scroll = WidgetTree->ConstructWidget<UScrollBox>();
		Size->SetContent(Scroll);
		Page = WidgetTree->ConstructWidget<UVerticalBox>();
		Scroll->AddChild(Page);
		ShowMain();
	}
	return Super::RebuildWidget();
}

void UPBFrontEndWidget::ResetPage(const FText& Title)
{
	if (!Page) return;
	Choices.Empty();
	Notice = nullptr;
	Page->ClearChildren();
	AddText(LOCTEXT("Brand", "PROJECT B  /  DEVELOPMENT BUILD"), 14);
	AddText(Title, 32);
}

UTextBlock* UPBFrontEndWidget::AddText(const FText& Text, int32 Size)
{
	auto* Label = WidgetTree->ConstructWidget<UTextBlock>();
	Label->SetText(Text);
	FSlateFontInfo Font = Label->GetFont();
	Font.Size = Size;
	Label->SetFont(Font);
	Label->SetColorAndOpacity(FSlateColor(FLinearColor(0.91f, 0.94f, 0.98f, 1.f)));
	Label->SetAutoWrapText(true);
	Page->AddChildToVerticalBox(Label)->SetPadding(FMargin(4.f, 7.f));
	return Label;
}

UButton* UPBFrontEndWidget::AddButton(const FText& Text, FName Handler)
{
	auto* Button = WidgetTree->ConstructWidget<UButton>();
	auto* Label = WidgetTree->ConstructWidget<UTextBlock>();
	Label->SetText(Text);
	FSlateFontInfo Font = Label->GetFont();
	Font.Size = 19;
	Label->SetFont(Font);
	Label->SetColorAndOpacity(FSlateColor(FLinearColor::White));
	Button->SetBackgroundColor(FLinearColor(0.13f, 0.24f, 0.35f, 1.f));
	Button->AddChild(Label);
	FScriptDelegate Click;
	Click.BindUFunction(this, Handler);
	Button->OnClicked.Add(Click);
	Page->AddChildToVerticalBox(Button)->SetPadding(FMargin(4.f, 5.f));
	return Button;
}

void UPBFrontEndWidget::AddChoice(FName Id, const FText& Text, const TArray<FString>& Options, int32 Index)
{
	auto* Row = WidgetTree->ConstructWidget<UHorizontalBox>();
	auto* Label = WidgetTree->ConstructWidget<UTextBlock>();
	Label->SetText(Text);
	Label->SetColorAndOpacity(FSlateColor(FLinearColor::White));
	auto* Left = Row->AddChildToHorizontalBox(Label);
	Left->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	Left->SetVerticalAlignment(VAlign_Center);
	auto* Combo = WidgetTree->ConstructWidget<UComboBoxString>();
	for (const FString& Option : Options) Combo->AddOption(Option);
	if (!Options.IsEmpty()) Combo->SetSelectedIndex(FMath::Clamp(Index, 0, Options.Num()-1));
	auto* Right = Row->AddChildToHorizontalBox(Combo);
	Right->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	Choices.Add(Id, Combo);
	Page->AddChildToVerticalBox(Row)->SetPadding(FMargin(4.f, 6.f));
}

int32 UPBFrontEndWidget::Choice(FName Id, int32 Fallback) const
{
	if (const auto* Combo = Choices.Find(Id))
		if (Combo->Get() && (*Combo)->GetSelectedIndex() != INDEX_NONE)
			{
			const int32 Index=(*Combo)->GetSelectedIndex();
			if (Index>=0 && Index<(*Combo)->GetOptionCount()) return Index;
		}
	return Fallback;
}

void UPBFrontEndWidget::SetNotice(const FText& Text)
{
	if (!Notice) Notice = AddText(Text, 15);
	else Notice->SetText(Text);
}

void UPBFrontEndWidget::ShowMain()
{
	CancelVideoPreview();
	bSettingsPage = false;
	ResetPage(LOCTEXT("Main", "Main menu"));
	AddText(LOCTEXT("Intro", "Exploration prototype / university development sandbox"));
	AddButton(LOCTEXT("Play", "Play / Resume"), GET_FUNCTION_NAME_CHECKED(UPBFrontEndWidget, Resume));
	AddButton(LOCTEXT("Display", "Display settings"), GET_FUNCTION_NAME_CHECKED(UPBFrontEndWidget, ShowDisplay));
	AddButton(LOCTEXT("Graphics", "Graphics and performance"), GET_FUNCTION_NAME_CHECKED(UPBFrontEndWidget, ShowGraphics));
	AddButton(LOCTEXT("Quit", "Quit game"), GET_FUNCTION_NAME_CHECKED(UPBFrontEndWidget, Quit));
	AddText(LOCTEXT("Hint", "Esc or F10 opens the menu during gameplay."), 14);
}

void UPBFrontEndWidget::ShowDisplay()
{
	bSettingsPage = true;
	ResetPage(LOCTEXT("DisplayTitle", "Display"));
	auto* S = UPBGameUserSettings::Get();
	if (!S) { SetNotice(LOCTEXT("NoSettings", "Game user settings are unavailable.")); }
	else
	{
		Resolutions = {FIntPoint(1280,720), FIntPoint(1280,800), FIntPoint(1600,900), FIntPoint(1920,1080), FIntPoint(1920,1200), FIntPoint(2560,1440), FIntPoint(2560,1600), FIntPoint(3840,2160)};
		Resolutions.AddUnique(S->GetDesktopResolution());
		Resolutions.AddUnique(S->GetScreenResolution());
		Resolutions.RemoveAll([](const FIntPoint& P){ return P.X <= 0 || P.Y <= 0; });
		Resolutions.Sort([](const FIntPoint& A, const FIntPoint& B){ return A.X == B.X ? A.Y < B.Y : A.X < B.X; });
		TArray<FString> Labels;
		for (const auto& R : Resolutions) Labels.Add(FString::Printf(TEXT("%d x %d"), R.X, R.Y));
		AddChoice(FName(TEXT("resolution")), LOCTEXT("Resolution", "Output resolution"), Labels, Resolutions.IndexOfByKey(S->GetScreenResolution()));
		AddChoice(FName(TEXT("window")), LOCTEXT("Mode", "Window mode"), {TEXT("Fullscreen"),TEXT("Borderless"),TEXT("Windowed")}, int32(S->GetFullscreenMode()));
		AddChoice(FName(TEXT("vsync")), LOCTEXT("Vsync", "Vertical sync"), PBToggleOptions, S->IsVSyncEnabled() ? 1 : 0);
		AddChoice(FName(TEXT("fps")), LOCTEXT("FPS", "Frame rate limit"), PBFrameRateOptions, Nearest(PBFrameRateOptions, S->GetFrameRateLimit()));
		AddButton(LOCTEXT("ApplyDisplay", "Apply display settings"), GET_FUNCTION_NAME_CHECKED(UPBFrontEndWidget, ApplyDisplay));
		if (GetWorld()->WorldType == EWorldType::PIE)
			SetNotice(LOCTEXT("PIE", "PIE: window mode and output resolution are not changed. Test these in Standalone."));
	}
	AddButton(LOCTEXT("Back", "Back"), GET_FUNCTION_NAME_CHECKED(UPBFrontEndWidget, ShowMain));
}

void UPBFrontEndWidget::ShowGraphics()
{
	bSettingsPage = true;
	ResetPage(LOCTEXT("GraphicsTitle", "Graphics and performance"));
	auto* S = UPBGameUserSettings::Get();
	if (S)
	{
		AddText(LOCTEXT("PresetTitle", "Quick presets (apply immediately)"), 16);
		AddButton(LOCTEXT("Laptop", "Laptop / integrated GPU"), GET_FUNCTION_NAME_CHECKED(UPBFrontEndWidget, Laptop));
		AddButton(LOCTEXT("Balanced", "Balanced"), GET_FUNCTION_NAME_CHECKED(UPBFrontEndWidget, Balanced));
		AddButton(LOCTEXT("Desktop", "Desktop / Lumen High"), GET_FUNCTION_NAME_CHECKED(UPBFrontEndWidget, Desktop));
		AddButton(LOCTEXT("Ultra", "Ultra / Lumen Epic"), GET_FUNCTION_NAME_CHECKED(UPBFrontEndWidget, Ultra));
		AddChoice(FName(TEXT("view")), LOCTEXT("View", "View distance"), PBQualityOptions, S->GetViewDistanceQuality());
		AddChoice(FName(TEXT("shadows")), LOCTEXT("Shadows", "Shadows"), PBQualityOptions, S->GetShadowQuality());
		AddChoice(FName(TEXT("textures")), LOCTEXT("Textures", "Textures"), PBQualityOptions, S->GetTextureQuality());
		AddChoice(FName(TEXT("effects")), LOCTEXT("Effects", "Effects"), PBQualityOptions, S->GetVisualEffectQuality());
		AddChoice(FName(TEXT("post")), LOCTEXT("Post", "Post processing"), PBQualityOptions, S->GetPostProcessingQuality());
		AddChoice(FName(TEXT("foliage")), LOCTEXT("Foliage", "Foliage"), PBQualityOptions, S->GetFoliageQuality());
		AddChoice(FName(TEXT("shading")), LOCTEXT("Shading", "Shading"), PBQualityOptions, S->GetShadingQuality());
		AddChoice(FName(TEXT("aa")), LOCTEXT("AA", "Anti-aliasing quality"), PBQualityOptions, S->GetAntiAliasingQuality());
		AddChoice(FName(TEXT("gi")), LOCTEXT("GI", "Global illumination (High/Epic: Lumen)"), PBQualityOptions, S->GetGlobalIlluminationQuality());
		AddChoice(FName(TEXT("reflections")), LOCTEXT("Reflections", "Reflections (High/Epic: Lumen)"), PBQualityOptions, S->GetReflectionQuality());
		TArray<FString> Upscalers = {TEXT("Native / TAA"), TEXT("TAAU"), TEXT("TSR")};
		if (UPBGameUserSettings::HasFSRPlugin()) Upscalers.Add(TEXT("AMD FSR"));
		AddChoice(FName(TEXT("upscale")), LOCTEXT("Upscale", "Upscaler"), Upscalers,
			S->Upscaler == EPBUpscaler::FSR && Upscalers.Num() == 3 ? 2 : int32(S->Upscaler));
		float Normalized, Current, Minimum, Maximum;
		S->GetResolutionScaleInformationEx(Normalized, Current, Minimum, Maximum);
		AddChoice(FName(TEXT("scale")), LOCTEXT("Scale", "Internal render resolution (%)"), PBRenderScaleOptions, Nearest(PBRenderScaleOptions, Current));
		AddChoice(FName(TEXT("fsr")), LOCTEXT("FSRMode", "FSR quality (FSR only)"), {TEXT("Native AA"),TEXT("Quality"),TEXT("Balanced"),TEXT("Performance"),TEXT("Ultra Performance")}, S->FSRQuality);
		AddChoice(FName(TEXT("dynamic")), LOCTEXT("Dynamic", "Dynamic resolution (TSR/TAAU)"), PBToggleOptions, S->IsDynamicResolutionEnabled()?1:0);
		AddChoice(FName(TEXT("target")), LOCTEXT("Target", "Dynamic target FPS"), {TEXT("30"),TEXT("45"),TEXT("60"),TEXT("90"),TEXT("120")}, Nearest({TEXT("30"),TEXT("45"),TEXT("60"),TEXT("90"),TEXT("120")}, S->DynamicTargetFPS));
		AddChoice(FName(TEXT("min")), LOCTEXT("Min", "Minimum dynamic scale (%)"), PBRenderScaleOptions, Nearest(PBRenderScaleOptions, S->DynamicMinPercent));
		AddChoice(FName(TEXT("max")), LOCTEXT("Max", "Maximum dynamic scale (%)"), PBRenderScaleOptions, Nearest(PBRenderScaleOptions, S->DynamicMaxPercent));
		AddChoice(FName(TEXT("blur")), LOCTEXT("Blur", "Motion blur"), PBToggleOptions, S->bPBMotionBlur?1:0);
		AddButton(LOCTEXT("ApplyGraphics", "Apply graphics settings"), GET_FUNCTION_NAME_CHECKED(UPBFrontEndWidget, ApplyGraphics));
		SetNotice(UPBGameUserSettings::HasFSRPlugin()
			? LOCTEXT("FSRFound", "FSR plugin detected; GPU/driver support is determined by the plugin. Dynamic resolution is disabled when FSR or Native is selected.")
			: LOCTEXT("FSRMissing", "FSR plugin not detected. Native, TAAU and TSR remain available. Dynamic resolution requires platform support."));
	}
	else SetNotice(LOCTEXT("NoGraphics", "Game user settings are unavailable."));
	AddButton(LOCTEXT("Back", "Back"), GET_FUNCTION_NAME_CHECKED(UPBFrontEndWidget, ShowMain));
}

void UPBFrontEndWidget::ApplyPreset(int32 Preset)
{
	if (auto* S = UPBGameUserSettings::Get())
	{
		S->SetGraphicsPreset(static_cast<EPBGraphicsPreset>(Preset));
		S->ApplyNonResolutionSettings();
		S->SaveSettings();
		ShowGraphics();
		SetNotice(LOCTEXT("PresetApplied", "Preset applied and saved on this computer."));
	}
}
void UPBFrontEndWidget::Laptop() { ApplyPreset(0); }
void UPBFrontEndWidget::Balanced() { ApplyPreset(1); }
void UPBFrontEndWidget::Desktop() { ApplyPreset(2); }
void UPBFrontEndWidget::Ultra() { ApplyPreset(3); }

void UPBFrontEndWidget::ApplyGraphics()
{
	auto* S = UPBGameUserSettings::Get();
	if (!S) return;
	S->SetViewDistanceQuality(Choice(FName(TEXT("view"))));
	S->SetShadowQuality(Choice(FName(TEXT("shadows"))));
	S->SetTextureQuality(Choice(FName(TEXT("textures"))));
	S->SetVisualEffectQuality(Choice(FName(TEXT("effects"))));
	S->SetPostProcessingQuality(Choice(FName(TEXT("post"))));
	S->SetFoliageQuality(Choice(FName(TEXT("foliage"))));
	S->SetShadingQuality(Choice(FName(TEXT("shading"))));
	S->SetAntiAliasingQuality(Choice(FName(TEXT("aa"))));
	S->SetGlobalIlluminationQuality(Choice(FName(TEXT("gi"))));
	S->SetReflectionQuality(Choice(FName(TEXT("reflections"))));
	S->Upscaler = static_cast<EPBUpscaler>(FMath::Clamp(Choice(FName(TEXT("upscale")),2),0,UPBGameUserSettings::HasFSRPlugin()?3:2));
	S->SetResolutionScaleValueEx(FCString::Atof(*SafeOption(PBRenderScaleOptions,Choice(FName(TEXT("scale")),7),7)));
	S->FSRQuality = Choice(FName(TEXT("fsr")),1);
	S->SetDynamicResolutionEnabled(Choice(FName(TEXT("dynamic"))) == 1);
	const int32 Targets[] = {30,45,60,90,120};
	const int32 TargetIndex=FMath::Clamp(Choice(FName(TEXT("target")),2),0,static_cast<int32>(UE_ARRAY_COUNT(Targets))-1);
	S->DynamicTargetFPS = Targets[TargetIndex];
	S->DynamicMinPercent = FCString::Atof(*SafeOption(PBRenderScaleOptions,Choice(FName(TEXT("min")))));
	S->DynamicMaxPercent = FCString::Atof(*SafeOption(PBRenderScaleOptions,Choice(FName(TEXT("max")),7),7));
	S->bPBMotionBlur = Choice(FName(TEXT("blur"))) == 1;
	S->ApplyNonResolutionSettings();
	S->SaveSettings();
	ShowGraphics();
	SetNotice(LOCTEXT("GraphicsSaved", "Graphics settings applied and saved. Dynamic resolution is conditional on platform support."));
}

void UPBFrontEndWidget::ApplyDisplay()
{
	auto* S = UPBGameUserSettings::Get();
	if (!S || bVideoPending) return;
	S->SetVSyncEnabled(Choice(FName(TEXT("vsync"))) == 1);
	S->SetFrameRateLimit(FCString::Atof(*SafeOption(PBFrameRateOptions,Choice(FName(TEXT("fps"))))));
	S->ApplyNonResolutionSettings();
	if (GetWorld()->WorldType == EWorldType::PIE || !Resolutions.IsValidIndex(Choice(FName(TEXT("resolution")))))
	{
		S->SaveSettings();
		SetNotice(LOCTEXT("PIESaved", "VSync and FPS limit saved; output mode unchanged."));
		return;
	}
	OldResolution = S->GetScreenResolution();
	OldWindowMode = S->GetFullscreenMode();
	const auto NewMode = static_cast<EWindowMode::Type>(FMath::Clamp(Choice(FName(TEXT("window")),2),0,2));
	const FIntPoint NewResolution = NewMode == EWindowMode::WindowedFullscreen ? S->GetDesktopResolution() : Resolutions[Choice(FName(TEXT("resolution")))];
	if (NewResolution == OldResolution && NewMode == OldWindowMode.GetValue())
	{
		S->SaveSettings();
		SetNotice(LOCTEXT("DisplaySaved", "Display settings saved."));
		return;
	}
	// Save non-video changes with old mode before preview; a crash cannot persist the unconfirmed mode.
	S->ConfirmVideoMode();
	S->SaveSettings();
	S->SetScreenResolution(NewResolution);
	S->SetFullscreenMode(NewMode);
	S->ApplyResolutionSettings(false);
	bVideoPending = true;
	VideoDeadline = FPlatformTime::Seconds() + 15.0;
	ResetPage(LOCTEXT("Confirm", "Keep this display mode?"));
	AddButton(LOCTEXT("Keep", "Keep changes"), GET_FUNCTION_NAME_CHECKED(UPBFrontEndWidget, KeepVideo));
	AddButton(LOCTEXT("Revert", "Revert changes"), GET_FUNCTION_NAME_CHECKED(UPBFrontEndWidget, RevertVideo));
	VideoTicker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UPBFrontEndWidget::TickVideo), 0.2f);
	TickVideo(0.f);
}

bool UPBFrontEndWidget::TickVideo(float)
{
	if (!bVideoPending) return false;
	const int32 Seconds = FMath::Max(0, FMath::CeilToInt(VideoDeadline - FPlatformTime::Seconds()));
	if (!Seconds)
	{
		VideoTicker.Reset();
		RevertVideo();
		return false;
	}
	SetNotice(FText::Format(LOCTEXT("Countdown", "Reverting automatically in {0} seconds."), FText::AsNumber(Seconds)));
	return true;
}

void UPBFrontEndWidget::KeepVideo()
{
	if (!bVideoPending) return;
	bVideoPending = false;
	if (VideoTicker.IsValid()) FTSTicker::GetCoreTicker().RemoveTicker(VideoTicker);
	VideoTicker.Reset();
	if (auto* S = UPBGameUserSettings::Get()) { S->ConfirmVideoMode(); S->SaveSettings(); }
	ShowDisplay();
	SetNotice(LOCTEXT("Kept", "Display mode confirmed."));
}

void UPBFrontEndWidget::CancelVideoPreview()
{
	if (!bVideoPending) return;
	bVideoPending = false;
	if (VideoTicker.IsValid()) FTSTicker::GetCoreTicker().RemoveTicker(VideoTicker);
	VideoTicker.Reset();
	if (auto* S = UPBGameUserSettings::Get())
	{
		S->SetScreenResolution(OldResolution);
		S->SetFullscreenMode(OldWindowMode.GetValue());
		S->ApplyResolutionSettings(false);
		S->ConfirmVideoMode();
		S->SaveSettings();
	}
}

void UPBFrontEndWidget::RevertVideo()
{
	CancelVideoPreview();
	ShowDisplay();
	SetNotice(LOCTEXT("Reverted", "Previous display mode restored."));
}

void UPBFrontEndWidget::Resume()
{
	if (auto* Menu = UPBMenuSubsystem::FromController(GetOwningPlayer()))
		Menu->CloseMenu();
}
void UPBFrontEndWidget::Quit()
{
	CancelVideoPreview();
	UKismetSystemLibrary::QuitGame(this, GetOwningPlayer(), EQuitPreference::Quit, false);
}
void UPBFrontEndWidget::HandleMenuBack()
{
	if (bVideoPending) RevertVideo();
	else if (bSettingsPage) ShowMain();
	else Resume();
}
void UPBFrontEndWidget::NativeDestruct()
{
	CancelVideoPreview();
	Super::NativeDestruct();
}
FReply UPBFrontEndWidget::NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	if (Event.GetKey() == EKeys::Escape || Event.GetKey() == EKeys::F10)
	{
		if (!Event.IsRepeat()) HandleMenuBack();
		return FReply::Handled();
	}
	return Super::NativeOnKeyDown(Geometry, Event);
}
#undef LOCTEXT_NAMESPACE
