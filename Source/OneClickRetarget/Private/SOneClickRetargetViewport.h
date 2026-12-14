#pragma once

#include "CoreMinimal.h"
#include "SEditorViewport.h"

class FAdvancedPreviewScene;
class UAnimPreviewInstance;
class UAnimSequence;
class UDebugSkelMeshComponent;
class UIKRetargeter;
class USkeletalMesh;
class USkeletalMeshComponent;

/**
 * 3D preview inside the window: the source character on the left, the target character on the right.
 * The source plays the picked animation, the target follows it live through the retargeter.
 */
class SOneClickRetargetViewport : public SEditorViewport
{
public:

	SLATE_BEGIN_ARGS(SOneClickRetargetViewport) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual ~SOneClickRetargetViewport() override;

	/** Shows the two characters side by side in their reference pose. Either one may be null. */
	void SetMeshes(USkeletalMesh* SourceMesh, USkeletalMesh* TargetMesh);

	/** Makes the target follow the source through this retargeter. Null leaves the target in its reference pose. */
	void SetRetargeter(UIKRetargeter* Retargeter);

	/** Plays an animation on the source character. Null puts it back into its rest pose. */
	void SetSourceAnimation(UAnimSequence* Animation);

	/** Local bone rotations the source stands in while no animation plays (the T-pose of the retargeter). */
	void SetSourceRestPose(const TMap<FName, FQuat>& LocalRotations);

	/** Extra placement of the two characters on top of the automatic side by side layout. Preview only. */
	void SetUserTransforms(const FTransform& SourceTransform, const FTransform& TargetTransform);

	/** With pelvis bones set and staying in place on, a character that walks away is held where it stands. */
	void SetPelvisBones(FName SourcePelvis, FName TargetPelvis);
	void SetStayInPlace(bool bInStayInPlace) { bStayInPlace = bInStayInPlace; }

	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;

	bool HasAnimation() const;
	bool IsPlaying() const;
	void SetPlaying(bool bPlaying);
	float GetLength() const;
	float GetTime() const;
	void SetTime(float Time);

	/** Not 1 when the source is drawn larger or smaller so both characters have a comparable size on screen. */
	float GetSourceDisplayScale() const { return SourceDisplayScale; }

	/** Skeletons drawn as lines on top of the characters: orange is the source, blue the target. */
	void SetDrawBones(bool bInDrawBones);
	bool GetDrawBones() const { return bDrawBones; }

protected:

	virtual TSharedRef<FEditorViewportClient> MakeEditorViewportClient() override;

private:

	UAnimPreviewInstance* GetSourceInstance() const;

	TSharedPtr<FAdvancedPreviewScene> PreviewScene;
	TSharedPtr<FEditorViewportClient> ViewportClient;

	// both are owned and kept alive by the preview scene
	UDebugSkelMeshComponent* SourceComponent = nullptr;
	USkeletalMeshComponent* TargetComponent = nullptr;

	void ApplySourceRestPose();
	void UpdateCharacterTransforms();

	TMap<FName, FQuat> SourceRestPose;
	FTransform SourceUserTransform = FTransform::Identity;
	FTransform TargetUserTransform = FTransform::Identity;
	FVector SourceLayoutLocation = FVector::ZeroVector;
	FVector TargetLayoutLocation = FVector::ZeroVector;
	FName SourcePelvisBone;
	FName TargetPelvisBone;

	float SourceDisplayScale = 1.f;
	bool bDrawBones = true;
	bool bStayInPlace = true;
};
