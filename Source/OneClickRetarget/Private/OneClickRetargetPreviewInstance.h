#pragma once

#include "CoreMinimal.h"
#include "AnimNodes/AnimNode_RetargetPoseFromMesh.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "OneClickRetargetPreviewInstance.generated.h"

class UIKRetargeter;
class USkeletalMeshComponent;

/** Runs a single retarget node: whatever the source component plays comes out retargeted. */
USTRUCT()
struct FOneClickRetargetPreviewProxy : public FAnimInstanceProxy
{
	GENERATED_BODY()

	FOneClickRetargetPreviewProxy() = default;
	FOneClickRetargetPreviewProxy(UAnimInstance* InAnimInstance, FAnimNode_RetargetPoseFromMesh* InRetargetNode);

	virtual void Initialize(UAnimInstance* InAnimInstance) override;
	virtual void CacheBones() override;
	virtual bool Evaluate(FPoseContext& Output) override;
	virtual void UpdateAnimationNode(const FAnimationUpdateContext& InContext) override;
	virtual FAnimNode_Base* GetCustomRootNode() override;
	virtual void GetCustomNodes(TArray<FAnimNode_Base*>& OutNodes) override;

	FAnimNode_RetargetPoseFromMesh* RetargetNode = nullptr;
};

/** Anim instance of the target character in the preview: it follows the source character through an IK Retargeter, live. */
UCLASS(Transient, NotBlueprintable)
class UOneClickRetargetPreviewInstance : public UAnimInstance
{
	GENERATED_BODY()

public:

	void Configure(UIKRetargeter* Retargeter, USkeletalMeshComponent* SourceComponent);

protected:

	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;

	UPROPERTY(Transient)
	FAnimNode_RetargetPoseFromMesh RetargetNode;
};
