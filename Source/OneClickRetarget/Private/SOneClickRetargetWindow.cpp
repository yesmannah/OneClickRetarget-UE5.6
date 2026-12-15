#include "SOneClickRetargetWindow.h"

#include "Animation/AnimSequence.h"
#include "Animation/Skeleton.h"
#include "ContentBrowserModule.h"
#include "Engine/SkeletalMesh.h"
#include "Framework/Application/SlateApplication.h"
#include "IContentBrowserSingleton.h"
#include "IDetailsView.h"
#include "Modules/ModuleManager.h"
#include "OneClickRetargetLibrary.h"
#include "OneClickRetargetSettings.h"
#include "PropertyEditorModule.h"
#include "Retargeter/IKRetargeter.h"
#include "Rig/IKRigDefinition.h"
#include "SOneClickRetargetViewport.h"
#include "Styling/AppStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SMultiLineEditableTextBox.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SSplitter.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SWindow.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "OneClickRetarget"

namespace OneClickRetargetWindow
{
	/**
	 * Asks where the retargeted animations go and how they are named, like the engine's own export dialog.
	 * @return false when the user cancelled.
	 */
	static bool AskWhereToSave(const TSharedRef<SWidget>& Parent, const int32 NumAnimations, const FString& ExampleName, FOneClickRetargetOptions& InOutOptions)
	{
		struct FState
		{
			FString Folder;
			FString Prefix;
			FString Suffix;
			bool bOverwrite = true;
			bool bConfirmed = false;
		};
		const TSharedRef<FState> State = MakeShared<FState>();
		State->Folder = InOutOptions.OutputFolder.Path.IsEmpty() ? FString(TEXT("/Game/Retargeted")) : InOutOptions.OutputFolder.Path;
		State->Prefix = InOutOptions.Prefix;
		State->Suffix = InOutOptions.Suffix;
		State->bOverwrite = InOutOptions.bOverwriteExisting;

		FPathPickerConfig PathConfig;
		PathConfig.DefaultPath = State->Folder;
		PathConfig.bAddDefaultPath = true;
		PathConfig.bFocusSearchBoxWhenOpened = false;
		PathConfig.bAllowContextMenu = true;
		PathConfig.OnPathSelected = FOnPathSelected::CreateLambda([State](const FString& Path) { State->Folder = Path; });

		FContentBrowserModule& ContentBrowser = FModuleManager::LoadModuleChecked<FContentBrowserModule>(TEXT("ContentBrowser"));

		const TSharedRef<SWindow> Window = SNew(SWindow)
			.Title(LOCTEXT("SaveDialogTitle", "Export Retargeted Animations"))
			.ClientSize(FVector2D(520.0, 640.0))
			.SupportsMaximize(false)
			.SupportsMinimize(false);
		const TWeakPtr<SWindow> WeakWindow = Window;

		const auto MakeLabel = [](const FText& Text)
		{
			return SNew(SBox)
				.WidthOverride(64.f)
				.VAlign(VAlign_Center)
				[
					SNew(STextBlock).Text(Text)
				];
		};

		Window->SetContent(
			SNew(SBorder)
			.BorderImage(FAppStyle::GetBrush("ToolPanel.GroupBorder"))
			.Padding(10.f)
			[
				SNew(SVerticalBox)

				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(0.f, 0.f, 0.f, 8.f)
				[
					SNew(STextBlock)
					.Text(FText::Format(LOCTEXT("SaveDialogQuestion", "Where should the {0} retargeted {0}|plural(one=animation,other=animations) be saved?"), FText::AsNumber(NumAnimations)))
				]

				+ SVerticalBox::Slot()
				.FillHeight(1.f)
				[
					ContentBrowser.Get().CreatePathPicker(PathConfig)
				]

				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(0.f, 8.f, 0.f, 0.f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth()[ MakeLabel(LOCTEXT("FolderLabel", "Folder")) ]
					+ SHorizontalBox::Slot().FillWidth(1.f)
					[
						SNew(SEditableTextBox)
						.Text_Lambda([State]() { return FText::FromString(State->Folder); })
						.OnTextChanged_Lambda([State](const FText& Text) { State->Folder = Text.ToString(); })
					]
				]

				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(0.f, 6.f, 0.f, 0.f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth()[ MakeLabel(LOCTEXT("PrefixLabel", "Prefix")) ]
					+ SHorizontalBox::Slot().FillWidth(1.f)
					[
						SNew(SEditableTextBox)
						.Text_Lambda([State]() { return FText::FromString(State->Prefix); })
						.OnTextChanged_Lambda([State](const FText& Text) { State->Prefix = Text.ToString(); })
					]
					+ SHorizontalBox::Slot().AutoWidth().Padding(12.f, 0.f, 0.f, 0.f)[ MakeLabel(LOCTEXT("SuffixLabel", "Suffix")) ]
					+ SHorizontalBox::Slot().FillWidth(1.f)
					[
						SNew(SEditableTextBox)
						.Text_Lambda([State]() { return FText::FromString(State->Suffix); })
						.OnTextChanged_Lambda([State](const FText& Text) { State->Suffix = Text.ToString(); })
					]
				]

				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(0.f, 6.f, 0.f, 0.f)
				[
					SNew(STextBlock)
					.ColorAndOpacity(FSlateColor::UseSubduedForeground())
					.Text_Lambda([State, ExampleName]()
					{
						return FText::FromString(FString::Printf(TEXT("Example: %s/%s%s%s"), *State->Folder, *State->Prefix, *ExampleName, *State->Suffix));
					})
				]

				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(0.f, 6.f, 0.f, 0.f)
				[
					SNew(SCheckBox)
					.IsChecked_Lambda([State]() { return State->bOverwrite ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
					.OnCheckStateChanged_Lambda([State](const ECheckBoxState NewState) { State->bOverwrite = NewState == ECheckBoxState::Checked; })
					[
						SNew(STextBlock).Text(LOCTEXT("OverwriteLabel", "Overwrite animations of the same name"))
					]
				]

				+ SVerticalBox::Slot()
				.AutoHeight()
				.HAlign(HAlign_Right)
				.Padding(0.f, 12.f, 0.f, 0.f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth()
					[
						SNew(SButton)
						.ButtonStyle(FAppStyle::Get(), "PrimaryButton")
						.Text(LOCTEXT("Export", "Export"))
						.IsEnabled_Lambda([State]() { return State->Folder.StartsWith(TEXT("/")) && State->Folder.Len() > 1; })
						.OnClicked_Lambda([State, WeakWindow]()
						{
							State->bConfirmed = true;
							if (const TSharedPtr<SWindow> Pinned = WeakWindow.Pin())
							{
								Pinned->RequestDestroyWindow();
							}
							return FReply::Handled();
						})
					]
					+ SHorizontalBox::Slot().AutoWidth().Padding(8.f, 0.f, 0.f, 0.f)
					[
						SNew(SButton)
						.Text(LOCTEXT("Cancel", "Cancel"))
						.OnClicked_Lambda([WeakWindow]()
						{
							if (const TSharedPtr<SWindow> Pinned = WeakWindow.Pin())
							{
								Pinned->RequestDestroyWindow();
							}
							return FReply::Handled();
						})
					]
				]
			]);

		FSlateApplication::Get().AddModalWindow(Window, Parent);

		if (!State->bConfirmed)
		{
			return false;
		}
		InOutOptions.OutputFolder.Path = State->Folder;
		InOutOptions.Prefix = State->Prefix;
		InOutOptions.Suffix = State->Suffix;
		InOutOptions.bOverwriteExisting = State->bOverwrite;
		return true;
	}
}

void SOneClickRetargetWindow::Construct(const FArguments& InArgs)
{
	Settings.Reset(NewObject<UOneClickRetargetSettings>(GetTransientPackage(), NAME_None, RF_Transient));

	FDetailsViewArgs DetailsArgs;
	DetailsArgs.bAllowSearch = false;
	DetailsArgs.bHideSelectionTip = true;
	DetailsArgs.bShowOptions = false;
	DetailsArgs.NameAreaSettings = FDetailsViewArgs::HideNameArea;

	FPropertyEditorModule& PropertyEditor = FModuleManager::LoadModuleChecked<FPropertyEditorModule>(TEXT("PropertyEditor"));
	DetailsView = PropertyEditor.CreateDetailView(DetailsArgs);
	DetailsView->SetObject(Settings.Get());
	DetailsView->OnFinishedChangingProperties().AddSP(this, &SOneClickRetargetWindow::OnSettingsChanged);

	// the animations of the source character: click to preview, select the ones to retarget
	FAssetPickerConfig PickerConfig;
	PickerConfig.Filter = MakeAnimationFilter();
	PickerConfig.SelectionMode = ESelectionMode::Multi;
	PickerConfig.InitialAssetViewType = EAssetViewType::List;
	PickerConfig.bFocusSearchBoxWhenOpened = false;
	PickerConfig.bAllowNullSelection = false;
	PickerConfig.bAllowDragging = false;
	PickerConfig.bCanShowFolders = false;
	PickerConfig.OnAssetSelected = FOnAssetSelected::CreateSP(this, &SOneClickRetargetWindow::OnAnimationPicked);
	PickerConfig.GetCurrentSelectionDelegates.Add(&GetSelectedAnimations);
	PickerConfig.SetFilterDelegates.Add(&SetAnimationFilter);
	PickerConfig.AssetShowWarningText = LOCTEXT("NoAnimations", "Pick a source mesh. Its animations are listed here.");

	FContentBrowserModule& ContentBrowser = FModuleManager::LoadModuleChecked<FContentBrowserModule>(TEXT("ContentBrowser"));

	const TSharedRef<SWidget> LeftSide =
		SNew(SVerticalBox)

		+ SVerticalBox::Slot()
		.AutoHeight()
		.MaxHeight(380.f)
		[
			DetailsView.ToSharedRef()
		]

		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(8.f, 8.f, 8.f, 4.f)
		[
			SNew(STextBlock)
			.Font(FAppStyle::Get().GetFontStyle("BoldFont"))
			.Text(this, &SOneClickRetargetWindow::GetAnimationListTitle)
		]

		+ SVerticalBox::Slot()
		.FillHeight(0.6f)
		.Padding(4.f, 0.f)
		[
			ContentBrowser.Get().CreateAssetPicker(PickerConfig)
		]

		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(8.f)
		[
			SNew(SHorizontalBox)

			+ SHorizontalBox::Slot()
			.FillWidth(1.f)
			[
				SNew(SBox)
				.HeightOverride(36.f)
				[
					SNew(SButton)
					.ButtonStyle(FAppStyle::Get(), "PrimaryButton")
					.HAlign(HAlign_Center)
					.VAlign(VAlign_Center)
					.Text(this, &SOneClickRetargetWindow::GetRetargetButtonText)
					.ToolTipText(this, &SOneClickRetargetWindow::GetRetargetTooltip)
					.IsEnabled(this, &SOneClickRetargetWindow::CanRetarget)
					.OnClicked(this, &SOneClickRetargetWindow::OnRetargetClicked)
				]
			]

			+ SHorizontalBox::Slot()
			.AutoWidth()
			.Padding(8.f, 0.f, 0.f, 0.f)
			[
				SNew(SBox)
				.HeightOverride(36.f)
				[
					SNew(SButton)
					.HAlign(HAlign_Center)
					.VAlign(VAlign_Center)
					.Text(LOCTEXT("Swap", "Swap Source / Target"))
					.ToolTipText(LOCTEXT("SwapTooltip", "Exchange the source mesh and the target mesh."))
					.OnClicked(this, &SOneClickRetargetWindow::OnSwapClicked)
				]
			]
		]

		+ SVerticalBox::Slot()
		.FillHeight(0.4f)
		.Padding(8.f, 0.f, 8.f, 8.f)
		[
			SAssignNew(LogBox, SMultiLineEditableTextBox)
			.IsReadOnly(true)
			.AutoWrapText(false)
			.Font(FAppStyle::Get().GetFontStyle("MonospacedText"))
			.HintText(LOCTEXT("LogHint", "1. Pick a source mesh and a target mesh.\n2. Click an animation to preview it, select the ones to retarget.\n3. Press Retarget and choose where to save."))
		];

	const TSharedRef<SWidget> RightSide =
		SNew(SVerticalBox)

		+ SVerticalBox::Slot()
		.FillHeight(1.f)
		[
			SNew(SOverlay)

			+ SOverlay::Slot()
			[
				SAssignNew(Viewport, SOneClickRetargetViewport)
			]

			+ SOverlay::Slot()
			.HAlign(HAlign_Left)
			.VAlign(VAlign_Top)
			.Padding(8.f)
			[
				SNew(STextBlock)
				.Visibility(EVisibility::HitTestInvisible)
				.ShadowOffset(FVector2D(1.f, 1.f))
				.Text(this, &SOneClickRetargetWindow::GetViewportNote)
			]
		]

		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(8.f, 6.f)
		[
			SNew(SHorizontalBox)

			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			[
				SNew(SBox)
				.WidthOverride(72.f)
				[
					SNew(SButton)
					.HAlign(HAlign_Center)
					.Text(this, &SOneClickRetargetWindow::GetPlayButtonText)
					.IsEnabled_Lambda([this]() { return Viewport.IsValid() && Viewport->HasAnimation(); })
					.OnClicked(this, &SOneClickRetargetWindow::OnPlayClicked)
				]
			]

			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(10.f, 0.f)
			[
				SNew(STextBlock)
				.Text(this, &SOneClickRetargetWindow::GetCurrentAnimationText)
			]

			+ SHorizontalBox::Slot()
			.FillWidth(1.f)
			.VAlign(VAlign_Center)
			[
				SNew(SSlider)
				.IsEnabled_Lambda([this]() { return Viewport.IsValid() && Viewport->HasAnimation(); })
				.Value(this, &SOneClickRetargetWindow::GetTimeFraction)
				.OnValueChanged(this, &SOneClickRetargetWindow::OnTimeFractionChanged)
			]

			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(8.f, 0.f, 0.f, 0.f)
			[
				SNew(STextBlock)
				.Text(this, &SOneClickRetargetWindow::GetTimeText)
			]

			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(12.f, 0.f, 0.f, 0.f)
			[
				SNew(SCheckBox)
				.ToolTipText(LOCTEXT("BonesTooltip", "Draw the skeletons as lines: orange is the source, blue the target."))
				.IsChecked_Lambda([this]() { return Viewport.IsValid() && Viewport->GetDrawBones() ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
				.OnCheckStateChanged_Lambda([this](const ECheckBoxState State)
				{
					if (Viewport.IsValid())
					{
						Viewport->SetDrawBones(State == ECheckBoxState::Checked);
					}
				})
				[
					SNew(STextBlock)
					.Text(LOCTEXT("Bones", "Bones"))
				]
			]
		];

	ChildSlot
	[
		SNew(SSplitter)
		.Orientation(Orient_Horizontal)

		+ SSplitter::Slot()
		.Value(0.4f)
		[
			LeftSide
		]

		+ SSplitter::Slot()
		.Value(0.6f)
		[
			RightSide
		]
	];
}

void SOneClickRetargetWindow::SetMeshes(USkeletalMesh* SourceMesh, USkeletalMesh* TargetMesh)
{
	if (!Settings.IsValid())
	{
		return;
	}
	if (SourceMesh)
	{
		Settings->SourceMesh = SourceMesh;
		Settings->SetManualBones(true, FOneClickRetargetManualBones());
	}
	if (TargetMesh)
	{
		Settings->TargetMesh = TargetMesh;
		Settings->SetManualBones(false, FOneClickRetargetManualBones());
	}
	if (DetailsView.IsValid())
	{
		DetailsView->ForceRefresh();
	}
	RefreshFromSettings();
}

bool SOneClickRetargetWindow::HasValidMeshes() const
{
	return Settings.IsValid() && Settings->SourceMesh && Settings->TargetMesh && Settings->SourceMesh != Settings->TargetMesh;
}

TArray<FAssetData> SOneClickRetargetWindow::GetSelectedSequences() const
{
	return GetSelectedAnimations.IsBound() ? GetSelectedAnimations.Execute() : TArray<FAssetData>();
}

bool SOneClickRetargetWindow::CanRetarget() const
{
	return HasValidMeshes() && !GetSelectedSequences().IsEmpty();
}

FText SOneClickRetargetWindow::GetRetargetButtonText() const
{
	const int32 NumSelected = GetSelectedSequences().Num();
	if (NumSelected == 0)
	{
		return LOCTEXT("RetargetNone", "Retarget...");
	}
	return FText::Format(LOCTEXT("RetargetSome", "Retarget {0} {0}|plural(one=Animation,other=Animations)..."), FText::AsNumber(NumSelected));
}

FText SOneClickRetargetWindow::GetRetargetTooltip() const
{
	if (!Settings.IsValid() || !Settings->SourceMesh || !Settings->TargetMesh)
	{
		return LOCTEXT("NeedMeshes", "Pick a source mesh and a target mesh first.");
	}
	if (Settings->SourceMesh == Settings->TargetMesh)
	{
		return LOCTEXT("SameMesh", "Source and target are the same mesh.");
	}
	if (GetSelectedSequences().IsEmpty())
	{
		return LOCTEXT("NeedSelection", "Select the animations to retarget in the list above (Ctrl or Shift for several, Ctrl+A for all).");
	}
	return LOCTEXT("RetargetTooltip", "Choose where to save, then export the selected animations onto the target and measure the result.");
}

void SOneClickRetargetWindow::OnSettingsChanged(const FPropertyChangedEvent& Event)
{
	const FName Changed = Event.MemberProperty ? Event.MemberProperty->GetFName() : NAME_None;
	bool bSourceBones = false;
	if (Changed == GET_MEMBER_NAME_CHECKED(UOneClickRetargetSettings, SourceMesh) ||
		Changed == GET_MEMBER_NAME_CHECKED(UOneClickRetargetSettings, TargetMesh))
	{
		// bones picked for the previous mesh mean nothing on the new one
		Settings->SetManualBones(Changed == GET_MEMBER_NAME_CHECKED(UOneClickRetargetSettings, SourceMesh), FOneClickRetargetManualBones());
		DetailsView->ForceRefresh();
		RefreshFromSettings();
	}
	else if (UOneClickRetargetSettings::IsManualBoneProperty(Changed, bSourceBones))
	{
		// switched on with nothing picked yet: start from what the automatic detection found
		FOneClickRetargetManualBones Bones = Settings->GetManualBones(bSourceBones);
		const bool bNothingPicked = Bones.Pelvis.IsNone() && Bones.Chest.IsNone() && Bones.LeftUpperArm.IsNone() && Bones.LeftThigh.IsNone();
		if (Bones.bEnabled && bNothingPicked)
		{
			Bones = UOneClickRetargetLibrary::SuggestManualBones(bSourceBones ? Settings->SourceMesh : Settings->TargetMesh);
			Bones.bEnabled = true;
			Settings->SetManualBones(bSourceBones, Bones);
			DetailsView->ForceRefresh();
		}
		RebuildPreviewRetargeter();
	}
	else if (Changed == GET_MEMBER_NAME_CHECKED(UOneClickRetargetSettings, SourceTransform) ||
		Changed == GET_MEMBER_NAME_CHECKED(UOneClickRetargetSettings, TargetTransform) ||
		Changed == GET_MEMBER_NAME_CHECKED(UOneClickRetargetSettings, bStayInPlace))
	{
		// placement in the preview only, nothing has to be rebuilt
		if (Viewport.IsValid())
		{
			Viewport->SetUserTransforms(Settings->SourceTransform, Settings->TargetTransform);
			Viewport->SetStayInPlace(Settings->bStayInPlace);
		}
	}
	else
	{
		// an option changed: it may change how the retargeter is built
		RebuildPreviewRetargeter();
	}
}

FARFilter SOneClickRetargetWindow::MakeAnimationFilter() const
{
	FARFilter Filter;
	Filter.ClassPaths.Add(UAnimSequence::StaticClass()->GetClassPathName());
	Filter.bRecursiveClasses = true;

	const USkeleton* Skeleton = Settings.IsValid() && Settings->SourceMesh ? Settings->SourceMesh->GetSkeleton() : nullptr;
	// without a source skeleton nothing may be listed
	Filter.TagsAndValues.Add(FName(TEXT("Skeleton")), Skeleton ? FAssetData(Skeleton).GetExportTextName() : FString(TEXT("__none__")));
	return Filter;
}

void SOneClickRetargetWindow::RefreshFromSettings()
{
	if (!Settings.IsValid() || !Viewport.IsValid())
	{
		return;
	}

	// both characters stand in their reference pose until an animation is clicked
	CurrentAnimationName.Reset();
	// the preview retargeter is built for the stand-in of a target with scaled bones, so that is what has to be shown
	Viewport->SetMeshes(Settings->SourceMesh, UOneClickRetargetLibrary::GetUnscaledMesh(Settings->TargetMesh));
	Viewport->SetSourceAnimation(nullptr);
	Viewport->SetUserTransforms(Settings->SourceTransform, Settings->TargetTransform);
	Viewport->SetStayInPlace(Settings->bStayInPlace);

	SetAnimationFilter.ExecuteIfBound(MakeAnimationFilter());
	RebuildPreviewRetargeter();
}

void SOneClickRetargetWindow::RebuildPreviewRetargeter()
{
	if (!Viewport.IsValid())
	{
		return;
	}

	Viewport->SetRetargeter(nullptr);
	Viewport->SetSourceRestPose(TMap<FName, FQuat>());
	Viewport->SetPelvisBones(NAME_None, NAME_None);
	PreviewRetargeter.Reset();
	PreviewSourceRig.Reset();
	PreviewTargetRig.Reset();

	if (!HasValidMeshes())
	{
		return;
	}

	// nothing of this is saved: the real assets are created when Retarget is pressed
	FOneClickRetargetOptions PreviewOptions = Settings->MakeOptions();
	PreviewOptions.bKeepRetargetAssets = false;

	FOneClickRetargetReport Report;
	UIKRetargeter* Retargeter = UOneClickRetargetLibrary::BuildRetargeter(Settings->SourceMesh, Settings->TargetMesh, PreviewOptions, Report);
	if (Retargeter)
	{
		PreviewRetargeter.Reset(Retargeter);
		PreviewSourceRig.Reset(Report.SourceIKRig);
		PreviewTargetRig.Reset(Report.TargetIKRig);
		Viewport->SetRetargeter(Retargeter);
		Viewport->SetPelvisBones(Report.SourceIKRig->GetPelvis(), Report.TargetIKRig->GetPelvis());

		// while nothing plays, the source stands in the pose the retargeter starts from (its reference pose unless the T-pose option is on)
		TMap<FName, FQuat> RestPose;
		if (const FIKRetargetPose* SourcePose = Retargeter->GetCurrentRetargetPose(ERetargetSourceOrTarget::Source))
		{
			const FReferenceSkeleton& RefSkeleton = Settings->SourceMesh->GetRefSkeleton();
			for (int32 BoneIndex = 0; BoneIndex < RefSkeleton.GetNum(); ++BoneIndex)
			{
				const FName BoneName = RefSkeleton.GetBoneName(BoneIndex);
				const FQuat Delta = SourcePose->GetDeltaRotationForBone(BoneName);
				if (!Delta.IsIdentity(1.e-6f))
				{
					RestPose.Add(BoneName, (RefSkeleton.GetRefBonePose()[BoneIndex].GetRotation() * Delta).GetNormalized());
				}
			}
		}
		Viewport->SetSourceRestPose(RestPose);
	}

	if (LogBox.IsValid())
	{
		FString Text = Retargeter
			? TEXT("PREVIEW: retarget setup built. Click an animation to watch it on both characters.\n")
			: TEXT("PREVIEW: these two skeletons could not be set up. See below; bones can be picked by hand under 'Source Bones' / 'Target Bones'.\n");
		Text += FString::Join(Report.Messages, TEXT("\n"));
		LogBox->SetText(FText::FromString(Text));
	}
}

void SOneClickRetargetWindow::OnAnimationPicked(const FAssetData& Asset)
{
	if (!Viewport.IsValid() || !Asset.IsValid())
	{
		return;
	}
	UAnimSequence* Animation = Cast<UAnimSequence>(Asset.GetAsset());
	CurrentAnimationName = Animation ? Animation->GetName() : FString();
	Viewport->SetSourceAnimation(Animation);
}

FReply SOneClickRetargetWindow::OnRetargetClicked()
{
	const TArray<FAssetData> Animations = GetSelectedSequences();
	if (!HasValidMeshes() || Animations.IsEmpty())
	{
		return FReply::Handled();
	}

	if (!OneClickRetargetWindow::AskWhereToSave(AsShared(), Animations.Num(), Animations[0].AssetName.ToString(), Settings->Options))
	{
		return FReply::Handled();
	}
	if (DetailsView.IsValid())
	{
		DetailsView->ForceRefresh();
	}

	FOneClickRetargetReport Report;
	UOneClickRetargetLibrary::RetargetAnimations(Settings->SourceMesh, Settings->TargetMesh, Animations, Settings->MakeOptions(), Report);

	if (LogBox.IsValid())
	{
		LogBox->SetText(FText::FromString(Report.ToString(Settings->Options.ToleranceDegrees)));
	}
	return FReply::Handled();
}

FReply SOneClickRetargetWindow::OnSwapClicked()
{
	if (Settings.IsValid())
	{
		Swap(Settings->SourceMesh, Settings->TargetMesh);
		// the picked bones travel with their character
		const FOneClickRetargetManualBones SourceBones = Settings->GetManualBones(true);
		Settings->SetManualBones(true, Settings->GetManualBones(false));
		Settings->SetManualBones(false, SourceBones);
		if (DetailsView.IsValid())
		{
			DetailsView->ForceRefresh();
		}
		RefreshFromSettings();
	}
	return FReply::Handled();
}

FReply SOneClickRetargetWindow::OnPlayClicked()
{
	if (Viewport.IsValid())
	{
		Viewport->SetPlaying(!Viewport->IsPlaying());
	}
	return FReply::Handled();
}

FText SOneClickRetargetWindow::GetAnimationListTitle() const
{
	if (Settings.IsValid() && Settings->SourceMesh)
	{
		return FText::Format(LOCTEXT("AnimationListTitle", "Animations of {0}  (click to preview, select the ones to retarget)"), FText::FromString(Settings->SourceMesh->GetName()));
	}
	return LOCTEXT("AnimationListTitleEmpty", "Animations of the source mesh");
}

FText SOneClickRetargetWindow::GetCurrentAnimationText() const
{
	return CurrentAnimationName.IsEmpty() ? LOCTEXT("NoAnimation", "Reference pose") : FText::FromString(CurrentAnimationName);
}

FText SOneClickRetargetWindow::GetPlayButtonText() const
{
	return Viewport.IsValid() && Viewport->IsPlaying() ? LOCTEXT("Pause", "Pause") : LOCTEXT("Play", "Play");
}

FText SOneClickRetargetWindow::GetTimeText() const
{
	const float Time = Viewport.IsValid() ? Viewport->GetTime() : 0.f;
	const float Length = Viewport.IsValid() ? Viewport->GetLength() : 0.f;
	return FText::FromString(FString::Printf(TEXT("%.2f / %.2f s"), Time, Length));
}

FText SOneClickRetargetWindow::GetViewportNote() const
{
	if (!Settings.IsValid() || (!Settings->SourceMesh && !Settings->TargetMesh))
	{
		return LOCTEXT("ViewportEmpty", "Pick a source mesh and a target mesh to see them here.");
	}

	FString Note = TEXT("Left: source (orange bones)    Right: target (blue bones)");
	if (HasValidMeshes())
	{
		if (!PreviewRetargeter.IsValid())
		{
			Note += TEXT("\nNo live preview: these skeletons could not be set up. Pick the bones by hand under 'Source Bones' / 'Target Bones'.");
		}
		else if (CurrentAnimationName.IsEmpty())
		{
			Note += TEXT("\nClick an animation in the list to watch it on both characters.");
		}
		else
		{
			Note += TEXT("\nLive preview. Nothing is saved until you press Retarget.");
		}
	}
	if (Viewport.IsValid() && !FMath::IsNearlyEqual(Viewport->GetSourceDisplayScale(), 1.f))
	{
		Note += FString::Printf(TEXT("\nSource is drawn at x%.3g so both have a comparable size (preview only)."), Viewport->GetSourceDisplayScale());
	}
	return FText::FromString(Note);
}

float SOneClickRetargetWindow::GetTimeFraction() const
{
	const float Length = Viewport.IsValid() ? Viewport->GetLength() : 0.f;
	return Length > UE_KINDA_SMALL_NUMBER ? FMath::Clamp(Viewport->GetTime() / Length, 0.f, 1.f) : 0.f;
}

void SOneClickRetargetWindow::OnTimeFractionChanged(const float Fraction)
{
	if (Viewport.IsValid())
	{
		// dragging the slider means looking at single poses
		Viewport->SetPlaying(false);
		Viewport->SetTime(Fraction * Viewport->GetLength());
	}
}

#undef LOCTEXT_NAMESPACE
