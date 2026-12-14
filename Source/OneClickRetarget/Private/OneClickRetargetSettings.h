#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "OneClickRetargetTypes.h"
#include "OneClickRetargetSettings.generated.h"

class USkeletalMesh;

/** What the One Click Retarget window edits. Lives only as long as the window. */
UCLASS(Transient, AutoCollapseCategories = ("Source Bones", "Target Bones"))
class UOneClickRetargetSettings : public UObject
{
	GENERATED_BODY()

public:

	/** The character the animations were made for. */
	UPROPERTY(EditAnywhere, Category = "Meshes")
	TObjectPtr<USkeletalMesh> SourceMesh;

	/** The character that should move the same way. */
	UPROPERTY(EditAnywhere, Category = "Meshes")
	TObjectPtr<USkeletalMesh> TargetMesh;

	/** Moves, turns or scales the source character in the preview. Does not change the retargeted animation. */
	UPROPERTY(EditAnywhere, Category = "Preview")
	FTransform SourceTransform = FTransform::Identity;

	/** Moves, turns or scales the target character in the preview. Does not change the retargeted animation. */
	UPROPERTY(EditAnywhere, Category = "Preview")
	FTransform TargetTransform = FTransform::Identity;

	/** Hold characters that walk through the world in their spot, so both stay in view side by side. */
	UPROPERTY(EditAnywhere, Category = "Preview")
	bool bStayInPlace = true;

	/**
	 * Turn on when the source character is not understood automatically (or understood wrongly) and choose its main
	 * bones below. Turning it on fills in whatever the automatic detection found, as a starting point.
	 */
	UPROPERTY(EditAnywhere, Category = "Source Bones", meta = (DisplayName = "Pick Bones By Hand"))
	bool bPickSourceBonesByHand = false;

	/** The hip bone the spine and both legs hang off. */
	UPROPERTY(EditAnywhere, Category = "Source Bones", meta = (DisplayName = "Pelvis", GetOptions = "GetSourceBoneNames", EditCondition = "bPickSourceBonesByHand"))
	FName SourcePelvis;

	/** The last spine bone, the one the neck and both arms are attached to. Bones between pelvis and chest become the spine. */
	UPROPERTY(EditAnywhere, Category = "Source Bones", meta = (DisplayName = "Chest", GetOptions = "GetSourceBoneNames", EditCondition = "bPickSourceBonesByHand"))
	FName SourceChest;

	/** Optional. Bones between the chest and the head become the neck. */
	UPROPERTY(EditAnywhere, Category = "Source Bones", meta = (DisplayName = "Head", GetOptions = "GetSourceBoneNames", EditCondition = "bPickSourceBonesByHand"))
	FName SourceHead;

	/** First bone of the left arm (the shoulder joint, not the collar bone). */
	UPROPERTY(EditAnywhere, Category = "Source Bones", meta = (DisplayName = "Left Upper Arm", GetOptions = "GetSourceBoneNames", EditCondition = "bPickSourceBonesByHand"))
	FName SourceLeftUpperArm;

	/** The left hand (wrist) bone. */
	UPROPERTY(EditAnywhere, Category = "Source Bones", meta = (DisplayName = "Left Hand", GetOptions = "GetSourceBoneNames", EditCondition = "bPickSourceBonesByHand"))
	FName SourceLeftHand;

	/** First bone of the right arm (the shoulder joint, not the collar bone). */
	UPROPERTY(EditAnywhere, Category = "Source Bones", meta = (DisplayName = "Right Upper Arm", GetOptions = "GetSourceBoneNames", EditCondition = "bPickSourceBonesByHand"))
	FName SourceRightUpperArm;

	/** The right hand (wrist) bone. */
	UPROPERTY(EditAnywhere, Category = "Source Bones", meta = (DisplayName = "Right Hand", GetOptions = "GetSourceBoneNames", EditCondition = "bPickSourceBonesByHand"))
	FName SourceRightHand;

	/** First bone of the left leg. */
	UPROPERTY(EditAnywhere, Category = "Source Bones", meta = (DisplayName = "Left Thigh", GetOptions = "GetSourceBoneNames", EditCondition = "bPickSourceBonesByHand"))
	FName SourceLeftThigh;

	/** The left foot (ankle) bone, or the toe bone when the toes should follow too. */
	UPROPERTY(EditAnywhere, Category = "Source Bones", meta = (DisplayName = "Left Foot", GetOptions = "GetSourceBoneNames", EditCondition = "bPickSourceBonesByHand"))
	FName SourceLeftFoot;

	/** First bone of the right leg. */
	UPROPERTY(EditAnywhere, Category = "Source Bones", meta = (DisplayName = "Right Thigh", GetOptions = "GetSourceBoneNames", EditCondition = "bPickSourceBonesByHand"))
	FName SourceRightThigh;

	/** The right foot (ankle) bone, or the toe bone when the toes should follow too. */
	UPROPERTY(EditAnywhere, Category = "Source Bones", meta = (DisplayName = "Right Foot", GetOptions = "GetSourceBoneNames", EditCondition = "bPickSourceBonesByHand"))
	FName SourceRightFoot;

	/**
	 * Turn on when the target character is not understood automatically (or understood wrongly) and choose its main
	 * bones below. Turning it on fills in whatever the automatic detection found, as a starting point.
	 */
	UPROPERTY(EditAnywhere, Category = "Target Bones", meta = (DisplayName = "Pick Bones By Hand"))
	bool bPickTargetBonesByHand = false;

	/** The hip bone the spine and both legs hang off. */
	UPROPERTY(EditAnywhere, Category = "Target Bones", meta = (DisplayName = "Pelvis", GetOptions = "GetTargetBoneNames", EditCondition = "bPickTargetBonesByHand"))
	FName TargetPelvis;

	/** The last spine bone, the one the neck and both arms are attached to. Bones between pelvis and chest become the spine. */
	UPROPERTY(EditAnywhere, Category = "Target Bones", meta = (DisplayName = "Chest", GetOptions = "GetTargetBoneNames", EditCondition = "bPickTargetBonesByHand"))
	FName TargetChest;

	/** Optional. Bones between the chest and the head become the neck. */
	UPROPERTY(EditAnywhere, Category = "Target Bones", meta = (DisplayName = "Head", GetOptions = "GetTargetBoneNames", EditCondition = "bPickTargetBonesByHand"))
	FName TargetHead;

	/** First bone of the left arm (the shoulder joint, not the collar bone). */
	UPROPERTY(EditAnywhere, Category = "Target Bones", meta = (DisplayName = "Left Upper Arm", GetOptions = "GetTargetBoneNames", EditCondition = "bPickTargetBonesByHand"))
	FName TargetLeftUpperArm;

	/** The left hand (wrist) bone. */
	UPROPERTY(EditAnywhere, Category = "Target Bones", meta = (DisplayName = "Left Hand", GetOptions = "GetTargetBoneNames", EditCondition = "bPickTargetBonesByHand"))
	FName TargetLeftHand;

	/** First bone of the right arm (the shoulder joint, not the collar bone). */
	UPROPERTY(EditAnywhere, Category = "Target Bones", meta = (DisplayName = "Right Upper Arm", GetOptions = "GetTargetBoneNames", EditCondition = "bPickTargetBonesByHand"))
	FName TargetRightUpperArm;

	/** The right hand (wrist) bone. */
	UPROPERTY(EditAnywhere, Category = "Target Bones", meta = (DisplayName = "Right Hand", GetOptions = "GetTargetBoneNames", EditCondition = "bPickTargetBonesByHand"))
	FName TargetRightHand;

	/** First bone of the left leg. */
	UPROPERTY(EditAnywhere, Category = "Target Bones", meta = (DisplayName = "Left Thigh", GetOptions = "GetTargetBoneNames", EditCondition = "bPickTargetBonesByHand"))
	FName TargetLeftThigh;

	/** The left foot (ankle) bone, or the toe bone when the toes should follow too. */
	UPROPERTY(EditAnywhere, Category = "Target Bones", meta = (DisplayName = "Left Foot", GetOptions = "GetTargetBoneNames", EditCondition = "bPickTargetBonesByHand"))
	FName TargetLeftFoot;

	/** First bone of the right leg. */
	UPROPERTY(EditAnywhere, Category = "Target Bones", meta = (DisplayName = "Right Thigh", GetOptions = "GetTargetBoneNames", EditCondition = "bPickTargetBonesByHand"))
	FName TargetRightThigh;

	/** The right foot (ankle) bone, or the toe bone when the toes should follow too. */
	UPROPERTY(EditAnywhere, Category = "Target Bones", meta = (DisplayName = "Right Foot", GetOptions = "GetTargetBoneNames", EditCondition = "bPickTargetBonesByHand"))
	FName TargetRightFoot;

	/** The defaults work without touching anything. Expand to change the output folder, naming or accuracy steps. */
	UPROPERTY(EditAnywhere, Category = "Advanced")
	FOneClickRetargetOptions Options;

	/** Bone names offered in the drop-downs. */
	UFUNCTION()
	TArray<FString> GetSourceBoneNames() const;

	UFUNCTION()
	TArray<FString> GetTargetBoneNames() const;

	/** The picks as the retarget functions take them. */
	FOneClickRetargetManualBones GetManualBones(bool bSource) const;
	void SetManualBones(bool bSource, const FOneClickRetargetManualBones& Bones);

	/** The options with the picked bones filled in. */
	FOneClickRetargetOptions MakeOptions() const;

	static bool IsManualBoneProperty(FName PropertyName, bool& bOutSource);
};
