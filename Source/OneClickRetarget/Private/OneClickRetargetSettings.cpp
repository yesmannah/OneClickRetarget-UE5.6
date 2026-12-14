#include "OneClickRetargetSettings.h"

#include "Engine/SkeletalMesh.h"
#include "ReferenceSkeleton.h"

namespace
{
	TArray<FString> ListBoneNames(const USkeletalMesh* Mesh)
	{
		// "None" first, to clear an optional pick
		TArray<FString> Names;
		Names.Add(FName().ToString());
		if (Mesh)
		{
			const FReferenceSkeleton& RefSkeleton = Mesh->GetRefSkeleton();
			for (int32 BoneIndex = 0; BoneIndex < RefSkeleton.GetNum(); ++BoneIndex)
			{
				Names.Add(RefSkeleton.GetBoneName(BoneIndex).ToString());
			}
		}
		return Names;
	}
}

TArray<FString> UOneClickRetargetSettings::GetSourceBoneNames() const
{
	return ListBoneNames(SourceMesh);
}

TArray<FString> UOneClickRetargetSettings::GetTargetBoneNames() const
{
	return ListBoneNames(TargetMesh);
}

FOneClickRetargetManualBones UOneClickRetargetSettings::GetManualBones(const bool bSource) const
{
	FOneClickRetargetManualBones Bones;
	if (bSource)
	{
		Bones.bEnabled = bPickSourceBonesByHand;
		Bones.Pelvis = SourcePelvis;
		Bones.Chest = SourceChest;
		Bones.Head = SourceHead;
		Bones.LeftUpperArm = SourceLeftUpperArm;
		Bones.LeftHand = SourceLeftHand;
		Bones.RightUpperArm = SourceRightUpperArm;
		Bones.RightHand = SourceRightHand;
		Bones.LeftThigh = SourceLeftThigh;
		Bones.LeftFoot = SourceLeftFoot;
		Bones.RightThigh = SourceRightThigh;
		Bones.RightFoot = SourceRightFoot;
	}
	else
	{
		Bones.bEnabled = bPickTargetBonesByHand;
		Bones.Pelvis = TargetPelvis;
		Bones.Chest = TargetChest;
		Bones.Head = TargetHead;
		Bones.LeftUpperArm = TargetLeftUpperArm;
		Bones.LeftHand = TargetLeftHand;
		Bones.RightUpperArm = TargetRightUpperArm;
		Bones.RightHand = TargetRightHand;
		Bones.LeftThigh = TargetLeftThigh;
		Bones.LeftFoot = TargetLeftFoot;
		Bones.RightThigh = TargetRightThigh;
		Bones.RightFoot = TargetRightFoot;
	}
	return Bones;
}

void UOneClickRetargetSettings::SetManualBones(const bool bSource, const FOneClickRetargetManualBones& Bones)
{
	if (bSource)
	{
		bPickSourceBonesByHand = Bones.bEnabled;
		SourcePelvis = Bones.Pelvis;
		SourceChest = Bones.Chest;
		SourceHead = Bones.Head;
		SourceLeftUpperArm = Bones.LeftUpperArm;
		SourceLeftHand = Bones.LeftHand;
		SourceRightUpperArm = Bones.RightUpperArm;
		SourceRightHand = Bones.RightHand;
		SourceLeftThigh = Bones.LeftThigh;
		SourceLeftFoot = Bones.LeftFoot;
		SourceRightThigh = Bones.RightThigh;
		SourceRightFoot = Bones.RightFoot;
	}
	else
	{
		bPickTargetBonesByHand = Bones.bEnabled;
		TargetPelvis = Bones.Pelvis;
		TargetChest = Bones.Chest;
		TargetHead = Bones.Head;
		TargetLeftUpperArm = Bones.LeftUpperArm;
		TargetLeftHand = Bones.LeftHand;
		TargetRightUpperArm = Bones.RightUpperArm;
		TargetRightHand = Bones.RightHand;
		TargetLeftThigh = Bones.LeftThigh;
		TargetLeftFoot = Bones.LeftFoot;
		TargetRightThigh = Bones.RightThigh;
		TargetRightFoot = Bones.RightFoot;
	}
}

FOneClickRetargetOptions UOneClickRetargetSettings::MakeOptions() const
{
	FOneClickRetargetOptions Result = Options;
	Result.SourceManualBones = GetManualBones(true);
	Result.TargetManualBones = GetManualBones(false);
	return Result;
}

bool UOneClickRetargetSettings::IsManualBoneProperty(const FName PropertyName, bool& bOutSource)
{
	static const TSet<FName> SourceNames =
	{
		GET_MEMBER_NAME_CHECKED(UOneClickRetargetSettings, bPickSourceBonesByHand),
		GET_MEMBER_NAME_CHECKED(UOneClickRetargetSettings, SourcePelvis),
		GET_MEMBER_NAME_CHECKED(UOneClickRetargetSettings, SourceChest),
		GET_MEMBER_NAME_CHECKED(UOneClickRetargetSettings, SourceHead),
		GET_MEMBER_NAME_CHECKED(UOneClickRetargetSettings, SourceLeftUpperArm),
		GET_MEMBER_NAME_CHECKED(UOneClickRetargetSettings, SourceLeftHand),
		GET_MEMBER_NAME_CHECKED(UOneClickRetargetSettings, SourceRightUpperArm),
		GET_MEMBER_NAME_CHECKED(UOneClickRetargetSettings, SourceRightHand),
		GET_MEMBER_NAME_CHECKED(UOneClickRetargetSettings, SourceLeftThigh),
		GET_MEMBER_NAME_CHECKED(UOneClickRetargetSettings, SourceLeftFoot),
		GET_MEMBER_NAME_CHECKED(UOneClickRetargetSettings, SourceRightThigh),
		GET_MEMBER_NAME_CHECKED(UOneClickRetargetSettings, SourceRightFoot),
	};
	static const TSet<FName> TargetNames =
	{
		GET_MEMBER_NAME_CHECKED(UOneClickRetargetSettings, bPickTargetBonesByHand),
		GET_MEMBER_NAME_CHECKED(UOneClickRetargetSettings, TargetPelvis),
		GET_MEMBER_NAME_CHECKED(UOneClickRetargetSettings, TargetChest),
		GET_MEMBER_NAME_CHECKED(UOneClickRetargetSettings, TargetHead),
		GET_MEMBER_NAME_CHECKED(UOneClickRetargetSettings, TargetLeftUpperArm),
		GET_MEMBER_NAME_CHECKED(UOneClickRetargetSettings, TargetLeftHand),
		GET_MEMBER_NAME_CHECKED(UOneClickRetargetSettings, TargetRightUpperArm),
		GET_MEMBER_NAME_CHECKED(UOneClickRetargetSettings, TargetRightHand),
		GET_MEMBER_NAME_CHECKED(UOneClickRetargetSettings, TargetLeftThigh),
		GET_MEMBER_NAME_CHECKED(UOneClickRetargetSettings, TargetLeftFoot),
		GET_MEMBER_NAME_CHECKED(UOneClickRetargetSettings, TargetRightThigh),
		GET_MEMBER_NAME_CHECKED(UOneClickRetargetSettings, TargetRightFoot),
	};
	bOutSource = SourceNames.Contains(PropertyName);
	return bOutSource || TargetNames.Contains(PropertyName);
}
