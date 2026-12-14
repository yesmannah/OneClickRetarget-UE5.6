#include "SOneClickRetargetViewport.h"

#include "AdvancedPreviewScene.h"
#include "AnimPreviewInstance.h"
#include "AnimationRuntime.h"
#include "Animation/AnimSequence.h"
#include "Animation/DebugSkelMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "EditorViewportClient.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "OneClickRetargetPreviewInstance.h"
#include "Retargeter/IKRetargeter.h"

namespace OneClickRetargetViewport
{
	/** Camera, world ticking and skeleton drawing for the preview. */
	class FViewportClient : public FEditorViewportClient
	{
	public:

		FViewportClient(FAdvancedPreviewScene& InPreviewScene, const TSharedRef<SEditorViewport>& InViewport)
			: FEditorViewportClient(nullptr, &InPreviewScene, InViewport)
		{
			SetViewMode(VMI_Lit);
			SetRealtime(true);
			bSetListenerPosition = false;

			// the characters face +Y: look at them from the front
			SetViewLocation(FVector(0.0, 450.0, 120.0));
			SetViewRotation(FRotator(-5.0, -90.0, 0.0));
		}

		virtual void Tick(float DeltaSeconds) override
		{
			FEditorViewportClient::Tick(DeltaSeconds);
			if (PreviewScene)
			{
				PreviewScene->GetWorld()->Tick(LEVELTICK_All, DeltaSeconds);
			}
		}

		/** Draws the skeletons as lines. Motion data often comes on a skeleton without any visible mesh. */
		virtual void Draw(const FSceneView* View, FPrimitiveDrawInterface* PDI) override
		{
			FEditorViewportClient::Draw(View, PDI);
			if (!bDrawBones)
			{
				return;
			}

			static const FLinearColor Colors[] = { FLinearColor(1.f, 0.55f, 0.1f), FLinearColor(0.2f, 0.8f, 1.f) };
			for (int32 CharacterIndex = 0; CharacterIndex < Characters.Num(); ++CharacterIndex)
			{
				const USkeletalMeshComponent* Component = Characters[CharacterIndex];
				const USkeletalMesh* Mesh = Component ? Component->GetSkeletalMeshAsset() : nullptr;
				if (!Mesh || !Component->IsVisible())
				{
					continue;
				}
				const FReferenceSkeleton& RefSkeleton = Mesh->GetRefSkeleton();
				const TArray<FTransform>& BoneTransforms = Component->GetComponentSpaceTransforms();
				const FTransform& ComponentToWorld = Component->GetComponentTransform();
				const FLinearColor& Color = Colors[CharacterIndex % UE_ARRAY_COUNT(Colors)];

				for (int32 BoneIndex = 0; BoneIndex < RefSkeleton.GetNum() && BoneIndex < BoneTransforms.Num(); ++BoneIndex)
				{
					const int32 ParentIndex = RefSkeleton.GetParentIndex(BoneIndex);
					// helper bones (ik_foot_l, ...) hang off the root and would only draw long lines across the floor
					// The same goes for the root: it stays at the origin while the body walks away from it.
					const bool bParentIsRoot = ParentIndex != INDEX_NONE &&
						(RefSkeleton.GetParentIndex(ParentIndex) == INDEX_NONE || RefSkeleton.GetParentIndex(RefSkeleton.GetParentIndex(ParentIndex)) == INDEX_NONE) &&
						BoneTransforms[ParentIndex].GetLocation().Z < 1.0;
					if (ParentIndex == INDEX_NONE || bParentIsRoot || RefSkeleton.GetBoneName(BoneIndex).ToString().StartsWith(TEXT("ik_")))
					{
						continue;
					}
					const FVector Start = ComponentToWorld.TransformPosition(BoneTransforms[ParentIndex].GetLocation());
					const FVector End = ComponentToWorld.TransformPosition(BoneTransforms[BoneIndex].GetLocation());
					PDI->DrawLine(Start, End, Color, SDPG_Foreground, 2.f, 0.f, true);
					PDI->DrawPoint(End, Color, 5.f, SDPG_Foreground);
				}
			}
		}

		TArray<USkeletalMeshComponent*> Characters;
		bool bDrawBones = true;
	};

	/** Size of a character taken from its skeleton, because a mesh may be a placeholder without real geometry. */
	static FBox GetSkeletonBox(const USkeletalMesh* Mesh)
	{
		FBox Box(ForceInit);
		if (Mesh)
		{
			const FReferenceSkeleton& RefSkeleton = Mesh->GetRefSkeleton();
			TArray<FTransform> Globals;
			FAnimationRuntime::FillUpComponentSpaceTransforms(RefSkeleton, RefSkeleton.GetRefBonePose(), Globals);
			for (const FTransform& Global : Globals)
			{
				Box += Global.GetLocation();
			}
		}
		return Box;
	}

	template <typename ComponentType>
	static ComponentType* AddCharacter(FAdvancedPreviewScene& Scene)
	{
		ComponentType* Component = NewObject<ComponentType>(GetTransientPackage(), NAME_None, RF_Transient);
		Component->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
		Component->bTickInEditor = true;
		Component->SetUpdateAnimationInEditor(true);
		Scene.AddComponent(Component, FTransform::Identity);
		Component->SetVisibility(false);
		return Component;
	}
}

void SOneClickRetargetViewport::Construct(const FArguments& InArgs)
{
	// the scene has to exist before the base class asks for the viewport client
	PreviewScene = MakeShared<FAdvancedPreviewScene>(FPreviewScene::ConstructionValues());
	SourceComponent = OneClickRetargetViewport::AddCharacter<UDebugSkelMeshComponent>(*PreviewScene);
	TargetComponent = OneClickRetargetViewport::AddCharacter<USkeletalMeshComponent>(*PreviewScene);

	// the target reads the pose of the source, so the source has to be evaluated first
	TargetComponent->AddTickPrerequisiteComponent(SourceComponent);

	SEditorViewport::Construct(SEditorViewport::FArguments());
}

SOneClickRetargetViewport::~SOneClickRetargetViewport()
{
	if (ViewportClient.IsValid())
	{
		ViewportClient->Viewport = nullptr;
	}
}

TSharedRef<FEditorViewportClient> SOneClickRetargetViewport::MakeEditorViewportClient()
{
	const TSharedRef<OneClickRetargetViewport::FViewportClient> NewClient = MakeShared<OneClickRetargetViewport::FViewportClient>(*PreviewScene, SharedThis(this));
	NewClient->Characters = { SourceComponent, TargetComponent };
	NewClient->bDrawBones = bDrawBones;
	ViewportClient = NewClient;
	return NewClient;
}

void SOneClickRetargetViewport::SetDrawBones(const bool bInDrawBones)
{
	bDrawBones = bInDrawBones;
	if (ViewportClient.IsValid())
	{
		StaticCastSharedPtr<OneClickRetargetViewport::FViewportClient>(ViewportClient)->bDrawBones = bInDrawBones;
	}
}

void SOneClickRetargetViewport::SetMeshes(USkeletalMesh* SourceMesh, USkeletalMesh* TargetMesh)
{
	if (SourceComponent->GetSkeletalMeshAsset() != SourceMesh)
	{
		SourceComponent->EnablePreview(true, nullptr);
		SourceComponent->SetSkeletalMesh(SourceMesh);
		SourceComponent->EnablePreview(true, nullptr);
	}
	SourceComponent->SetVisibility(SourceMesh != nullptr);

	if (TargetComponent->GetSkeletalMeshAsset() != TargetMesh)
	{
		// stands in its reference pose until a retargeter is set
		TargetComponent->SetAnimInstanceClass(nullptr);
		TargetComponent->SetSkeletalMesh(TargetMesh);
	}
	TargetComponent->SetVisibility(TargetMesh != nullptr);

	const FBox SourceBox = OneClickRetargetViewport::GetSkeletonBox(SourceMesh);
	const FBox TargetBox = OneClickRetargetViewport::GetSkeletonBox(TargetMesh);
	const double SourceHeight = SourceBox.IsValid ? SourceBox.Max.Z - FMath::Min(SourceBox.Min.Z, 0.0) : 0.0;
	const double TargetHeight = TargetBox.IsValid ? TargetBox.Max.Z - FMath::Min(TargetBox.Min.Z, 0.0) : 0.0;

	// A skeleton authored in other units (metres instead of centimetres) would be a speck next to the other one.
	// Draw the source at the target's size then; this only affects the preview.
	SourceDisplayScale = 1.f;
	if (SourceHeight > UE_KINDA_SMALL_NUMBER && TargetHeight > UE_KINDA_SMALL_NUMBER)
	{
		const double Ratio = TargetHeight / SourceHeight;
		if (Ratio > 3.0 || Ratio < 1.0 / 3.0)
		{
			SourceDisplayScale = static_cast<float>(Ratio);
		}
	}

	const double Height = FMath::Max(SourceHeight * SourceDisplayScale, TargetHeight);
	const double SourceHalfWidth = SourceBox.IsValid ? FMath::Max(FMath::Abs(SourceBox.Min.X), FMath::Abs(SourceBox.Max.X)) * SourceDisplayScale : 0.0;
	const double TargetHalfWidth = TargetBox.IsValid ? FMath::Max(FMath::Abs(TargetBox.Min.X), FMath::Abs(TargetBox.Max.X)) : 0.0;
	const bool bBoth = SourceMesh && TargetMesh;
	const double Offset = bBoth ? FMath::Max(SourceHalfWidth, TargetHalfWidth) + Height * 0.1 : 0.0;

	// seen from the front, -X is the left side of the screen
	SourceLayoutLocation = FVector(-Offset, 0.0, 0.0);
	TargetLayoutLocation = FVector(Offset, 0.0, 0.0);
	UpdateCharacterTransforms();

	if (ViewportClient.IsValid() && Height > UE_KINDA_SMALL_NUMBER)
	{
		const double HalfWidth = Offset + FMath::Max(SourceHalfWidth, TargetHalfWidth);
		const FBox FocusBox(FVector(-HalfWidth, -Height * 0.25, 0.0), FVector(HalfWidth, Height * 0.25, Height * 1.1));
		ViewportClient->SetViewRotation(FRotator(-5.0, -90.0, 0.0));
		ViewportClient->FocusViewportOnBox(FocusBox, true);
	}
}

void SOneClickRetargetViewport::SetRetargeter(UIKRetargeter* Retargeter)
{
	if (!TargetComponent->GetSkeletalMeshAsset() || !Retargeter)
	{
		TargetComponent->SetAnimInstanceClass(nullptr);
		return;
	}

	// always start from a fresh instance: the retarget node caches everything about the old retargeter
	TargetComponent->SetAnimInstanceClass(nullptr);
	TargetComponent->SetAnimInstanceClass(UOneClickRetargetPreviewInstance::StaticClass());
	if (UOneClickRetargetPreviewInstance* Instance = Cast<UOneClickRetargetPreviewInstance>(TargetComponent->GetAnimInstance()))
	{
		Instance->Configure(Retargeter, SourceComponent);
	}
}

void SOneClickRetargetViewport::SetSourceAnimation(UAnimSequence* Animation)
{
	const USkeletalMesh* Mesh = SourceComponent->GetSkeletalMeshAsset();
	if (!Mesh)
	{
		return;
	}
	// an animation of another skeleton would play garbage: fall back to the reference pose
	const bool bUsable = Animation && Animation->GetSkeleton() == Mesh->GetSkeleton();
	SourceComponent->EnablePreview(true, bUsable ? Animation : nullptr);
	if (SourceComponent->PreviewInstance)
	{
		SourceComponent->PreviewInstance->SetLooping(true);
		SourceComponent->PreviewInstance->SetPosition(0.f, false);
		SourceComponent->PreviewInstance->SetPlaying(bUsable);
	}
	ApplySourceRestPose();
}

void SOneClickRetargetViewport::SetSourceRestPose(const TMap<FName, FQuat>& LocalRotations)
{
	SourceRestPose = LocalRotations;
	ApplySourceRestPose();
}

void SOneClickRetargetViewport::ApplySourceRestPose()
{
	UAnimPreviewInstance* Instance = GetSourceInstance();
	if (!Instance)
	{
		return;
	}
	// the rest pose is only for standing still: an animation must play exactly as it is
	Instance->ResetModifiedBone();
	if (Instance->GetCurrentAsset())
	{
		return;
	}
	for (const TPair<FName, FQuat>& Bone : SourceRestPose)
	{
		FAnimNode_ModifyBone& Modify = Instance->ModifyBone(Bone.Key);
		Modify.Rotation = Bone.Value.Rotator();
		Modify.RotationMode = BMM_Replace;
		Modify.RotationSpace = BCS_ParentBoneSpace;
	}
}

void SOneClickRetargetViewport::SetUserTransforms(const FTransform& SourceTransform, const FTransform& TargetTransform)
{
	SourceUserTransform = SourceTransform;
	TargetUserTransform = TargetTransform;
	UpdateCharacterTransforms();
}

void SOneClickRetargetViewport::SetPelvisBones(const FName SourcePelvis, const FName TargetPelvis)
{
	SourcePelvisBone = SourcePelvis;
	TargetPelvisBone = TargetPelvis;
}

void SOneClickRetargetViewport::UpdateCharacterTransforms()
{
	// How far the pelvis has moved over the ground from where it is in the reference pose. Taking that away again
	// keeps a character that walks through the world standing in its spot.
	const auto GetTravel = [this](const USkeletalMeshComponent* Component, const FName PelvisBone)
	{
		const USkeletalMesh* Mesh = Component->GetSkeletalMeshAsset();
		if (!bStayInPlace || !Mesh || PelvisBone.IsNone())
		{
			return FVector::ZeroVector;
		}
		const FReferenceSkeleton& RefSkeleton = Mesh->GetRefSkeleton();
		const int32 PelvisIndex = RefSkeleton.FindBoneIndex(PelvisBone);
		const TArray<FTransform>& Current = Component->GetComponentSpaceTransforms();
		if (PelvisIndex == INDEX_NONE || !Current.IsValidIndex(PelvisIndex))
		{
			return FVector::ZeroVector;
		}
		FTransform Reference = FTransform::Identity;
		for (int32 BoneIndex = PelvisIndex; BoneIndex != INDEX_NONE; BoneIndex = RefSkeleton.GetParentIndex(BoneIndex))
		{
			Reference = Reference * RefSkeleton.GetRefBonePose()[BoneIndex];
		}
		FVector Travel = Current[PelvisIndex].GetLocation() - Reference.GetLocation();
		Travel.Z = 0.0;
		return Travel;
	};

	const auto Place = [&GetTravel](USkeletalMeshComponent* Component, const FName PelvisBone, const FVector& LayoutLocation, const FTransform& User, const double DisplayScale)
	{
		const FVector Scale = User.GetScale3D() * DisplayScale;
		const FVector Travel = User.GetRotation().RotateVector(GetTravel(Component, PelvisBone) * Scale);
		Component->SetWorldTransform(FTransform(User.GetRotation(), LayoutLocation + User.GetLocation() - Travel, Scale));
	};
	Place(SourceComponent, SourcePelvisBone, SourceLayoutLocation, SourceUserTransform, SourceDisplayScale);
	Place(TargetComponent, TargetPelvisBone, TargetLayoutLocation, TargetUserTransform, 1.0);
}

void SOneClickRetargetViewport::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SEditorViewport::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	UpdateCharacterTransforms();
}

UAnimPreviewInstance* SOneClickRetargetViewport::GetSourceInstance() const
{
	return SourceComponent && SourceComponent->GetSkeletalMeshAsset() ? SourceComponent->PreviewInstance.Get() : nullptr;
}

bool SOneClickRetargetViewport::HasAnimation() const
{
	UAnimPreviewInstance* Instance = GetSourceInstance();
	return Instance && Instance->GetCurrentAsset() != nullptr;
}

bool SOneClickRetargetViewport::IsPlaying() const
{
	UAnimPreviewInstance* Instance = GetSourceInstance();
	return Instance && Instance->GetCurrentAsset() && Instance->IsPlaying();
}

void SOneClickRetargetViewport::SetPlaying(const bool bPlaying)
{
	UAnimPreviewInstance* Instance = GetSourceInstance();
	if (Instance && Instance->GetCurrentAsset())
	{
		Instance->SetPlaying(bPlaying);
	}
}

float SOneClickRetargetViewport::GetLength() const
{
	UAnimPreviewInstance* Instance = GetSourceInstance();
	return Instance && Instance->GetCurrentAsset() ? Instance->GetLength() : 0.f;
}

float SOneClickRetargetViewport::GetTime() const
{
	UAnimPreviewInstance* Instance = GetSourceInstance();
	return Instance && Instance->GetCurrentAsset() ? Instance->GetCurrentTime() : 0.f;
}

void SOneClickRetargetViewport::SetTime(const float Time)
{
	UAnimPreviewInstance* Instance = GetSourceInstance();
	if (Instance && Instance->GetCurrentAsset())
	{
		Instance->SetPosition(FMath::Clamp(Time, 0.f, Instance->GetLength()), false);
	}
}
