#pragma once

#include "CoreMinimal.h"
#include "AssetRegistry/ARFilter.h"
#include "ContentBrowserDelegates.h"
#include "OneClickRetargetSettings.h"
#include "Retargeter/IKRetargeter.h"
#include "Rig/IKRigDefinition.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/SCompoundWidget.h"

class IDetailsView;
class SMultiLineEditableTextBox;
class SOneClickRetargetViewport;
class UIKRetargeter;
class UIKRigDefinition;
class UOneClickRetargetSettings;
class USkeletalMesh;
struct FPropertyChangedEvent;

/**
 * The whole UI.
 * Left: the two mesh slots, the list of the source character's animations, the Retarget button and the result log.
 * Right: a preview with the source character next to the target character.
 */
class SOneClickRetargetWindow : public SCompoundWidget
{
public:

	SLATE_BEGIN_ARGS(SOneClickRetargetWindow) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	/** Pre-fills the mesh slots, used by the content browser context menu. */
	void SetMeshes(USkeletalMesh* SourceMesh, USkeletalMesh* TargetMesh);

private:

	FReply OnRetargetClicked();
	FReply OnSwapClicked();
	FReply OnPlayClicked();

	bool HasValidMeshes() const;
	bool CanRetarget() const;
	TArray<FAssetData> GetSelectedSequences() const;
	FText GetRetargetButtonText() const;
	FText GetRetargetTooltip() const;

	void OnSettingsChanged(const FPropertyChangedEvent& Event);
	void OnAnimationPicked(const FAssetData& Asset);

	/** Shows the picked meshes, lists the animations of the source skeleton and rebuilds the live preview. */
	void RefreshFromSettings();
	/** Builds a throw-away retargeter so the target can follow the source in the preview before anything is exported. */
	void RebuildPreviewRetargeter();
	/** Only animation sequences that use the skeleton of the source mesh. */
	FARFilter MakeAnimationFilter() const;

	FText GetAnimationListTitle() const;
	FText GetCurrentAnimationText() const;
	FText GetPlayButtonText() const;
	FText GetTimeText() const;
	FText GetViewportNote() const;
	float GetTimeFraction() const;
	void OnTimeFractionChanged(float Fraction);

	TStrongObjectPtr<UOneClickRetargetSettings> Settings;
	TSharedPtr<IDetailsView> DetailsView;
	TSharedPtr<SMultiLineEditableTextBox> LogBox;
	TSharedPtr<SOneClickRetargetViewport> Viewport;

	// connections to the animation list
	FGetCurrentSelectionDelegate GetSelectedAnimations;
	FSetARFilterDelegate SetAnimationFilter;

	// the throw-away setup behind the live preview
	TStrongObjectPtr<UIKRetargeter> PreviewRetargeter;
	TStrongObjectPtr<UIKRigDefinition> PreviewSourceRig;
	TStrongObjectPtr<UIKRigDefinition> PreviewTargetRig;

	FString CurrentAnimationName;
};
