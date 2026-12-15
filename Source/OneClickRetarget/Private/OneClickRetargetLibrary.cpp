#include "OneClickRetargetLibrary.h"

#include "OneClickRetargetCharacterizer.h"

#include "AnimPose.h"
#include "AnimationRuntime.h"
#include "AssetCompilingManager.h"
#include "Animation/AnimData/IAnimationDataController.h"
#include "Animation/AnimData/IAnimationDataModel.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimationAsset.h"
#include "Animation/Skeleton.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Engine/SkeletalMesh.h"
#include "FileHelpers.h"
#include "Framework/Application/SlateApplication.h"
#include "Misc/CoreMisc.h"
#include "Misc/PackageName.h"
#include "Misc/ScopedSlowTask.h"
#include "ObjectTools.h"
#include "ReferenceSkeleton.h"
#include "SkeletalMeshTypes.h"
#include "UObject/GCObjectScopeGuard.h"
#include "UObject/Package.h"

#include "Rig/IKRigDefinition.h"
#include "RigEditor/IKRigAutoCharacterizer.h"
#include "RigEditor/IKRigAutoFBIK.h"
#include "RigEditor/IKRigController.h"
#include "Retargeter/IKRetargeter.h"
#include "Retargeter/RetargetOps/FKChainsOp.h"
#include "Retargeter/RetargetOps/PinBoneOp.h"
#include "Retargeter/RetargetOps/RootMotionGeneratorOp.h"
#include "Retargeter/RetargetOps/RunIKRigOp.h"
#include "RetargetEditor/IKRetargetBatchOperation.h"
#include "RetargetEditor/IKRetargeterController.h"
#include "RetargetEditor/IKRetargeterPoseGenerator.h"

DEFINE_LOG_CATEGORY_STATIC(LogOneClickRetarget, Log, All);

#define LOCTEXT_NAMESPACE "OneClickRetarget"

namespace OneClickRetarget
{
	static void Note(FOneClickRetargetReport& Report, const FString& Message)
	{
		Report.Messages.Add(Message);
		UE_LOG(LogOneClickRetarget, Log, TEXT("%s"), *Message);
	}

	static void Warn(FOneClickRetargetReport& Report, const FString& Message)
	{
		Report.Messages.Add(TEXT("WARNING: ") + Message);
		UE_LOG(LogOneClickRetarget, Warning, TEXT("%s"), *Message);
	}

	static void Fail(FOneClickRetargetReport& Report, const FString& Message)
	{
		Report.Messages.Add(TEXT("ERROR: ") + Message);
		UE_LOG(LogOneClickRetarget, Error, TEXT("%s"), *Message);
	}

	static FString GetOutputFolder(const FOneClickRetargetOptions& Options)
	{
		FString Folder = Options.OutputFolder.Path;
		Folder.TrimStartAndEndInline();
		while (Folder.EndsWith(TEXT("/")))
		{
			Folder.LeftChopInline(1);
		}
		if (Folder.IsEmpty())
		{
			Folder = TEXT("/Game/Retargeted");
		}
		if (!Folder.StartsWith(TEXT("/")))
		{
			Folder = TEXT("/Game/") + Folder;
		}
		return Folder;
	}

	/** Creates a fresh asset, or re-creates it in place when an asset of the same type already lives there. */
	template <typename AssetType>
	static AssetType* CreateAsset(const FString& Folder, const FString& DesiredName, const bool bPersistent, FOneClickRetargetReport& Report)
	{
		if (!bPersistent)
		{
			const FName Name = MakeUniqueObjectName(GetTransientPackage(), AssetType::StaticClass(), FName(*DesiredName));
			return NewObject<AssetType>(GetTransientPackage(), Name, RF_Public | RF_Transient);
		}

		const FString AssetName = ObjectTools::SanitizeObjectName(DesiredName);
		const FString PackageName = Folder / AssetName;
		if (!FPackageName::IsValidLongPackageName(PackageName))
		{
			Fail(Report, FString::Printf(TEXT("'%s' is not a valid content path."), *PackageName));
			return nullptr;
		}

		UPackage* Package = CreatePackage(*PackageName);
		if (!Package)
		{
			Fail(Report, FString::Printf(TEXT("Could not create package '%s'."), *PackageName));
			return nullptr;
		}
		Package->FullyLoad();

		UObject* Existing = StaticFindObject(UObject::StaticClass(), Package, *AssetName);
		if (Existing && !Existing->IsA<AssetType>())
		{
			Fail(Report, FString::Printf(TEXT("'%s' already exists and is a %s. Pick another output folder."), *PackageName, *Existing->GetClass()->GetName()));
			return nullptr;
		}

		AssetType* Asset = NewObject<AssetType>(Package, *AssetName, RF_Public | RF_Standalone | RF_Transactional);
		if (!Existing)
		{
			FAssetRegistryModule::AssetCreated(Asset);
		}
		Package->MarkPackageDirty();
		return Asset;
	}

	static FString DescribeCharacterization(const FAutoCharacterizeResults& Results)
	{
		if (Results.bUsedTemplate)
		{
			return FString::Printf(TEXT("matched template '%s' (%d bones, %.0f%% of the template)"),
				*Results.BestTemplateName.ToString(),
				Results.BestNumMatchingBones,
				Results.BestPercentageOfTemplateScore * 100.f);
		}
		return TEXT("no known template matched, chains were generated procedurally");
	}

	/** Builds an IK Rig for one mesh. Returns null when no usable retarget definition could be generated. */
	static UIKRigDefinition* BuildIKRig(
		USkeletalMesh* Mesh,
		const TCHAR* Role,
		const FString& Folder,
		const FOneClickRetargetOptions& Options,
		const FOneClickRetargetManualBones& ManualBones,
		FAutoCharacterizeResults& OutCharacterization,
		FOneClickRetargetReport& Report)
	{
		UIKRigDefinition* IKRig = CreateAsset<UIKRigDefinition>(Folder, TEXT("IKRig_") + Mesh->GetName(), Options.bKeepRetargetAssets, Report);
		if (!IKRig)
		{
			return nullptr;
		}

		const UIKRigController* Controller = UIKRigController::GetController(IKRig);
		if (!Controller || !Controller->SetSkeletalMesh(Mesh))
		{
			Fail(Report, FString::Printf(TEXT("%s mesh '%s' could not be loaded into an IK Rig."), Role, *Mesh->GetName()));
			return nullptr;
		}

		FRetargetDefinition& Definition = OutCharacterization.AutoRetargetDefinition.RetargetDefinition;
		FString HowItWasFound;
		if (ManualBones.bEnabled)
		{
			// the user picked the bones: no guessing, and no falling back to a guess when the picks do not work
			FString WhyNot;
			if (!BuildDefinitionFromManualBones(Mesh, ManualBones, Definition, WhyNot))
			{
				Fail(Report, FString::Printf(TEXT("%s '%s': the bones picked by hand cannot be used: %s."), Role, *Mesh->GetName(), *WhyNot));
				return nullptr;
			}
			HowItWasFound = TEXT("bones picked by hand");
		}
		else
		{
		Controller->AutoGenerateRetargetDefinition(OutCharacterization);

		// The engine recognises skeletons by a list of known naming conventions. When that did not give a pelvis,
		// a spine and four limbs, read the same parts off the shape of the bone hierarchy instead.
		const auto HasChain = [&Definition](const TCHAR* ChainName)
		{
			return Definition.BoneChains.ContainsByPredicate([ChainName](const FBoneChain& Chain) { return Chain.ChainName == FName(ChainName); });
		};
		const bool bEngineResultUsable = !Definition.RootBone.IsNone() &&
			HasChain(TEXT("Spine")) && HasChain(TEXT("LeftArm")) && HasChain(TEXT("RightArm")) && HasChain(TEXT("LeftLeg")) && HasChain(TEXT("RightLeg"));
		HowItWasFound = DescribeCharacterization(OutCharacterization);
		if (!bEngineResultUsable)
		{
			FRetargetDefinition FromHierarchy;
			FString WhyNot;
			if (!BuildDefinitionFromHierarchy(Mesh, FromHierarchy, WhyNot))
			{
				Warn(Report, FString::Printf(TEXT("%s '%s' could not be read from its bone hierarchy either: %s. Its bones were written to the Output Log."), Role, *Mesh->GetName(), *WhyNot));
				LogHierarchy(Mesh);
			}
			else
			{
				OutCharacterization.AutoRetargetDefinition = FAutoRetargetDefinition();
				OutCharacterization.AutoRetargetDefinition.RetargetDefinition = FromHierarchy;
				OutCharacterization.MissingBones.Reset();
				HowItWasFound = TEXT("unknown naming convention, body parts were found from the shape of the bone hierarchy");
			}
		}
		}
		Controller->SetRetargetDefinition(Definition);

		Note(Report, FString::Printf(TEXT("%s '%s': %s, %d chains, pelvis '%s'."),
			Role, *Mesh->GetName(), *HowItWasFound, Definition.BoneChains.Num(), *Definition.RootBone.ToString()));

		if (Definition.BoneChains.IsEmpty() || Definition.RootBone.IsNone())
		{
			Fail(Report, FString::Printf(TEXT("%s mesh '%s' has a skeleton that could not be characterized automatically (no pelvis or no chains found). Open '%s Bones' in the panel, turn on 'Pick Bones By Hand' and choose the bones yourself."), Role, *Mesh->GetName(), Role));
			return nullptr;
		}

		if (!OutCharacterization.MissingBones.IsEmpty())
		{
			Warn(Report, FString::Printf(TEXT("%s '%s' is missing %d bones of the matched template. Chains using them are skipped."),
				Role, *Mesh->GetName(), OutCharacterization.MissingBones.Num()));
		}

		FAutoFBIKResults IKResults;
		Controller->AutoGenerateFBIK(IKResults);
		if (IKResults.Outcome != EAutoFBIKResult::AllOk && Options.bEnableIK)
		{
			Warn(Report, FString::Printf(TEXT("Full body IK could not be set up completely for %s '%s'. The IK pass may have no effect."), Role, *Mesh->GetName()));
		}

		return IKRig;
	}

	/** Bones of a retarget chain, ordered from the start bone to the end bone. */
	static bool GetChainBones(const UIKRigDefinition* IKRig, const USkeletalMesh* Mesh, const FName ChainName, TArray<FName>& OutBones)
	{
		OutBones.Reset();
		const FBoneChain* Chain = IKRig->GetRetargetChains().FindByPredicate([ChainName](const FBoneChain& Other)
		{
			return Other.ChainName == ChainName;
		});
		if (!Chain)
		{
			return false;
		}

		const FReferenceSkeleton& RefSkeleton = Mesh->GetRefSkeleton();
		const int32 StartIndex = RefSkeleton.FindBoneIndex(Chain->StartBone.BoneName);
		int32 BoneIndex = RefSkeleton.FindBoneIndex(Chain->EndBone.BoneName);
		if (StartIndex == INDEX_NONE || BoneIndex == INDEX_NONE)
		{
			return false;
		}

		while (BoneIndex != INDEX_NONE)
		{
			OutBones.Insert(RefSkeleton.GetBoneName(BoneIndex), 0);
			if (BoneIndex == StartIndex)
			{
				return true;
			}
			BoneIndex = RefSkeleton.GetParentIndex(BoneIndex);
		}

		// the end bone is not below the start bone
		OutBones.Reset();
		return false;
	}

	/**
	 * A leg that ends at the ankle on one skeleton and at the toes on the other is the same leg with one bone more.
	 * The engine spreads rotations over such chains by length, which bends the knee differently on the target.
	 * When the extra bones are only a short tail at the end, the longer chain is cut to the same bone count,
	 * so every bone gets a partner and can be aligned and copied one to one.
	 */
	static void MatchChainBoneCounts(
		const UIKRigDefinition* SourceIKRig,
		const UIKRigDefinition* TargetIKRig,
		const USkeletalMesh* SourceMesh,
		const USkeletalMesh* TargetMesh,
		FOneClickRetargetReport& Report)
	{
		// the part that is cut off may be at most this much of the chain's length
		constexpr double MaxTailFraction = 0.25;

		TArray<FName> ChainNames;
		for (const FBoneChain& Chain : TargetIKRig->GetRetargetChains())
		{
			ChainNames.Add(Chain.ChainName);
		}

		for (const FName ChainName : ChainNames)
		{
			TArray<FName> SourceBones;
			TArray<FName> TargetBones;
			if (!GetChainBones(SourceIKRig, SourceMesh, ChainName, SourceBones) ||
				!GetChainBones(TargetIKRig, TargetMesh, ChainName, TargetBones) ||
				SourceBones.Num() == TargetBones.Num() ||
				FMath::Min(SourceBones.Num(), TargetBones.Num()) < 2)
			{
				continue;
			}

			const bool bTargetIsLonger = TargetBones.Num() > SourceBones.Num();
			const TArray<FName>& LongerBones = bTargetIsLonger ? TargetBones : SourceBones;
			const int32 NumToKeep = FMath::Min(SourceBones.Num(), TargetBones.Num());
			const UIKRigDefinition* LongerRig = bTargetIsLonger ? TargetIKRig : SourceIKRig;
			const FReferenceSkeleton& RefSkeleton = (bTargetIsLonger ? TargetMesh : SourceMesh)->GetRefSkeleton();

			TArray<FTransform> Globals;
			FAnimationRuntime::FillUpComponentSpaceTransforms(RefSkeleton, RefSkeleton.GetRefBonePose(), Globals);

			double TotalLength = 0.0;
			double KeptLength = 0.0;
			for (int32 Index = 0; Index + 1 < LongerBones.Num(); ++Index)
			{
				const int32 From = RefSkeleton.FindBoneIndex(LongerBones[Index]);
				const int32 To = RefSkeleton.FindBoneIndex(LongerBones[Index + 1]);
				const double Length = FVector::Dist(Globals[From].GetLocation(), Globals[To].GetLocation());
				TotalLength += Length;
				if (Index + 1 < NumToKeep)
				{
					KeptLength += Length;
				}
			}
			if (TotalLength <= UE_KINDA_SMALL_NUMBER || 1.0 - KeptLength / TotalLength > MaxTailFraction)
			{
				continue;
			}

			const FName NewEndBone = LongerBones[NumToKeep - 1];
			const UIKRigController* Controller = UIKRigController::GetController(LongerRig);
			if (Controller && Controller->SetRetargetChainEndBone(ChainName, NewEndBone))
			{
				Note(Report, FString::Printf(TEXT("Chain '%s': %s has %d bones, %s has %d. The %s chain now ends at '%s' so every bone has a partner ('%s' and below keep their own pose)."),
					*ChainName.ToString(),
					bTargetIsLonger ? TEXT("target") : TEXT("source"), LongerBones.Num(),
					bTargetIsLonger ? TEXT("source") : TEXT("target"), NumToKeep,
					bTargetIsLonger ? TEXT("target") : TEXT("source"),
					*NewEndBone.ToString(),
					*LongerBones[NumToKeep].ToString()));
			}
		}
	}

	/** Component space transforms of a mesh standing in the given retarget pose (reference pose plus the stored rotation offsets). */
	static void ComputeRetargetPoseGlobals(const USkeletalMesh* Mesh, const FIKRetargetPose& RetargetPose, TArray<FTransform>& OutGlobals)
	{
		const FReferenceSkeleton& RefSkeleton = Mesh->GetRefSkeleton();
		const TArray<FTransform>& RefLocals = RefSkeleton.GetRefBonePose();
		const int32 NumBones = RefSkeleton.GetNum();

		OutGlobals.SetNum(NumBones);
		for (int32 BoneIndex = 0; BoneIndex < NumBones; ++BoneIndex)
		{
			FTransform Local = RefLocals[BoneIndex];
			const FQuat Delta = RetargetPose.GetDeltaRotationForBone(RefSkeleton.GetBoneName(BoneIndex));
			Local.SetRotation((Local.GetRotation() * Delta).GetNormalized());

			const int32 ParentIndex = RefSkeleton.GetParentIndex(BoneIndex);
			OutGlobals[BoneIndex] = ParentIndex == INDEX_NONE ? Local : Local * OutGlobals[ParentIndex];
		}
	}

	static bool GetSegmentDirection(const FReferenceSkeleton& RefSkeleton, const TArray<FTransform>& Globals, const FName From, const FName To, FVector& OutDirection)
	{
		const int32 FromIndex = RefSkeleton.FindBoneIndex(From);
		const int32 ToIndex = RefSkeleton.FindBoneIndex(To);
		if (FromIndex == INDEX_NONE || ToIndex == INDEX_NONE)
		{
			return false;
		}
		OutDirection = Globals[ToIndex].GetLocation() - Globals[FromIndex].GetLocation();
		// a skeleton that carries a scale can be tiny in its own units: any length that is not zero has a direction
		return OutDirection.Normalize(1e-16);
	}

	/**
	 * Which way a body stands and faces: X runs from the right hip to the left hip, Z from the pelvis up to the chest.
	 * @param GetLocation gives the position of a bone, false when it does not have one
	 */
	static bool GetBodyFrame(
		const UIKRigDefinition* IKRig,
		const USkeletalMesh* Mesh,
		const TFunctionRef<bool(FName, FVector&)> GetLocation,
		FQuat& OutFrame)
	{
		TArray<FName> LeftLeg;
		TArray<FName> RightLeg;
		TArray<FName> Spine;
		if (!GetChainBones(IKRig, Mesh, TEXT("LeftLeg"), LeftLeg) ||
			!GetChainBones(IKRig, Mesh, TEXT("RightLeg"), RightLeg) ||
			!GetChainBones(IKRig, Mesh, TEXT("Spine"), Spine))
		{
			return false;
		}

		FVector Pelvis;
		FVector Left;
		FVector Right;
		FVector Chest;
		if (!GetLocation(IKRig->GetPelvis(), Pelvis) || !GetLocation(LeftLeg[0], Left) || !GetLocation(RightLeg[0], Right) || !GetLocation(Spine.Last(), Chest))
		{
			return false;
		}

		FVector Side = Left - Right;
		FVector Up = Chest - Pelvis;
		if (!Side.Normalize(1e-16) || !Up.Normalize(1e-16) || FMath::Abs(FVector::DotProduct(Side, Up)) > 0.95)
		{
			return false;
		}
		OutFrame = FRotationMatrix::MakeFromXZ(Side, Up).ToQuat();
		return true;
	}

	/**
	 * The engine's retargeter copies how far every bone turns in the space both characters share. That only gives the
	 * same motion when both stand and face the same way in their starting pose. A target that was modelled facing
	 * backwards, or that was imported lying on its back, would have its arms and legs follow the source while its body
	 * stays turned. Such a target has its pelvis turned in its starting pose, so it stands like the source.
	 * @return how far the target was turned in degrees, 0 when it already stood like the source
	 */
	static double AlignBodyFrames(
		const UIKRetargeterController* Controller,
		const USkeletalMesh* SourceMesh,
		const USkeletalMesh* TargetMesh,
		const UIKRigDefinition* SourceIKRig,
		const UIKRigDefinition* TargetIKRig)
	{
		// characters that stand the same way are a few degrees apart; a quarter turn or more is a different way to stand
		constexpr double MinTurnDegrees = 20.0;

		TArray<FTransform> SourceGlobals;
		TArray<FTransform> TargetGlobals;
		ComputeRetargetPoseGlobals(SourceMesh, Controller->GetCurrentRetargetPose(ERetargetSourceOrTarget::Source), SourceGlobals);
		ComputeRetargetPoseGlobals(TargetMesh, Controller->GetCurrentRetargetPose(ERetargetSourceOrTarget::Target), TargetGlobals);

		const auto LocationIn = [](const USkeletalMesh* Mesh, const TArray<FTransform>& Globals)
		{
			return [Mesh, &Globals](const FName BoneName, FVector& OutLocation)
			{
				const int32 BoneIndex = Mesh->GetRefSkeleton().FindBoneIndex(BoneName);
				if (BoneIndex == INDEX_NONE)
				{
					return false;
				}
				OutLocation = Globals[BoneIndex].GetLocation();
				return true;
			};
		};

		FQuat SourceFrame;
		FQuat TargetFrame;
		if (!GetBodyFrame(SourceIKRig, SourceMesh, LocationIn(SourceMesh, SourceGlobals), SourceFrame) ||
			!GetBodyFrame(TargetIKRig, TargetMesh, LocationIn(TargetMesh, TargetGlobals), TargetFrame))
		{
			return 0.0;
		}

		const double Degrees = FMath::RadiansToDegrees(SourceFrame.AngularDistance(TargetFrame));
		const FReferenceSkeleton& TargetRefSkeleton = TargetMesh->GetRefSkeleton();
		const FName PelvisName = TargetIKRig->GetPelvis();
		const int32 PelvisIndex = TargetRefSkeleton.FindBoneIndex(PelvisName);
		if (Degrees < MinTurnDegrees || PelvisIndex == INDEX_NONE)
		{
			return 0.0;
		}

		const FQuat Turn = SourceFrame * TargetFrame.Inverse();
		const int32 ParentIndex = TargetRefSkeleton.GetParentIndex(PelvisIndex);
		const FQuat ParentGlobalRotation = ParentIndex == INDEX_NONE ? FQuat::Identity : TargetGlobals[ParentIndex].GetRotation();
		const FQuat NewGlobalRotation = Turn * TargetGlobals[PelvisIndex].GetRotation();
		const FQuat NewLocalRotation = ParentGlobalRotation.Inverse() * NewGlobalRotation;
		const FQuat NewDelta = (TargetRefSkeleton.GetRefBonePose()[PelvisIndex].GetRotation().Inverse() * NewLocalRotation).GetNormalized();
		Controller->SetRotationOffsetForRetargetPoseBone(PelvisName, NewDelta, ERetargetSourceOrTarget::Target);
		return Degrees;
	}

	/**
	 * Puts one character into a T-pose in its retarget pose: arms and fingers straight out to the side, legs straight
	 * down. Every character starts from the same pose then, whatever pose it was modelled in (A-pose, T-pose, relaxed).
	 */
	static void ApplyTPose(
		const UIKRetargeterController* Controller,
		const ERetargetSourceOrTarget SourceOrTarget,
		const USkeletalMesh* Mesh,
		const UIKRigDefinition* IKRig,
		const TArray<FName>& BonesToLeaveAlone)
	{
		struct FPosedChain
		{
			TArray<FName> Bones;
			FVector Direction = FVector::ZeroVector;
			int32 NumSegments = 0;
			int32 SortKey = 0;
		};

		const FReferenceSkeleton& RefSkeleton = Mesh->GetRefSkeleton();
		const TArray<FTransform>& RefLocals = RefSkeleton.GetRefBonePose();

		TArray<FTransform> Globals;
		ComputeRetargetPoseGlobals(Mesh, Controller->GetCurrentRetargetPose(SourceOrTarget), Globals);
		const int32 PelvisIndex = RefSkeleton.FindBoneIndex(IKRig->GetPelvis());
		const double CentreX = PelvisIndex != INDEX_NONE ? Globals[PelvisIndex].GetLocation().X : 0.0;

		TArray<FPosedChain> Chains;
		for (const FBoneChain& RigChain : IKRig->GetRetargetChains())
		{
			const FString ChainName = RigChain.ChainName.ToString();
			const bool bLeft = ChainName.StartsWith(TEXT("Left"));
			if (!bLeft && !ChainName.StartsWith(TEXT("Right")))
			{
				continue;
			}
			const FString Part = ChainName.RightChop(bLeft ? 4 : 5);
			const bool bArm = Part == TEXT("Arm");
			const bool bLeg = Part == TEXT("Leg");
			const bool bFinger = Part == TEXT("Index") || Part == TEXT("Middle") || Part == TEXT("Ring") || Part == TEXT("Pinky");
			if (!bArm && !bLeg && !bFinger)
			{
				continue;
			}

			FPosedChain Chain;
			if (!GetChainBones(IKRig, Mesh, RigChain.ChainName, Chain.Bones) || Chain.Bones.Num() < 2)
			{
				continue;
			}
			Chain.SortKey = RefSkeleton.FindBoneIndex(Chain.Bones[0]);
			if (bLeg)
			{
				// thigh and shin only: the foot keeps pointing forward
				Chain.Direction = FVector(0.0, 0.0, -1.0);
				Chain.NumSegments = FMath::Min(2, Chain.Bones.Num() - 1);
			}
			else
			{
				// out to whichever side the arm is on
				const int32 EndIndex = RefSkeleton.FindBoneIndex(Chain.Bones.Last());
				const double SideX = Globals[EndIndex].GetLocation().X - CentreX;
				Chain.Direction = FVector(FMath::IsNearlyZero(SideX, 0.01) ? (bLeft ? 1.0 : -1.0) : FMath::Sign(SideX), 0.0, 0.0);
				Chain.NumSegments = Chain.Bones.Num() - 1;
			}
			Chains.Add(MoveTemp(Chain));
		}

		// parents first: turning a bone moves everything below it
		Chains.Sort([](const FPosedChain& A, const FPosedChain& B) { return A.SortKey < B.SortKey; });

		for (const FPosedChain& Chain : Chains)
		{
			for (int32 Index = 0; Index < Chain.NumSegments; ++Index)
			{
				const FName BoneName = Chain.Bones[Index];
				if (BonesToLeaveAlone.Contains(BoneName))
				{
					continue;
				}
				ComputeRetargetPoseGlobals(Mesh, Controller->GetCurrentRetargetPose(SourceOrTarget), Globals);

				FVector CurrentDirection;
				if (!GetSegmentDirection(RefSkeleton, Globals, BoneName, Chain.Bones[Index + 1], CurrentDirection))
				{
					continue;
				}
				if (FVector::DotProduct(CurrentDirection, Chain.Direction) > 0.9999995)
				{
					continue;
				}

				const int32 BoneIndex = RefSkeleton.FindBoneIndex(BoneName);
				const int32 ParentIndex = RefSkeleton.GetParentIndex(BoneIndex);
				const FQuat ParentGlobalRotation = ParentIndex == INDEX_NONE ? FQuat::Identity : Globals[ParentIndex].GetRotation();
				const FQuat NewGlobalRotation = FQuat::FindBetweenNormals(CurrentDirection, Chain.Direction) * Globals[BoneIndex].GetRotation();
				const FQuat NewLocalRotation = ParentGlobalRotation.Inverse() * NewGlobalRotation;
				const FQuat NewDelta = (RefLocals[BoneIndex].GetRotation().Inverse() * NewLocalRotation).GetNormalized();
				Controller->SetRotationOffsetForRetargetPoseBone(BoneName, NewDelta, SourceOrTarget);
			}
		}
	}

	/**
	 * A target chain of one bone that stands for several source bones (one neck bone for two) has no partner bone,
	 * but it does have a direction: from itself to the first bone of the chain that hangs off it (the head).
	 * On the source the same stretch runs from the first bone of the chain to the first bone of the matching next chain.
	 * When such a next chain exists, the bone lists are replaced by those two bones on each side, so the stretch can
	 * be aligned, corrected and measured like any chain with matching bone counts.
	 */
	static bool BridgeSingleBoneTargetChain(
		const FRetargetChainMapping& ChainMapping,
		const UIKRigDefinition* SourceIKRig,
		const UIKRigDefinition* TargetIKRig,
		const USkeletalMesh* SourceMesh,
		const USkeletalMesh* TargetMesh,
		TArray<FName>& InOutSourceBones,
		TArray<FName>& InOutTargetBones)
	{
		if (InOutTargetBones.Num() != 1 || InOutSourceBones.Num() < 2)
		{
			return false;
		}

		const FReferenceSkeleton& SourceRefSkeleton = SourceMesh->GetRefSkeleton();
		const FReferenceSkeleton& TargetRefSkeleton = TargetMesh->GetRefSkeleton();
		const int32 SourceEndIndex = SourceRefSkeleton.FindBoneIndex(InOutSourceBones.Last());
		const int32 TargetBoneIndex = TargetRefSkeleton.FindBoneIndex(InOutTargetBones[0]);

		for (const FRetargetChainPair& NextPair : ChainMapping.GetChainPairs())
		{
			if (NextPair.SourceChainName.IsNone() || NextPair.TargetChainName.IsNone())
			{
				continue;
			}
			TArray<FName> NextSourceBones;
			TArray<FName> NextTargetBones;
			if (!GetChainBones(SourceIKRig, SourceMesh, NextPair.SourceChainName, NextSourceBones) ||
				!GetChainBones(TargetIKRig, TargetMesh, NextPair.TargetChainName, NextTargetBones))
			{
				continue;
			}
			const int32 NextSourceIndex = SourceRefSkeleton.FindBoneIndex(NextSourceBones[0]);
			const int32 NextTargetIndex = TargetRefSkeleton.FindBoneIndex(NextTargetBones[0]);
			if (SourceRefSkeleton.GetParentIndex(NextSourceIndex) == SourceEndIndex &&
				TargetRefSkeleton.GetParentIndex(NextTargetIndex) == TargetBoneIndex)
			{
				InOutSourceBones = { InOutSourceBones[0], NextSourceBones[0] };
				InOutTargetBones = { InOutTargetBones[0], NextTargetBones[0] };
				return true;
			}
		}
		return false;
	}

	/**
	 * The engine aligns chains by sampling tangents, which leaves a few degrees on chains like fingers.
	 * Where source and target chain have the same number of bones every bone has an unambiguous partner,
	 * so the target bone can be turned until it points exactly like its source bone. Those chains are also
	 * switched to one-to-one rotation copying, which keeps them aligned in every frame of the animation.
	 * @return number of chains that were aligned bone by bone.
	 */
	static int32 AlignMatchingChainsExactly(
		const UIKRetargeterController* Controller,
		FIKRetargetFKChainsOp& FKChainsOp,
		const USkeletalMesh* SourceMesh,
		const USkeletalMesh* TargetMesh,
		const UIKRigDefinition* SourceIKRig,
		const UIKRigDefinition* TargetIKRig,
		const TArray<FName>& BonesToLeaveAlone)
	{
		struct FAlignedChain
		{
			FName TargetChain;
			TArray<FName> SourceBones;
			TArray<FName> TargetBones;
			int32 SortKey = 0;
			bool bBridged = false;
		};

		const FReferenceSkeleton& SourceRefSkeleton = SourceMesh->GetRefSkeleton();
		const FReferenceSkeleton& TargetRefSkeleton = TargetMesh->GetRefSkeleton();

		TArray<FAlignedChain> Chains;
		for (const FRetargetChainPair& ChainPair : FKChainsOp.ChainMapping.GetChainPairs())
		{
			if (ChainPair.SourceChainName.IsNone() || ChainPair.TargetChainName.IsNone())
			{
				continue;
			}
			FAlignedChain Chain;
			Chain.TargetChain = ChainPair.TargetChainName;
			if (GetChainBones(SourceIKRig, SourceMesh, ChainPair.SourceChainName, Chain.SourceBones) &&
				GetChainBones(TargetIKRig, TargetMesh, ChainPair.TargetChainName, Chain.TargetBones) &&
				((Chain.bBridged = BridgeSingleBoneTargetChain(FKChainsOp.ChainMapping, SourceIKRig, TargetIKRig, SourceMesh, TargetMesh, Chain.SourceBones, Chain.TargetBones)), true) &&
				Chain.SourceBones.Num() == Chain.TargetBones.Num() &&
				Chain.TargetBones.Num() >= 2)
			{
				Chain.SortKey = TargetRefSkeleton.FindBoneIndex(Chain.TargetBones[0]);
				Chains.Add(MoveTemp(Chain));
			}
		}

		// parents first: turning a bone moves everything below it
		Chains.Sort([](const FAlignedChain& A, const FAlignedChain& B) { return A.SortKey < B.SortKey; });

		TArray<FTransform> SourceGlobals;
		ComputeRetargetPoseGlobals(SourceMesh, Controller->GetCurrentRetargetPose(ERetargetSourceOrTarget::Source), SourceGlobals);

		// The chains were matched by name and have the same bone count, so the bones do correspond. A character modelled
		// with its arms hanging down next to one in a T-pose is 60 to 110 degrees apart; only a bone that points the
		// opposite way is left alone, there the turn would be arbitrary.
		constexpr double MaxCorrectionDegrees = 150.0;
		const TArray<FTransform>& TargetRefLocals = TargetRefSkeleton.GetRefBonePose();
		TArray<FTransform> TargetGlobals;

		for (const FAlignedChain& Chain : Chains)
		{
			for (int32 Index = 0; Index + 1 < Chain.TargetBones.Num(); ++Index)
			{
				const FName TargetBone = Chain.TargetBones[Index];
				if (BonesToLeaveAlone.Contains(TargetBone))
				{
					continue;
				}

				ComputeRetargetPoseGlobals(TargetMesh, Controller->GetCurrentRetargetPose(ERetargetSourceOrTarget::Target), TargetGlobals);

				FVector SourceDirection;
				FVector TargetDirection;
				if (!GetSegmentDirection(SourceRefSkeleton, SourceGlobals, Chain.SourceBones[Index], Chain.SourceBones[Index + 1], SourceDirection) ||
					!GetSegmentDirection(TargetRefSkeleton, TargetGlobals, TargetBone, Chain.TargetBones[Index + 1], TargetDirection))
				{
					continue;
				}

				const double Degrees = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(SourceDirection, TargetDirection), -1.0, 1.0)));
				if (Degrees < 0.001 || Degrees > MaxCorrectionDegrees)
				{
					// already exact, or so far off that these two bones are probably not the same body part
					continue;
				}

				const int32 BoneIndex = TargetRefSkeleton.FindBoneIndex(TargetBone);
				const int32 ParentIndex = TargetRefSkeleton.GetParentIndex(BoneIndex);
				const FQuat ParentGlobalRotation = ParentIndex == INDEX_NONE ? FQuat::Identity : TargetGlobals[ParentIndex].GetRotation();
				const FQuat NewGlobalRotation = FQuat::FindBetweenNormals(TargetDirection, SourceDirection) * TargetGlobals[BoneIndex].GetRotation();
				const FQuat NewLocalRotation = ParentGlobalRotation.Inverse() * NewGlobalRotation;
				const FQuat NewDelta = (TargetRefLocals[BoneIndex].GetRotation().Inverse() * NewLocalRotation).GetNormalized();

				Controller->SetRotationOffsetForRetargetPoseBone(TargetBone, NewDelta, ERetargetSourceOrTarget::Target);
			}

			for (FRetargetFKChainSettings& ChainSettings : FKChainsOp.Settings.ChainsToRetarget)
			{
				// a bridged chain still has different bone counts, the engine has to keep spreading its rotations
				if (ChainSettings.TargetChainName == Chain.TargetChain && !Chain.bBridged)
				{
					ChainSettings.RotationMode = EFKChainRotationMode::OneToOne;
				}
			}
		}

		return Chains.Num();
	}

	/** Two bones on each skeleton whose connecting line should point the same way after retargeting. */
	struct FSegmentProbe
	{
		FName SourceFrom;
		FName SourceTo;
		FName TargetFrom;
		FName TargetTo;
	};

	/** One chain pair with everything that gets measured on it. */
	struct FChainProbe
	{
		FName TargetChain;
		FName SourceChain;
		bool bExact = false;
		TArray<FSegmentProbe> Segments;
		/** Source bone and target bone that have to turn equally far over the animation. Used when there are no segments. */
		TArray<TPair<FName, FName>> Turns;
		/** Rotations of the turn bones at the first sample of the animation that is being measured. */
		TArray<TOptional<TPair<FQuat, FQuat>>> FirstRotations;
		double SumDegrees = 0.0;
		double MaxDegrees = 0.0;
		int32 NumSamples = 0;
	};

	static bool GetPoseDirection(const FAnimPose& Pose, const TSet<FName>& BoneNames, const FName From, const FName To, FVector& OutDirection)
	{
		if (!BoneNames.Contains(From) || !BoneNames.Contains(To))
		{
			return false;
		}
		const FVector FromLocation = UAnimPoseExtensions::GetBonePose(Pose, From, EAnimPoseSpaces::World).GetLocation();
		const FVector ToLocation = UAnimPoseExtensions::GetBonePose(Pose, To, EAnimPoseSpaces::World).GetLocation();
		OutDirection = ToLocation - FromLocation;
		return OutDirection.Normalize(1e-16);
	}

	/**
	 * The retargeter copies rotations. A source animation that also moves or scales its bones (common in generated
	 * or converted motion data) bends its limbs without any rotation, and the target cannot follow that.
	 * This pass goes through every key of the exported animation and turns each bone of the chains with matching
	 * bone counts by the small remaining angle, so it points exactly like its source bone. The next bone in the
	 * chain is counter-rotated, so everything further down keeps the orientation the retargeter gave it.
	 */
	static void MatchBoneDirectionsPerFrame(
		const USkeletalMesh* SourceMesh,
		const USkeletalMesh* TargetMesh,
		const TArray<TPair<UAnimSequence*, UAnimSequence*>>& Pairs,
		FOneClickRetargetReport& Report)
	{
		const FIKRetargetFKChainsOp* FKChainsOp = Report.Retargeter->GetFirstRetargetOpOfType<FIKRetargetFKChainsOp>();
		if (!FKChainsOp)
		{
			return;
		}

		struct FMatchedChain
		{
			TArray<FName> SourceBones;
			TArray<FName> TargetBones;
			TArray<int32> TargetIndices;
			int32 SortKey = 0;
			bool bBridged = false;
		};

		const FReferenceSkeleton& TargetRefSkeleton = TargetMesh->GetRefSkeleton();
		const int32 NumTargetBones = TargetRefSkeleton.GetNum();

		TArray<FMatchedChain> Chains;
		for (const FRetargetChainPair& ChainPair : FKChainsOp->ChainMapping.GetChainPairs())
		{
			if (ChainPair.SourceChainName.IsNone() || ChainPair.TargetChainName.IsNone())
			{
				continue;
			}
			FMatchedChain Chain;
			if (GetChainBones(Report.SourceIKRig, SourceMesh, ChainPair.SourceChainName, Chain.SourceBones) &&
				GetChainBones(Report.TargetIKRig, TargetMesh, ChainPair.TargetChainName, Chain.TargetBones) &&
				((Chain.bBridged = BridgeSingleBoneTargetChain(FKChainsOp->ChainMapping, Report.SourceIKRig, Report.TargetIKRig, SourceMesh, TargetMesh, Chain.SourceBones, Chain.TargetBones)), true) &&
				Chain.SourceBones.Num() == Chain.TargetBones.Num() &&
				Chain.TargetBones.Num() >= 2)
			{
				for (const FName BoneName : Chain.TargetBones)
				{
					Chain.TargetIndices.Add(TargetRefSkeleton.FindBoneIndex(BoneName));
				}
				Chain.SortKey = Chain.TargetIndices[0];
				Chains.Add(MoveTemp(Chain));
			}
		}
		if (Chains.IsEmpty())
		{
			return;
		}
		// parents first: turning a bone moves everything below it
		Chains.Sort([](const FMatchedChain& A, const FMatchedChain& B) { return A.SortKey < B.SortKey; });

		FAnimPoseEvaluationOptions SourceOptions;
		SourceOptions.OptionalSkeletalMesh = const_cast<USkeletalMesh*>(SourceMesh);
		SourceOptions.bEvaluateCurves = false;
		FAnimPoseEvaluationOptions TargetOptions = SourceOptions;
		TargetOptions.OptionalSkeletalMesh = const_cast<USkeletalMesh*>(TargetMesh);

		// The engine retargets a chain relative to the bone it hangs off. A target without collar bones therefore misses
		// whatever the source's collar bone turned, which easily is 30 degrees and more on a raised arm.
		// Only a bone that points the opposite way is left alone, there the turn would be arbitrary.
		constexpr double MaxCorrectionDegrees = 150.0;

		double LargestCorrection = 0.0;
		int32 NumAdjustedAnimations = 0;

		FScopedSlowTask Progress(static_cast<float>(Pairs.Num()), LOCTEXT("MatchingDirections", "Matching bone directions frame by frame..."));
		Progress.MakeDialog();

		for (const TPair<UAnimSequence*, UAnimSequence*>& Pair : Pairs)
		{
			Progress.EnterProgressFrame(1.f);

			UAnimSequence* TargetSequence = Pair.Value;
			const IAnimationDataModel* Model = TargetSequence->GetDataModel();
			if (!Model)
			{
				continue;
			}
			const int32 NumKeys = Model->GetNumberOfKeys();
			const FFrameRate FrameRate = Model->GetFrameRate();
			const double SourceLength = Pair.Key->GetPlayLength();

			// the keys of every bone that may be rewritten; a chain is only touched when all its bones are keyed
			TMap<FName, TArray<FTransform>> Keys;
			TArray<const FMatchedChain*> UsableChains;
			for (const FMatchedChain& Chain : Chains)
			{
				bool bUsable = true;
				for (const FName BoneName : Chain.TargetBones)
				{
					if (Keys.Contains(BoneName))
					{
						continue;
					}
					TArray<FTransform> BoneKeys;
					if (Model->IsValidBoneTrackName(BoneName))
					{
						Model->GetBoneTrackTransforms(BoneName, BoneKeys);
					}
					if (BoneKeys.Num() != NumKeys)
					{
						bUsable = false;
						break;
					}
					Keys.Add(BoneName, MoveTemp(BoneKeys));
				}
				if (bUsable)
				{
					UsableChains.Add(&Chain);
				}
			}
			if (UsableChains.IsEmpty() || NumKeys <= 0)
			{
				continue;
			}

			TSet<FName> ChangedBones;
			TArray<FQuat> LocalRotations;
			LocalRotations.SetNum(NumTargetBones);

			for (int32 KeyIndex = 0; KeyIndex < NumKeys; ++KeyIndex)
			{
				const double Time = FMath::Min(FrameRate.AsSeconds(KeyIndex), SourceLength);

				FAnimPose SourcePose;
				FAnimPose TargetPose;
				UAnimPoseExtensions::GetAnimPoseAtTime(Pair.Key, Time, SourceOptions, SourcePose);
				UAnimPoseExtensions::GetAnimPoseAtTime(TargetSequence, Time, TargetOptions, TargetPose);
				if (!UAnimPoseExtensions::IsValid(SourcePose) || !UAnimPoseExtensions::IsValid(TargetPose))
				{
					continue;
				}

				TArray<FName> BoneNameArray;
				UAnimPoseExtensions::GetBoneNames(SourcePose, BoneNameArray);
				const TSet<FName> SourcePoseBones(BoneNameArray);
				UAnimPoseExtensions::GetBoneNames(TargetPose, BoneNameArray);
				const TSet<FName> TargetPoseBones(BoneNameArray);

				for (int32 BoneIndex = 0; BoneIndex < NumTargetBones; ++BoneIndex)
				{
					const FName BoneName = TargetRefSkeleton.GetBoneName(BoneIndex);
					LocalRotations[BoneIndex] = TargetPoseBones.Contains(BoneName)
						? UAnimPoseExtensions::GetBonePose(TargetPose, BoneName, EAnimPoseSpaces::Local).GetRotation()
						: TargetRefSkeleton.GetRefBonePose()[BoneIndex].GetRotation();
				}

				const auto GetGlobalRotation = [&LocalRotations, &TargetRefSkeleton](const int32 BoneIndex)
				{
					FQuat Global = LocalRotations[BoneIndex];
					for (int32 ParentIndex = TargetRefSkeleton.GetParentIndex(BoneIndex); ParentIndex != INDEX_NONE; ParentIndex = TargetRefSkeleton.GetParentIndex(ParentIndex))
					{
						Global = LocalRotations[ParentIndex] * Global;
					}
					return Global.GetNormalized();
				};

				const auto StoreRotation = [&Keys, &LocalRotations, &ChangedBones, KeyIndex](const int32 BoneIndex, const FName BoneName, FQuat NewLocalRotation)
				{
					NewLocalRotation.Normalize();
					FTransform& Key = Keys.FindChecked(BoneName)[KeyIndex];
					// stay on the same side as the old key so interpolation between keys does not flip
					if ((NewLocalRotation | Key.GetRotation()) < 0.0)
					{
						NewLocalRotation *= -1.0;
					}
					Key.SetRotation(NewLocalRotation);
					LocalRotations[BoneIndex] = NewLocalRotation;
					ChangedBones.Add(BoneName);
				};

				for (const FMatchedChain* Chain : UsableChains)
				{
					for (int32 Index = 0; Index + 1 < Chain->TargetBones.Num(); ++Index)
					{
						const FName BoneName = Chain->TargetBones[Index];
						const FName ChildName = Chain->TargetBones[Index + 1];
						const int32 BoneIndex = Chain->TargetIndices[Index];
						const int32 ChildIndex = Chain->TargetIndices[Index + 1];
						if (Report.BonesKeptInOwnPose.Contains(BoneName) || !TargetPoseBones.Contains(ChildName))
						{
							continue;
						}

						FVector SourceDirection;
						if (!GetPoseDirection(SourcePose, SourcePoseBones, Chain->SourceBones[Index], Chain->SourceBones[Index + 1], SourceDirection))
						{
							continue;
						}

						const FQuat GlobalRotation = GetGlobalRotation(BoneIndex);
						const FVector ChildOffset = UAnimPoseExtensions::GetBonePose(TargetPose, ChildName, EAnimPoseSpaces::Local).GetTranslation();
						FVector TargetDirection = GlobalRotation.RotateVector(ChildOffset);
						if (!TargetDirection.Normalize(1e-16))
						{
							continue;
						}

						const double Degrees = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(SourceDirection, TargetDirection), -1.0, 1.0)));
						// A bridged bone stands for several source bones and legitimately has to turn as far as they bend
						// between them. Skipping single frames there would make the bone pop.
						if (Degrees < 0.0005 || (Degrees > MaxCorrectionDegrees && !Chain->bBridged))
						{
							continue;
						}

						const int32 ParentIndex = TargetRefSkeleton.GetParentIndex(BoneIndex);
						const FQuat ParentGlobalRotation = ParentIndex == INDEX_NONE ? FQuat::Identity : GetGlobalRotation(ParentIndex);
						const FQuat ChildGlobalRotation = GlobalRotation * LocalRotations[ChildIndex];
						const FQuat NewGlobalRotation = (FQuat::FindBetweenNormals(TargetDirection, SourceDirection) * GlobalRotation).GetNormalized();

						StoreRotation(BoneIndex, BoneName, ParentGlobalRotation.Inverse() * NewGlobalRotation);
						StoreRotation(ChildIndex, ChildName, NewGlobalRotation.Inverse() * ChildGlobalRotation);

						LargestCorrection = FMath::Max(LargestCorrection, Degrees);
					}
				}
			}

			if (ChangedBones.IsEmpty())
			{
				continue;
			}

			constexpr bool bShouldTransact = false;
			IAnimationDataController& DataController = TargetSequence->GetController();
			DataController.OpenBracket(LOCTEXT("MatchDirectionsBracket", "Match bone directions"), bShouldTransact);
			for (const FName BoneName : ChangedBones)
			{
				const TArray<FTransform>& BoneKeys = Keys.FindChecked(BoneName);
				TArray<FVector> Positions;
				TArray<FQuat> Rotations;
				TArray<FVector> Scales;
				Positions.Reserve(NumKeys);
				Rotations.Reserve(NumKeys);
				Scales.Reserve(NumKeys);
				for (const FTransform& Key : BoneKeys)
				{
					Positions.Add(Key.GetTranslation());
					Rotations.Add(Key.GetRotation());
					Scales.Add(Key.GetScale3D());
				}
				DataController.SetBoneTrackKeys(BoneName, Positions, Rotations, Scales, bShouldTransact);
			}
			DataController.CloseBracket(bShouldTransact);
			TargetSequence->MarkPackageDirty();
			++NumAdjustedAnimations;
		}

		if (NumAdjustedAnimations > 0)
		{
			Note(Report, FString::Printf(TEXT("Frame by frame direction pass: adjusted %d animations, largest correction %.3f deg."), NumAdjustedAnimations, LargestCorrection));
			if (LargestCorrection > 0.1)
			{
				Note(Report, TEXT("Copying rotations alone would have left that much error. The usual cause is a source animation that also moves or scales its bones."));
			}
		}
	}

	/**
	 * Hips and chest sit a little differently on every skeleton, so two bodies that stand the same way still measure
	 * some degrees apart. A body that is turned around or lies down is far beyond this.
	 */
	constexpr float MaxBodyFacingErrorDegrees = 45.f;

	/** Scale of every bone in component space, from the scales stored in the reference pose. */
	static void ComputeRefGlobalScales(const FReferenceSkeleton& RefSkeleton, TArray<FVector>& OutGlobalScales)
	{
		const TArray<FTransform>& RefLocals = RefSkeleton.GetRefBonePose();
		OutGlobalScales.SetNum(RefSkeleton.GetNum());
		for (int32 BoneIndex = 0; BoneIndex < RefSkeleton.GetNum(); ++BoneIndex)
		{
			const int32 ParentIndex = RefSkeleton.GetParentIndex(BoneIndex);
			OutGlobalScales[BoneIndex] = RefLocals[BoneIndex].GetScale3D() * (ParentIndex == INDEX_NONE ? FVector::OneVector : OutGlobalScales[ParentIndex]);
		}
	}

	static bool HasScaledBones(const FReferenceSkeleton& RefSkeleton)
	{
		for (const FTransform& Local : RefSkeleton.GetRefBonePose())
		{
			if (!Local.GetScale3D().Equals(FVector::OneVector, 1e-3))
			{
				return true;
			}
		}
		return false;
	}

	/** The stand-in meshes made by GetUnscaledMesh, with the reference pose of the real mesh they were made from. */
	struct FUnscaledMeshEntry
	{
		TWeakObjectPtr<USkeletalMesh> Unscaled;
		TArray<FTransform> RealRefPose;
	};
	static TMap<TWeakObjectPtr<USkeletalMesh>, FUnscaledMeshEntry> GUnscaledMeshes;

	/**
	 * The animations were made on the stand-in mesh, whose bones have no scale. On the real skeleton every bone still
	 * has its scale, and the offset of a bone is measured in the units of its scaled parent. Rotations are the same
	 * on both, so only the offsets and the scales of the keys are rewritten.
	 */
	static void RestoreBoneScales(const USkeletalMesh* RealMesh, const TArray<TPair<UAnimSequence*, UAnimSequence*>>& Pairs)
	{
		const FReferenceSkeleton& RefSkeleton = RealMesh->GetRefSkeleton();
		const TArray<FTransform>& RefLocals = RefSkeleton.GetRefBonePose();
		TArray<FVector> GlobalScales;
		ComputeRefGlobalScales(RefSkeleton, GlobalScales);

		for (const TPair<UAnimSequence*, UAnimSequence*>& Pair : Pairs)
		{
			UAnimSequence* Sequence = Pair.Value;
			const IAnimationDataModel* Model = Sequence->GetDataModel();
			if (!Model)
			{
				continue;
			}

			constexpr bool bShouldTransact = false;
			IAnimationDataController& DataController = Sequence->GetController();
			DataController.OpenBracket(LOCTEXT("RestoreScalesBracket", "Restore bone scales"), bShouldTransact);
			for (int32 BoneIndex = 0; BoneIndex < RefSkeleton.GetNum(); ++BoneIndex)
			{
				const FName BoneName = RefSkeleton.GetBoneName(BoneIndex);
				const int32 ParentIndex = RefSkeleton.GetParentIndex(BoneIndex);
				const FVector ParentScale = ParentIndex == INDEX_NONE ? FVector::OneVector : GlobalScales[ParentIndex];
				const FVector OwnScale = RefLocals[BoneIndex].GetScale3D();
				if (!Model->IsValidBoneTrackName(BoneName) ||
					(ParentScale.Equals(FVector::OneVector, 1e-6) && OwnScale.Equals(FVector::OneVector, 1e-6)))
				{
					continue;
				}

				TArray<FTransform> BoneKeys;
				Model->GetBoneTrackTransforms(BoneName, BoneKeys);
				if (BoneKeys.IsEmpty())
				{
					continue;
				}

				const FVector InverseParentScale = FTransform::GetSafeScaleReciprocal(ParentScale, UE_DOUBLE_SMALL_NUMBER);
				TArray<FVector> Positions;
				TArray<FQuat> Rotations;
				TArray<FVector> Scales;
				Positions.Reserve(BoneKeys.Num());
				Rotations.Reserve(BoneKeys.Num());
				Scales.Reserve(BoneKeys.Num());
				for (const FTransform& Key : BoneKeys)
				{
					Positions.Add(Key.GetTranslation() * InverseParentScale);
					Rotations.Add(Key.GetRotation());
					Scales.Add(OwnScale);
				}
				DataController.SetBoneTrackKeys(BoneName, Positions, Rotations, Scales, bShouldTransact);
			}
			DataController.CloseBracket(bShouldTransact);
			Sequence->MarkPackageDirty();
		}
	}

	static void VerifyAnimations(
		const USkeletalMesh* SourceMesh,
		const USkeletalMesh* TargetMesh,
		const TArray<TPair<UAnimSequence*, UAnimSequence*>>& Pairs,
		const FOneClickRetargetOptions& Options,
		FOneClickRetargetReport& Report)
	{
		const FIKRetargetFKChainsOp* FKChainsOp = Report.Retargeter->GetFirstRetargetOpOfType<FIKRetargetFKChainsOp>();
		if (!FKChainsOp)
		{
			Warn(Report, TEXT("Verification skipped: the retargeter has no FK chains op."));
			return;
		}

		TArray<FChainProbe> Probes;
		for (const FRetargetChainPair& ChainPair : FKChainsOp->ChainMapping.GetChainPairs())
		{
			if (ChainPair.SourceChainName.IsNone() || ChainPair.TargetChainName.IsNone())
			{
				continue;
			}

			TArray<FName> SourceBones;
			TArray<FName> TargetBones;
			if (!GetChainBones(Report.SourceIKRig, SourceMesh, ChainPair.SourceChainName, SourceBones) ||
				!GetChainBones(Report.TargetIKRig, TargetMesh, ChainPair.TargetChainName, TargetBones) ||
				SourceBones.IsEmpty() || TargetBones.IsEmpty())
			{
				++Report.NumUnmeasuredChains;
				continue;
			}

			BridgeSingleBoneTargetChain(FKChainsOp->ChainMapping, Report.SourceIKRig, Report.TargetIKRig, SourceMesh, TargetMesh, SourceBones, TargetBones);

			FChainProbe Probe;
			Probe.TargetChain = ChainPair.TargetChainName;
			Probe.SourceChain = ChainPair.SourceChainName;
			if (SourceBones.Num() == TargetBones.Num())
			{
				// same bone count: every bone has a partner, compare the direction bone by bone
				for (int32 Index = 0; Index + 1 < TargetBones.Num(); ++Index)
				{
					if (!Report.BonesKeptInOwnPose.Contains(TargetBones[Index]))
					{
						Probe.Segments.Add({ SourceBones[Index], SourceBones[Index + 1], TargetBones[Index], TargetBones[Index + 1] });
					}
				}
			}
			Probe.bExact = !Probe.Segments.IsEmpty();
			if (!Probe.bExact)
			{
				// Different bone counts or a single bone: there is no pair of bones whose direction could be compared
				// (comparing the whole chains would compare different stretches of the body). What does have to hold
				// is that the first and the last bone turn exactly as far as their source bones do.
				Probe.Turns.Emplace(SourceBones[0], TargetBones[0]);
				// a target chain of one bone can only follow one source bone: the engine gives it the first one
				if (TargetBones.Num() > 1)
				{
					Probe.Turns.Emplace(SourceBones.Last(), TargetBones.Last());
				}
			}
			Probes.Add(MoveTemp(Probe));
		}
		if (Probes.IsEmpty())
		{
			Warn(Report, TEXT("Verification skipped: no measurable chain pairs."));
			return;
		}

		FAnimPoseEvaluationOptions SourceOptions;
		SourceOptions.OptionalSkeletalMesh = const_cast<USkeletalMesh*>(SourceMesh);
		SourceOptions.bEvaluateCurves = false;
		FAnimPoseEvaluationOptions TargetOptions = SourceOptions;
		TargetOptions.OptionalSkeletalMesh = const_cast<USkeletalMesh*>(TargetMesh);

		const int32 NumSamples = FMath::Max(1, Options.SamplesPerAnimation);
		FScopedSlowTask Progress(static_cast<float>(Pairs.Num()), LOCTEXT("Verifying", "Verifying retargeted animations..."));
		Progress.MakeDialog();

		for (const TPair<UAnimSequence*, UAnimSequence*>& Pair : Pairs)
		{
			Progress.EnterProgressFrame(1.f);

			const double Length = FMath::Min(Pair.Key->GetPlayLength(), Pair.Value->GetPlayLength());
			bool bSampled = false;
			for (FChainProbe& Probe : Probes)
			{
				Probe.FirstRotations.Reset();
				Probe.FirstRotations.SetNum(Probe.Turns.Num());
			}
			for (int32 SampleIndex = 0; SampleIndex < NumSamples; ++SampleIndex)
			{
				const double Time = NumSamples > 1 ? Length * SampleIndex / (NumSamples - 1) : 0.0;

				FAnimPose SourcePose;
				FAnimPose TargetPose;
				UAnimPoseExtensions::GetAnimPoseAtTime(Pair.Key, Time, SourceOptions, SourcePose);
				UAnimPoseExtensions::GetAnimPoseAtTime(Pair.Value, Time, TargetOptions, TargetPose);
				if (!UAnimPoseExtensions::IsValid(SourcePose) || !UAnimPoseExtensions::IsValid(TargetPose))
				{
					continue;
				}

				TArray<FName> BoneNameArray;
				UAnimPoseExtensions::GetBoneNames(SourcePose, BoneNameArray);
				const TSet<FName> SourceBones(BoneNameArray);
				UAnimPoseExtensions::GetBoneNames(TargetPose, BoneNameArray);
				const TSet<FName> TargetBones(BoneNameArray);

				// Bone directions can all agree while the body is turned the other way with its arms crossed over to
				// follow the source. So the way the body stands and faces is compared as well.
				{
					const auto LocationIn = [](const FAnimPose& Pose, const TSet<FName>& PoseBones)
					{
						return [&Pose, &PoseBones](const FName BoneName, FVector& OutLocation)
						{
							if (!PoseBones.Contains(BoneName))
							{
								return false;
							}
							OutLocation = UAnimPoseExtensions::GetBonePose(Pose, BoneName, EAnimPoseSpaces::World).GetLocation();
							return true;
						};
					};
					FQuat SourceFrame;
					FQuat TargetFrame;
					if (GetBodyFrame(Report.SourceIKRig, SourceMesh, LocationIn(SourcePose, SourceBones), SourceFrame) &&
						GetBodyFrame(Report.TargetIKRig, TargetMesh, LocationIn(TargetPose, TargetBones), TargetFrame))
					{
						Report.BodyFacingErrorDegrees = FMath::Max(Report.BodyFacingErrorDegrees,
							static_cast<float>(FMath::RadiansToDegrees(SourceFrame.AngularDistance(TargetFrame))));
					}
				}

				for (FChainProbe& Probe : Probes)
				{
					for (const FSegmentProbe& Segment : Probe.Segments)
					{
						FVector SourceDirection;
						FVector TargetDirection;
						if (!GetPoseDirection(SourcePose, SourceBones, Segment.SourceFrom, Segment.SourceTo, SourceDirection) ||
							!GetPoseDirection(TargetPose, TargetBones, Segment.TargetFrom, Segment.TargetTo, TargetDirection))
						{
							continue;
						}
						const double Dot = FMath::Clamp(FVector::DotProduct(SourceDirection, TargetDirection), -1.0, 1.0);
						const double Degrees = FMath::RadiansToDegrees(FMath::Acos(Dot));
						Probe.SumDegrees += Degrees;
						Probe.MaxDegrees = FMath::Max(Probe.MaxDegrees, Degrees);
						++Probe.NumSamples;
						bSampled = true;
					}

					for (int32 TurnIndex = 0; TurnIndex < Probe.Turns.Num(); ++TurnIndex)
					{
						const TPair<FName, FName>& Turn = Probe.Turns[TurnIndex];
						if (!SourceBones.Contains(Turn.Key) || !TargetBones.Contains(Turn.Value))
						{
							continue;
						}
						const FQuat SourceRotation = UAnimPoseExtensions::GetBonePose(SourcePose, Turn.Key, EAnimPoseSpaces::World).GetRotation();
						const FQuat TargetRotation = UAnimPoseExtensions::GetBonePose(TargetPose, Turn.Value, EAnimPoseSpaces::World).GetRotation();

						TOptional<TPair<FQuat, FQuat>>& First = Probe.FirstRotations[TurnIndex];
						if (!First.IsSet())
						{
							First.Emplace(SourceRotation, TargetRotation);
							bSampled = true;
							continue;
						}
						// how far each bone has turned since the first sample; this does not depend on the retarget pose
						const FQuat SourceTurn = SourceRotation * First->Key.Inverse();
						const FQuat TargetTurn = TargetRotation * First->Value.Inverse();
						const double Degrees = FMath::RadiansToDegrees(SourceTurn.AngularDistance(TargetTurn));
						Probe.SumDegrees += Degrees;
						Probe.MaxDegrees = FMath::Max(Probe.MaxDegrees, Degrees);
						++Probe.NumSamples;
					}
				}
			}

			if (bSampled)
			{
				++Report.NumVerifiedAnimations;
			}
			else
			{
				Warn(Report, FString::Printf(TEXT("'%s' could not be sampled for verification."), *Pair.Value->GetName()));
			}
		}

		double ExactSum = 0.0;
		int64 ExactSamples = 0;
		for (const FChainProbe& Probe : Probes)
		{
			if (Probe.NumSamples == 0)
			{
				++Report.NumUnmeasuredChains;
				continue;
			}
			FOneClickRetargetChainError& ChainError = Report.ChainErrors.AddDefaulted_GetRef();
			ChainError.TargetChain = Probe.TargetChain;
			ChainError.SourceChain = Probe.SourceChain;
			ChainError.bExactComparison = Probe.bExact;
			ChainError.bEndsOnly = !Probe.bExact;
			ChainError.MeanDegrees = static_cast<float>(Probe.SumDegrees / Probe.NumSamples);
			ChainError.MaxDegrees = static_cast<float>(Probe.MaxDegrees);
			ChainError.NumSamples = Probe.NumSamples;

			ExactSum += Probe.SumDegrees;
			ExactSamples += Probe.NumSamples;
			Report.MaxErrorDegrees = FMath::Max(Report.MaxErrorDegrees, ChainError.MaxDegrees);
		}
		Report.ChainErrors.Sort([](const FOneClickRetargetChainError& A, const FOneClickRetargetChainError& B)
		{
			return A.MaxDegrees > B.MaxDegrees;
		});

		if (ExactSamples > 0)
		{
			Report.MeanErrorDegrees = static_cast<float>(ExactSum / ExactSamples);
			Report.bWithinTolerance = Report.MaxErrorDegrees <= Options.ToleranceDegrees && Report.UnmappedTargetChains.IsEmpty() &&
				Report.BodyFacingErrorDegrees <= MaxBodyFacingErrorDegrees;
		}
		if (Report.BodyFacingErrorDegrees > MaxBodyFacingErrorDegrees)
		{
			Warn(Report, FString::Printf(TEXT("The target's body does not stand or face like the source's (up to %.0f degrees apart), although its bones point the same way. The result will look twisted. Pick the bones by hand, or fix the way the character was imported."), Report.BodyFacingErrorDegrees));
		}
	}
}

FString FOneClickRetargetReport::ToString(const float ToleranceDegrees) const
{
	TArray<FString> Lines;
	Lines.Add(bSuccess ? TEXT("RESULT: retarget finished.") : TEXT("RESULT: retarget FAILED."));
	Lines.Append(Messages);

	Lines.Add(FString::Printf(TEXT("Chains mapped: %d, unmapped on target: %d."), NumMappedChains, UnmappedTargetChains.Num()));
	if (!UnmappedTargetChains.IsEmpty())
	{
		FString Names = FString::JoinBy(UnmappedTargetChains, TEXT(", "), [](const FName Name) { return Name.ToString(); });
		Lines.Add(FString::Printf(TEXT("  Unmapped (these bones will NOT follow the source): %s"), *Names));
	}
	Lines.Add(FString::Printf(TEXT("Animations exported: %d."), RetargetedAssets.Num()));

	if (!ChainErrors.IsEmpty())
	{
		const int32 NumExact = ChainErrors.FilterByPredicate([](const FOneClickRetargetChainError& E) { return E.bExactComparison; }).Num();
		const int32 NumEnds = ChainErrors.Num() - NumExact;
		Lines.Add(FString::Printf(TEXT("Verified %d animations."), NumVerifiedAnimations));
		Lines.Add(FString::Printf(TEXT("Error on the %d measured chains (%d bone by bone, %d at their ends): mean %.3f deg, max %.3f deg (tolerance %.2f deg)."),
			ChainErrors.Num(), NumExact, NumEnds, MeanErrorDegrees, MaxErrorDegrees, ToleranceDegrees));
		Lines.Add(bWithinTolerance
			? TEXT("VERDICT: every measured chain follows the source within the tolerance.")
			: (MaxErrorDegrees <= ToleranceDegrees
				? TEXT("VERDICT: measured chains are within the tolerance, but some target chains are unmapped (see above).")
				: TEXT("VERDICT: NOT within tolerance. See the chains below.")));

		for (const FOneClickRetargetChainError& ChainError : ChainErrors)
		{
			Lines.Add(FString::Printf(TEXT("  %s %-24s <- %-24s mean %7.3f  max %7.3f%s"),
				ChainError.MaxDegrees > ToleranceDegrees ? TEXT("FAIL") : TEXT(" ok "),
				*ChainError.TargetChain.ToString(),
				*ChainError.SourceChain.ToString(),
				ChainError.MeanDegrees,
				ChainError.MaxDegrees,
				ChainError.bEndsOnly ? TEXT("  (ends)") : TEXT("")));
		}
		if (NumEnds > 0)
		{
			Lines.Add(TEXT("  '(ends)' chains have a different number of bones on source and target, or a single bone. Their first and last bone are checked to turn exactly as far as on the source. Bones in between are spread out by the engine and have no partner to compare with."));
		}
		Lines.Add(FString::Printf(TEXT("  Body stands and faces like the source: %s (up to %.1f deg apart)."),
			BodyFacingErrorDegrees <= OneClickRetarget::MaxBodyFacingErrorDegrees ? TEXT("yes") : TEXT("NO"), BodyFacingErrorDegrees));
		if (NumUnmeasuredChains > 0)
		{
			Lines.Add(FString::Printf(TEXT("  %d mapped chains could not be measured."), NumUnmeasuredChains));
		}
	}
	else if (bSuccess)
	{
		Lines.Add(TEXT("Accuracy was not measured."));
	}

	return FString::Join(Lines, TEXT("\n"));
}

UIKRetargeter* UOneClickRetargetLibrary::BuildRetargeter(
	USkeletalMesh* SourceMesh,
	USkeletalMesh* TargetMesh,
	const FOneClickRetargetOptions& Options,
	FOneClickRetargetReport& Report)
{
	using namespace OneClickRetarget;

	if (!SourceMesh || !TargetMesh)
	{
		Fail(Report, TEXT("Both a source mesh and a target mesh are required."));
		return nullptr;
	}
	if (SourceMesh == TargetMesh)
	{
		Fail(Report, TEXT("Source and target are the same mesh."));
		return nullptr;
	}

	// the engine's retargeter cannot write onto a skeleton whose bones carry a scale: work on a stand-in without it
	USkeletalMesh* const RealTargetMesh = TargetMesh;
	TargetMesh = GetUnscaledMesh(TargetMesh);
	if (TargetMesh != RealTargetMesh)
	{
		Note(Report, FString::Printf(TEXT("Target '%s' has bones with a scale in its reference pose (usual after a glTF import). The retarget runs on a temporary copy, '%s', that has the scale folded into the bone offsets and looks the same; the exported animations are written for the real skeleton."),
			*RealTargetMesh->GetName(), *TargetMesh->GetName()));
	}

	const FString SetupFolder = GetOutputFolder(Options) / TEXT("RetargetSetup");

	FAutoCharacterizeResults SourceCharacterization;
	FAutoCharacterizeResults TargetCharacterization;

	UIKRigDefinition* SourceIKRig = BuildIKRig(SourceMesh, TEXT("Source"), SetupFolder, Options, Options.SourceManualBones, SourceCharacterization, Report);
	FGCObjectScopeGuard SourceGuard(SourceIKRig);
	if (!SourceIKRig)
	{
		return nullptr;
	}

	UIKRigDefinition* TargetIKRig = BuildIKRig(TargetMesh, TEXT("Target"), SetupFolder, Options, Options.TargetManualBones, TargetCharacterization, Report);
	FGCObjectScopeGuard TargetGuard(TargetIKRig);
	if (!TargetIKRig)
	{
		return nullptr;
	}

	// with IK on, the chains keep their full length: the IK goals sit at their ends
	if (Options.bExactBoneAlignment && Options.bMatchChainBoneCounts && !Options.bEnableIK)
	{
		MatchChainBoneCounts(SourceIKRig, TargetIKRig, SourceMesh, TargetMesh, Report);
	}

	const FString RetargeterName = FString::Printf(TEXT("RTG_%s_to_%s"), *SourceMesh->GetName(), *RealTargetMesh->GetName());
	UIKRetargeter* Retargeter = CreateAsset<UIKRetargeter>(SetupFolder, RetargeterName, Options.bKeepRetargetAssets, Report);
	FGCObjectScopeGuard RetargeterGuard(Retargeter);
	if (!Retargeter)
	{
		return nullptr;
	}

	const UIKRetargeterController* Controller = UIKRetargeterController::GetController(Retargeter);
	if (!Controller)
	{
		Fail(Report, TEXT("Could not get a controller for the new IK Retargeter."));
		return nullptr;
	}

	{
		FScopedReinitializeIKRetargeter Reinitialize(Controller, ERetargetRefreshMode::ProcessorAndOpStack);

		Controller->SetIKRig(ERetargetSourceOrTarget::Source, SourceIKRig);
		Controller->SetIKRig(ERetargetSourceOrTarget::Target, TargetIKRig);
		Controller->SetPreviewMesh(ERetargetSourceOrTarget::Source, SourceMesh);
		Controller->SetPreviewMesh(ERetargetSourceOrTarget::Target, TargetMesh);

		// the op stack has to exist before the retarget pose is generated, the pose alignment reads the chain mapping
		Controller->RemoveAllOps();
		Controller->AddDefaultOps();

		// exact name matching only: fuzzy matching happily maps toes onto fingers
		FIKRetargetFKChainsOp* FKChainsOp = Controller->GetFirstRetargetOpOfType<FIKRetargetFKChainsOp>();
		if (!FKChainsOp)
		{
			Fail(Report, TEXT("The retargeter has no FK chains op."));
			return nullptr;
		}
		constexpr bool bForceRemap = true;
		FKChainsOp->ChainMapping.AutoMapChains(EAutoMapChainType::Exact, bForceRemap);

		// align the target retarget pose so every mapped chain points the same way as on the source
		const FName TargetPoseName = Controller->GetCurrentRetargetPoseName(ERetargetSourceOrTarget::Target);
		Controller->ResetRetargetPose(TargetPoseName, TArray<FName>(), ERetargetSourceOrTarget::Target);

		// first of all both have to stand and face the same way
		const double BodyTurnDegrees = AlignBodyFrames(Controller, SourceMesh, TargetMesh, SourceIKRig, TargetIKRig);
		if (BodyTurnDegrees > 0.0)
		{
			Note(Report, FString::Printf(TEXT("In its reference pose the target stands or faces another way than the source (%.0f degrees apart: facing backwards, or lying along another axis after an import). Its pelvis was turned in the starting pose, so the result stands and faces like the source animation."), BodyTurnDegrees));
		}

		// both characters start from the same T-pose, whatever pose they were modelled in
		if (Options.bUseTPose)
		{
			const FName SourcePoseName = Controller->GetCurrentRetargetPoseName(ERetargetSourceOrTarget::Source);
			Controller->ResetRetargetPose(SourcePoseName, TArray<FName>(), ERetargetSourceOrTarget::Source);
			ApplyTPose(Controller, ERetargetSourceOrTarget::Source, SourceMesh, SourceIKRig, SourceCharacterization.AutoRetargetDefinition.BonesToExcludeFromAutoPose);
			ApplyTPose(Controller, ERetargetSourceOrTarget::Target, TargetMesh, TargetIKRig, TargetCharacterization.AutoRetargetDefinition.BonesToExcludeFromAutoPose);
			Note(Report, TEXT("Both characters were put into a T-pose (arms out to the side, legs straight down) as their common starting pose."));
		}

		else
		{
			Note(Report, TEXT("The source keeps its reference pose. The target was turned into the same pose as its starting point."));
		}

		// not AutoAlignAllBones: that one starts by resetting the whole pose, which would undo the body turn above
		Controller->AutoAlignBones(TArray<FName>(), ERetargetAutoAlignMethod::ChainToChain, ERetargetSourceOrTarget::Target);

		// templates list bones that must keep their own pose (feet stay flat on the ground)
		const TArray<FName>& BonesToExclude = TargetCharacterization.AutoRetargetDefinition.BonesToExcludeFromAutoPose;
		if (!BonesToExclude.IsEmpty())
		{
			Controller->ResetRetargetPose(TargetPoseName, BonesToExclude, ERetargetSourceOrTarget::Target);
		}
		Report.BonesKeptInOwnPose = BonesToExclude;

		if (Options.bExactBoneAlignment)
		{
			const int32 NumExactChains = AlignMatchingChainsExactly(Controller, *FKChainsOp, SourceMesh, TargetMesh, SourceIKRig, TargetIKRig, BonesToExclude);
			Note(Report, FString::Printf(TEXT("%d chains have the same bone count on both skeletons and were aligned bone by bone."), NumExactChains));
		}

		if (FIKRetargetRunIKRigOp* RunIKOp = Controller->GetFirstRetargetOpOfType<FIKRetargetRunIKRigOp>())
		{
			RunIKOp->SetEnabled(Options.bEnableIK);
		}

		// root motion: only meaningful when the target has a root bone above the pelvis
		if (FIKRetargetRootMotionOp* RootOp = Controller->GetFirstRetargetOpOfType<FIKRetargetRootMotionOp>())
		{
			const TArray<FName>& TargetBoneNames = TargetIKRig->GetSkeleton().BoneNames;
			const TArray<FName>& SourceBoneNames = SourceIKRig->GetSkeleton().BoneNames;
			const FName TargetPelvis = TargetCharacterization.AutoRetargetDefinition.RetargetDefinition.RootBone;
			const FName SourcePelvis = SourceCharacterization.AutoRetargetDefinition.RetargetDefinition.RootBone;

			if (!TargetBoneNames.IsEmpty() && TargetBoneNames[0] != TargetPelvis)
			{
				if (!SourceBoneNames.IsEmpty() && SourceBoneNames[0] == SourcePelvis)
				{
					// source has no dedicated root bone, so derive root motion from the retargeted pelvis
					RootOp->Settings.RootMotionSource = ERootMotionSource::GenerateFromTargetPelvis;
					RootOp->Settings.RootHeightSource = ERootMotionHeightSource::SnapToGround;
					RootOp->Settings.bRotateWithPelvis = true;
					RootOp->Settings.bMaintainOffsetFromPelvis = true;
					Note(Report, TEXT("Source has no root bone above the pelvis: root motion is generated from the pelvis."));
				}
			}
			else
			{
				RootOp->SetEnabled(false);
			}
		}

		// keep IK helper bones (ik_hand_l, ik_foot_r, ...) glued to the bones they shadow
		const TArray<FBoneToPin>& BonesToPin = TargetCharacterization.AutoRetargetDefinition.BonesToPin.GetBonesToPin();
		if (!BonesToPin.IsEmpty())
		{
			Controller->AddRetargetOp(FIKRetargetPinBoneOp::StaticStruct());
			if (FIKRetargetPinBoneOp* PinBoneOp = Controller->GetFirstRetargetOpOfType<FIKRetargetPinBoneOp>())
			{
				PinBoneOp->Settings.TranslationMode = EPinBoneTranslationMode::CopyGlobalPosition;
				PinBoneOp->Settings.RotationMode = EPinBoneRotationMode::CopyGlobalRotation;
				for (const FBoneToPin& BoneToPin : BonesToPin)
				{
					FPinBoneData PinBoneData;
					PinBoneData.BoneToCopyFrom.BoneName = BoneToPin.BoneToPinTo;
					PinBoneData.BoneToCopyTo.BoneName = BoneToPin.BoneToPin;
					PinBoneOp->Settings.BonesToPin.Add(PinBoneData);
				}
			}
		}

		for (const FRetargetChainPair& ChainPair : FKChainsOp->ChainMapping.GetChainPairs())
		{
			if (ChainPair.TargetChainName.IsNone())
			{
				continue;
			}
			if (ChainPair.SourceChainName.IsNone())
			{
				Report.UnmappedTargetChains.Add(ChainPair.TargetChainName);
			}
			else
			{
				++Report.NumMappedChains;
			}
		}
	}

	Report.SourceIKRig = SourceIKRig;
	Report.TargetIKRig = TargetIKRig;
	Report.Retargeter = Retargeter;

	if (Report.NumMappedChains == 0)
	{
		Fail(Report, TEXT("No chain of the target could be matched to a chain of the source. These two skeletons are too different to retarget automatically."));
		return nullptr;
	}
	if (!Report.UnmappedTargetChains.IsEmpty())
	{
		Warn(Report, FString::Printf(TEXT("%d target chains have no counterpart on the source and will stay in their retarget pose."), Report.UnmappedTargetChains.Num()));
	}

	Retargeter->MarkPackageDirty();
	return Retargeter;
}

USkeletalMesh* UOneClickRetargetLibrary::GetUnscaledMesh(USkeletalMesh* Mesh)
{
	using namespace OneClickRetarget;

	if (!Mesh || !HasScaledBones(Mesh->GetRefSkeleton()))
	{
		return Mesh;
	}

	FAssetCompilingManager::Get().FinishCompilationForObjects({ Mesh });
	const TArray<FTransform> RealRefPose = Mesh->GetRefSkeleton().GetRefBonePose();

	// forget stand-ins of meshes that are gone, or that were reimported with other bones since
	for (auto It = GUnscaledMeshes.CreateIterator(); It; ++It)
	{
		USkeletalMesh* Existing = It.Value().Unscaled.Get();
		bool bKeep = It.Key().IsValid() && Existing;
		if (bKeep && It.Key().Get() == Mesh)
		{
			bKeep = It.Value().RealRefPose.Num() == RealRefPose.Num();
			for (int32 BoneIndex = 0; bKeep && BoneIndex < RealRefPose.Num(); ++BoneIndex)
			{
				bKeep = It.Value().RealRefPose[BoneIndex].Equals(RealRefPose[BoneIndex]);
			}
		}
		if (!bKeep)
		{
			if (Existing)
			{
				Existing->RemoveFromRoot();
			}
			It.RemoveCurrent();
		}
	}
	if (const FUnscaledMeshEntry* Entry = GUnscaledMeshes.Find(Mesh))
	{
		return Entry->Unscaled.Get();
	}

	const FName Name = MakeUniqueObjectName(GetTransientPackage(), USkeletalMesh::StaticClass(), FName(*(Mesh->GetName() + TEXT("_Unscaled"))));
	USkeletalMesh* Unscaled = DuplicateObject<USkeletalMesh>(Mesh, GetTransientPackage(), Name);
	if (!Unscaled)
	{
		return Mesh;
	}
	// It lives in the transient package, so it is never saved. It is not flagged RF_Transient on top of that:
	// the engine's batch retarget refuses to work with a mesh that carries the flag.
	Unscaled->ClearFlags(RF_Public | RF_Standalone | RF_Transient);
	Unscaled->AddToRoot();

	{
		// Every bone keeps its place and its rotation. The scale of the bones above it goes into its offset instead,
		// so the skin is deformed exactly as before (as long as the scales are uniform, which they are after imports).
		FScopedSkeletalMeshPostEditChange PostEditChange(Unscaled);
		TArray<FVector> GlobalScales;
		ComputeRefGlobalScales(Mesh->GetRefSkeleton(), GlobalScales);
		{
			FReferenceSkeletonModifier Modifier(Unscaled->GetRefSkeleton(), Unscaled->GetSkeleton());
			for (int32 BoneIndex = 0; BoneIndex < RealRefPose.Num(); ++BoneIndex)
			{
				const int32 ParentIndex = Mesh->GetRefSkeleton().GetParentIndex(BoneIndex);
				FTransform Local = RealRefPose[BoneIndex];
				Local.SetTranslation(Local.GetTranslation() * (ParentIndex == INDEX_NONE ? FVector::OneVector : GlobalScales[ParentIndex]));
				Local.SetScale3D(FVector::OneVector);
				Modifier.UpdateRefPoseTransform(BoneIndex, Local);
			}
		}
		Unscaled->CalculateInvRefMatrices();
	}
	FAssetCompilingManager::Get().FinishCompilationForObjects({ Unscaled });

	FUnscaledMeshEntry& Entry = GUnscaledMeshes.Add(Mesh);
	Entry.Unscaled = Unscaled;
	Entry.RealRefPose = RealRefPose;
	return Unscaled;
}

FOneClickRetargetManualBones UOneClickRetargetLibrary::SuggestManualBones(USkeletalMesh* Mesh)
{
	using namespace OneClickRetarget;

	if (!Mesh)
	{
		return FOneClickRetargetManualBones();
	}

	// the same two steps the automatic setup takes, on a rig that is thrown away afterwards
	FRetargetDefinition Definition;
	UIKRigDefinition* IKRig = NewObject<UIKRigDefinition>(GetTransientPackage(), NAME_None, RF_Transient);
	FGCObjectScopeGuard Guard(IKRig);
	const UIKRigController* Controller = UIKRigController::GetController(IKRig);
	if (Controller && Controller->SetSkeletalMesh(Mesh))
	{
		FAutoCharacterizeResults Results;
		Controller->AutoGenerateRetargetDefinition(Results);
		Definition = Results.AutoRetargetDefinition.RetargetDefinition;
	}

	FOneClickRetargetManualBones Bones = GetManualBonesFromDefinition(Definition);
	const bool bComplete = !Bones.Pelvis.IsNone() && !Bones.Chest.IsNone() &&
		!Bones.LeftUpperArm.IsNone() && !Bones.RightUpperArm.IsNone() && !Bones.LeftThigh.IsNone() && !Bones.RightThigh.IsNone();
	if (!bComplete)
	{
		FRetargetDefinition FromHierarchy;
		FString WhyNot;
		if (BuildDefinitionFromHierarchy(Mesh, FromHierarchy, WhyNot))
		{
			Bones = GetManualBonesFromDefinition(FromHierarchy);
		}
	}
	return Bones;
}

TArray<FAssetData> UOneClickRetargetLibrary::FindAnimationsForMesh(const USkeletalMesh* Mesh)
{
	TArray<FAssetData> Result;
	const USkeleton* Skeleton = Mesh ? Mesh->GetSkeleton() : nullptr;
	if (!Skeleton)
	{
		return Result;
	}

	FARFilter Filter;
	Filter.ClassPaths.Add(UAnimSequence::StaticClass()->GetClassPathName());
	Filter.TagsAndValues.Add(FName(TEXT("Skeleton")), FAssetData(Skeleton).GetExportTextName());

	const FAssetRegistryModule& AssetRegistryModule = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry"));
	AssetRegistryModule.Get().GetAssets(Filter, Result);
	return Result;
}

bool UOneClickRetargetLibrary::RetargetAnimations(
	USkeletalMesh* SourceMesh,
	USkeletalMesh* TargetMesh,
	const TArray<FAssetData>& Animations,
	const FOneClickRetargetOptions& InOptions,
	FOneClickRetargetReport& Report)
{
	using namespace OneClickRetarget;

	Report = FOneClickRetargetReport();

	// the engine's batch retarget reports its results through the content browser, which only exists with the editor UI
	if (!FSlateApplication::IsInitialized())
	{
		Fail(Report, TEXT("Retargeting needs the editor UI. Run it inside the editor, not from a commandlet."));
		return false;
	}

	FOneClickRetargetOptions Options = InOptions;
	const FString OutputFolder = GetOutputFolder(Options);
	Options.OutputFolder.Path = OutputFolder;

	UIKRetargeter* Retargeter = BuildRetargeter(SourceMesh, TargetMesh, Options, Report);
	if (!Retargeter)
	{
		return false;
	}

	// the batch operation deletes and renames assets, which can garbage collect: keep everything we own alive
	FGCObjectScopeGuard RetargeterGuard(Retargeter);
	FGCObjectScopeGuard SourceRigGuard(Report.SourceIKRig);
	FGCObjectScopeGuard TargetRigGuard(Report.TargetIKRig);

	TArray<FAssetData> AssetsToRetarget = Animations;
	if (AssetsToRetarget.IsEmpty())
	{
		AssetsToRetarget = FindAnimationsForMesh(SourceMesh);
		Note(Report, FString::Printf(TEXT("No animations were picked: found %d animation sequences on the source skeleton."), AssetsToRetarget.Num()));
	}

	// a result may never land on top of its own source
	if (Options.Prefix.IsEmpty() && Options.Suffix.IsEmpty())
	{
		for (const FAssetData& Asset : AssetsToRetarget)
		{
			if (Asset.PackagePath.ToString() == OutputFolder)
			{
				Options.Suffix = TEXT("_RTG");
				Warn(Report, TEXT("Some source animations live in the output folder: the suffix '_RTG' was added to the results."));
				break;
			}
		}
	}

	FIKRetargetBatchOperationContext Context;
	TArray<UAnimationAsset*> SourceAssets;
	for (const FAssetData& Asset : AssetsToRetarget)
	{
		if (UAnimationAsset* AnimationAsset = Cast<UAnimationAsset>(Asset.GetAsset()))
		{
			SourceAssets.Add(AnimationAsset);
			Context.AssetsToRetarget.Add(AnimationAsset);
		}
	}
	if (SourceAssets.IsEmpty())
	{
		Fail(Report, TEXT("There are no animations to retarget."));
		return false;
	}

	// BuildRetargeter made its rigs for this same stand-in when the target's bones carry a scale
	USkeletalMesh* const WorkTargetMesh = GetUnscaledMesh(TargetMesh);

	Context.SourceMesh = SourceMesh;
	Context.TargetMesh = WorkTargetMesh;
	Context.IKRetargetAsset = Retargeter;
	Context.NameRule.Prefix = Options.Prefix;
	Context.NameRule.Suffix = Options.Suffix;
	Context.NameRule.FolderPath = OutputFolder;
	Context.bUseSourcePath = false;
	Context.bOverwriteExistingFiles = Options.bOverwriteExisting;
	Context.bIncludeReferencedAssets = Options.bIncludeReferencedAssets;
	Context.bExportOnlyAnimatedBones = !Options.bKeyAllBones;

	// The engine's animation data code reports through the script exception channel, for example when a result gets
	// a track for a bone it already has one for. A Python caller would get those as an exception in place of the
	// report, although the retarget ran to its end. They go to the log instead; the report says how the result is.
	const FScopedScriptExceptionHandler EngineMessages([](const ELogVerbosity::Type Verbosity, const TCHAR* Message, const TCHAR* /*StackMessage*/)
	{
		UE_LOG(LogOneClickRetarget, Log, TEXT("Engine message during retarget: %s"), Message);
	});

	const double StartTime = FPlatformTime::Seconds();
	{
		UIKRetargetBatchOperation* BatchOperation = NewObject<UIKRetargetBatchOperation>();
		FGCObjectScopeGuard BatchGuard(BatchOperation);
		BatchOperation->RunRetarget(Context);
	}

	// results are found by name: FolderPath / Prefix + SourceName + Suffix
	TArray<TPair<UAnimSequence*, UAnimSequence*>> SequencePairs;
	TArray<UPackage*> PackagesToSave;
	for (UAnimationAsset* SourceAsset : SourceAssets)
	{
		const FString ResultName = Context.NameRule.Rename(SourceAsset);
		const FString ResultPath = OutputFolder / ResultName + TEXT(".") + ResultName;
		UAnimationAsset* ResultAsset = FindObject<UAnimationAsset>(nullptr, *ResultPath);
		if (!ResultAsset)
		{
			ResultAsset = LoadObject<UAnimationAsset>(nullptr, *ResultPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
		}
		if (!ResultAsset || ResultAsset == SourceAsset || ResultAsset->GetSkeleton() != TargetMesh->GetSkeleton())
		{
			Warn(Report, FString::Printf(TEXT("No retargeted result found for '%s' (expected '%s')."), *SourceAsset->GetName(), *ResultPath));
			continue;
		}

		Report.RetargetedAssets.Add(FAssetData(ResultAsset));
		Report.RetargetedSourceAssets.Add(FAssetData(SourceAsset));
		PackagesToSave.AddUnique(ResultAsset->GetOutermost());

		UAnimSequence* SourceSequence = Cast<UAnimSequence>(SourceAsset);
		UAnimSequence* ResultSequence = Cast<UAnimSequence>(ResultAsset);
		if (SourceSequence && ResultSequence)
		{
			SequencePairs.Emplace(SourceSequence, ResultSequence);
		}
	}

	Report.bSuccess = !Report.RetargetedAssets.IsEmpty();
	if (!Report.bSuccess)
	{
		Fail(Report, TEXT("The batch retarget produced no animations. See the Output Log for details."));
		return false;
	}
	Note(Report, FString::Printf(TEXT("Exported %d animations to '%s' in %.1f s."), Report.RetargetedAssets.Num(), *OutputFolder, FPlatformTime::Seconds() - StartTime));

	if (WorkTargetMesh != TargetMesh)
	{
		// from here on everything is the real mesh again: the keys, the preview mesh of the results and the kept rigs
		RestoreBoneScales(TargetMesh, SequencePairs);
		for (const FAssetData& Result : Report.RetargetedAssets)
		{
			if (UAnimationAsset* ResultAsset = Cast<UAnimationAsset>(Result.GetAsset()))
			{
				ResultAsset->SetPreviewMesh(TargetMesh);
				if (UAnimSequence* ResultSequence = Cast<UAnimSequence>(ResultAsset))
				{
					ResultSequence->SetRetargetSourceAsset(TargetMesh);
				}
			}
		}
	}

	// with IK on, the user chose hand and foot positions over bone directions: do not undo that
	if (Options.bExactBoneAlignment && Options.bMatchBoneDirectionsPerFrame && !Options.bEnableIK)
	{
		MatchBoneDirectionsPerFrame(SourceMesh, TargetMesh, SequencePairs, Report);
	}

	if (Options.bVerify)
	{
		VerifyAnimations(SourceMesh, TargetMesh, SequencePairs, Options, Report);
	}

	if (WorkTargetMesh != TargetMesh && Options.bKeepRetargetAssets)
	{
		// the stand-in is never saved: the kept assets have to name the real mesh
		if (const UIKRigController* RigController = UIKRigController::GetController(Report.TargetIKRig))
		{
			RigController->SetSkeletalMesh(TargetMesh);
		}
		if (const UIKRetargeterController* RetargeterController = UIKRetargeterController::GetController(Retargeter))
		{
			RetargeterController->SetPreviewMesh(ERetargetSourceOrTarget::Target, TargetMesh);
		}
		Note(Report, TEXT("The kept IK Rig and IK Retargeter point at the real target mesh. Opened by hand they will not preview correctly, because the engine's retargeter does not support scaled bones."));
	}

	if (Options.bSaveAssets)
	{
		if (Options.bKeepRetargetAssets)
		{
			PackagesToSave.AddUnique(Report.SourceIKRig->GetOutermost());
			PackagesToSave.AddUnique(Report.TargetIKRig->GetOutermost());
			PackagesToSave.AddUnique(Retargeter->GetOutermost());
		}
		if (!UEditorLoadingAndSavingUtils::SavePackages(PackagesToSave, false))
		{
			Warn(Report, TEXT("Some assets could not be saved. They are still open and unsaved in the editor."));
		}
	}

	return true;
}

FString UOneClickRetargetLibrary::ReportToString(const FOneClickRetargetReport& Report, const float ToleranceDegrees)
{
	return Report.ToString(ToleranceDegrees);
}

#undef LOCTEXT_NAMESPACE
