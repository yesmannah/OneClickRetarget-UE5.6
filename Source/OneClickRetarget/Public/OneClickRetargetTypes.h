#pragma once

#include "CoreMinimal.h"
#include "AssetRegistry/AssetData.h"
#include "Engine/EngineTypes.h"
#include "OneClickRetargetTypes.generated.h"

class UIKRigDefinition;
class UIKRetargeter;

/**
 * The main bones of one character, picked by hand. Used instead of the automatic detection when Enabled is set,
 * for skeletons the detection does not understand. Spine, neck and collar bones are the bones in between.
 */
USTRUCT(BlueprintType)
struct ONECLICKRETARGET_API FOneClickRetargetManualBones
{
	GENERATED_BODY()

	/** Use these bones instead of detecting them. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bones")
	bool bEnabled = false;

	/** The hip bone the spine and both legs hang off. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bones")
	FName Pelvis;

	/** The last spine bone, the one the neck and both arms are attached to. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bones")
	FName Chest;

	/** Optional. Bones between the chest and the head become the neck. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bones")
	FName Head;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bones")
	FName LeftUpperArm;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bones")
	FName LeftHand;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bones")
	FName RightUpperArm;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bones")
	FName RightHand;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bones")
	FName LeftThigh;

	/** The foot (ankle) bone, or the toe bone when the toes should follow too. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bones")
	FName LeftFoot;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bones")
	FName RightThigh;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bones")
	FName RightFoot;
};

/** Options for a one click retarget. The defaults are meant to work without touching anything. */
USTRUCT(BlueprintType)
struct ONECLICKRETARGET_API FOneClickRetargetOptions
{
	GENERATED_BODY()

	/** Folder that receives the retargeted animations (and the generated IK Rigs / Retargeter). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Output", meta = (ContentDir, LongPackageName))
	FDirectoryPath OutputFolder;

	/** Added in front of every retargeted animation name. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Output")
	FString Prefix;

	/** Added behind every retargeted animation name. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Output")
	FString Suffix = TEXT("_RTG");

	/** Replace animations that were produced by an earlier run instead of creating numbered copies. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Output")
	bool bOverwriteExisting = true;

	/** Keep the generated IK Rigs and IK Retargeter as assets so they can be inspected or tweaked by hand. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Output")
	bool bKeepRetargetAssets = true;

	/** Save every created asset to disk when the run is finished. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Output")
	bool bSaveAssets = true;

	/** Also retarget assets referenced by the selected ones (for example sequences used by a montage). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Retarget")
	bool bIncludeReferencedAssets = true;

	/**
	 * Run the full body IK pass so hands and feet reach the same relative positions as on the source.
	 * Off by default: pure FK reproduces the source bone directions exactly, IK trades that for reach.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Retarget")
	bool bEnableIK = false;

	/**
	 * Where a source chain and its target chain have the same number of bones, turn every target bone until it
	 * points exactly like its source bone and copy rotations one to one. Removes the few degrees the engine's
	 * own pose alignment leaves on fingers and limbs.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Retarget")
	bool bExactBoneAlignment = true;

	/**
	 * Off (default): the source keeps its own reference pose and the target is turned into that same pose.
	 * On: both characters are put into a T-pose (arms straight out to the side, legs straight down) first.
	 * Either way this is the pose both stand in when no animation plays.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Retarget")
	bool bUseTPose = false;

	/**
	 * When the same chain has a few more bones on one skeleton only because it reaches further (a leg that ends at
	 * the toes instead of the ankle), cut the longer chain to the same bone count so every bone gets a partner.
	 * Without this the engine spreads rotations over the chain by length and knees bend several degrees differently.
	 * Skipped when Enable IK is on.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Retarget")
	bool bMatchChainBoneCounts = true;

	/**
	 * After exporting, go through every frame and turn the bones of those same chains until each one points exactly
	 * like its source bone. Needed when the source animation also moves or scales its bones: copying rotations alone
	 * cannot follow that, and the bone ends up a degree or so off.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Retarget")
	bool bMatchBoneDirectionsPerFrame = true;

	/** Bones of the source character picked by hand. Not shown with the options: the window has its own section for it. */
	UPROPERTY(BlueprintReadWrite, Category = "Retarget")
	FOneClickRetargetManualBones SourceManualBones;

	/** Bones of the target character picked by hand. */
	UPROPERTY(BlueprintReadWrite, Category = "Retarget")
	FOneClickRetargetManualBones TargetManualBones;

	/** Write keys for every bone, also the ones that do not move. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Retarget")
	bool bKeyAllBones = true;

	/** Compare source and target poses after retargeting and report the remaining error. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Verification")
	bool bVerify = true;

	/** Number of poses compared per animation. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Verification", meta = (ClampMin = "1", ClampMax = "200"))
	int32 SamplesPerAnimation = 12;

	/** A chain whose direction differs by more than this many degrees is reported as failed. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Verification", meta = (ClampMin = "0.0"))
	float ToleranceDegrees = 1.0f;

	FOneClickRetargetOptions()
	{
		OutputFolder.Path = TEXT("/Game/Retargeted");
	}
};

/** Remaining direction error of one mapped bone chain, measured over all verified animations. */
USTRUCT(BlueprintType)
struct ONECLICKRETARGET_API FOneClickRetargetChainError
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Retarget")
	FName TargetChain;

	UPROPERTY(BlueprintReadOnly, Category = "Retarget")
	FName SourceChain;

	UPROPERTY(BlueprintReadOnly, Category = "Retarget")
	float MeanDegrees = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Retarget")
	float MaxDegrees = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Retarget")
	int32 NumSamples = 0;

	/** True when both chains have the same number of bones and the direction of every bone was compared with its partner. */
	UPROPERTY(BlueprintReadOnly, Category = "Retarget")
	bool bExactComparison = false;

	/**
	 * True when the chains have different bone counts or a single bone. Then the first and the last bone are checked:
	 * each has to turn exactly as far as its source bone does over the animation. Bones in between have no partner.
	 */
	UPROPERTY(BlueprintReadOnly, Category = "Retarget")
	bool bEndsOnly = false;
};

/** Everything a one click retarget produced and measured. */
USTRUCT(BlueprintType)
struct ONECLICKRETARGET_API FOneClickRetargetReport
{
	GENERATED_BODY()

	/** True when the retargeter was built and at least the requested animations were exported. */
	UPROPERTY(BlueprintReadOnly, Category = "Retarget")
	bool bSuccess = false;

	/** True when verification ran and every chain stayed within the tolerance. */
	UPROPERTY(BlueprintReadOnly, Category = "Retarget")
	bool bWithinTolerance = false;

	UPROPERTY(BlueprintReadOnly, Category = "Retarget")
	TObjectPtr<UIKRigDefinition> SourceIKRig = nullptr;

	UPROPERTY(BlueprintReadOnly, Category = "Retarget")
	TObjectPtr<UIKRigDefinition> TargetIKRig = nullptr;

	UPROPERTY(BlueprintReadOnly, Category = "Retarget")
	TObjectPtr<UIKRetargeter> Retargeter = nullptr;

	/** Target chains that have no counterpart on the source. Bones in these chains keep their retarget pose. */
	UPROPERTY(BlueprintReadOnly, Category = "Retarget")
	TArray<FName> UnmappedTargetChains;

	UPROPERTY(BlueprintReadOnly, Category = "Retarget")
	int32 NumMappedChains = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Retarget")
	TArray<FAssetData> RetargetedAssets;

	/** The source animation each entry of RetargetedAssets was made from, in the same order. */
	UPROPERTY(BlueprintReadOnly, Category = "Retarget")
	TArray<FAssetData> RetargetedSourceAssets;

	UPROPERTY(BlueprintReadOnly, Category = "Retarget")
	TArray<FOneClickRetargetChainError> ChainErrors;

	UPROPERTY(BlueprintReadOnly, Category = "Retarget")
	int32 NumVerifiedAnimations = 0;

	/** Mapped chains that could not be measured (their bones were not found in the sampled poses). */
	UPROPERTY(BlueprintReadOnly, Category = "Retarget")
	int32 NumUnmeasuredChains = 0;

	/** Target bones that keep their own retarget pose on purpose, for example feet that must stay flat. */
	UPROPERTY(BlueprintReadOnly, Category = "Retarget")
	TArray<FName> BonesKeptInOwnPose;

	UPROPERTY(BlueprintReadOnly, Category = "Retarget")
	float MeanErrorDegrees = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Retarget")
	float MaxErrorDegrees = 0.f;

	/**
	 * Largest angle between the way the source's body and the target's body stand and face (from hips and chest),
	 * over all verified poses. A few degrees are normal between different skeletons; a body turned around is far more.
	 */
	UPROPERTY(BlueprintReadOnly, Category = "Retarget")
	float BodyFacingErrorDegrees = 0.f;

	/** Human readable notes, warnings and errors in the order they happened. */
	UPROPERTY(BlueprintReadOnly, Category = "Retarget")
	TArray<FString> Messages;

	/** Multi line summary of the whole run. */
	FString ToString(float ToleranceDegrees) const;
};
