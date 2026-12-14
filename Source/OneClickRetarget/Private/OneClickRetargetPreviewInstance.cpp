#include "OneClickRetargetPreviewInstance.h"

#include "Components/SkeletalMeshComponent.h"
#include "Retargeter/IKRetargetProcessor.h"
#include "Retargeter/IKRetargeter.h"

FOneClickRetargetPreviewProxy::FOneClickRetargetPreviewProxy(UAnimInstance* InAnimInstance, FAnimNode_RetargetPoseFromMesh* InRetargetNode)
	: FAnimInstanceProxy(InAnimInstance)
	, RetargetNode(InRetargetNode)
{
}

void FOneClickRetargetPreviewProxy::Initialize(UAnimInstance* InAnimInstance)
{
	FAnimInstanceProxy::Initialize(InAnimInstance);
	FAnimationInitializeContext Context(this);
	RetargetNode->Initialize_AnyThread(Context);
}

void FOneClickRetargetPreviewProxy::CacheBones()
{
	if (bBoneCachesInvalidated)
	{
		FAnimationCacheBonesContext Context(this);
		RetargetNode->CacheBones_AnyThread(Context);
		bBoneCachesInvalidated = false;
	}
}

bool FOneClickRetargetPreviewProxy::Evaluate(FPoseContext& Output)
{
	RetargetNode->Evaluate_AnyThread(Output);
	return true;
}

void FOneClickRetargetPreviewProxy::UpdateAnimationNode(const FAnimationUpdateContext& InContext)
{
	RetargetNode->Update_AnyThread(InContext);
}

FAnimNode_Base* FOneClickRetargetPreviewProxy::GetCustomRootNode()
{
	return RetargetNode;
}

void FOneClickRetargetPreviewProxy::GetCustomNodes(TArray<FAnimNode_Base*>& OutNodes)
{
	OutNodes.Add(RetargetNode);
}

void UOneClickRetargetPreviewInstance::Configure(UIKRetargeter* Retargeter, USkeletalMeshComponent* SourceComponent)
{
	RetargetNode.IKRetargeterAsset = Retargeter;
	RetargetNode.RetargetFrom = ERetargetSourceMode::CustomSkeletalMeshComponent;
	RetargetNode.SourceMeshComponent = SourceComponent;
	if (FIKRetargetProcessor* Processor = RetargetNode.GetRetargetProcessor())
	{
		Processor->SetNeedsInitialized();
	}
}

FAnimInstanceProxy* UOneClickRetargetPreviewInstance::CreateAnimInstanceProxy()
{
	return new FOneClickRetargetPreviewProxy(this, &RetargetNode);
}
