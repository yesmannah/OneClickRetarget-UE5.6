#include "OneClickRetargetCharacterizer.h"

#include "AnimationRuntime.h"
#include "Engine/SkeletalMesh.h"
#include "OneClickRetargetTypes.h"
#include "ReferenceSkeleton.h"
#include "Rig/IKRigDefinition.h"

namespace OneClickRetarget
{
	namespace
	{
		/** The reference skeleton with everything the search needs precomputed. */
		struct FHierarchy
		{
			const FReferenceSkeleton& RefSkeleton;
			TArray<FTransform> Globals;
			TArray<TArray<int32>> Children;
			/** Number of bones on the longest path below a bone (0 for a leaf). */
			TArray<int32> Depth;
			TArray<double> LowestZ;
			TArray<double> HighestZ;
			/** Furthest sideways distance from the centre line reached by a bone or anything below it. */
			TArray<double> WidestX;
			/** Which side that furthest point is on: +1 or -1. */
			TArray<int32> WidestSide;
			/** Length of the longest run of bones below a bone, measured along the bones (0 for a leaf). */
			TArray<double> LengthBelow;
			double CentreX = 0.0;
			double Height = 0.0;

			explicit FHierarchy(const FReferenceSkeleton& InRefSkeleton)
				: RefSkeleton(InRefSkeleton)
			{
				const int32 NumBones = RefSkeleton.GetNum();
				FAnimationRuntime::FillUpComponentSpaceTransforms(RefSkeleton, RefSkeleton.GetRefBonePose(), Globals);

				Children.SetNum(NumBones);
				Depth.Init(0, NumBones);
				LowestZ.SetNum(NumBones);
				HighestZ.SetNum(NumBones);
				WidestX.Init(0.0, NumBones);
				WidestSide.Init(1, NumBones);
				LengthBelow.Init(0.0, NumBones);

				FBox Box(ForceInit);
				for (int32 BoneIndex = 0; BoneIndex < NumBones; ++BoneIndex)
				{
					Box += Globals[BoneIndex].GetLocation();
					const int32 ParentIndex = RefSkeleton.GetParentIndex(BoneIndex);
					if (ParentIndex != INDEX_NONE)
					{
						Children[ParentIndex].Add(BoneIndex);
					}
				}
				Height = Box.IsValid ? Box.GetSize().Z : 0.0;
			}

			/** Children come after their parents in a reference skeleton, so one pass from the back covers every subtree. */
			void Summarize(const double InCentreX)
			{
				CentreX = InCentreX;
				for (int32 BoneIndex = RefSkeleton.GetNum() - 1; BoneIndex >= 0; --BoneIndex)
				{
					const FVector Location = Globals[BoneIndex].GetLocation();
					Depth[BoneIndex] = 0;
					LengthBelow[BoneIndex] = 0.0;
					LowestZ[BoneIndex] = Location.Z;
					HighestZ[BoneIndex] = Location.Z;
					WidestX[BoneIndex] = FMath::Abs(Location.X - CentreX);
					WidestSide[BoneIndex] = Location.X >= CentreX ? 1 : -1;
					for (const int32 ChildIndex : Children[BoneIndex])
					{
						if (WidestX[ChildIndex] > WidestX[BoneIndex])
						{
							WidestSide[BoneIndex] = WidestSide[ChildIndex];
						}
						Depth[BoneIndex] = FMath::Max(Depth[BoneIndex], Depth[ChildIndex] + 1);
						LengthBelow[BoneIndex] = FMath::Max(LengthBelow[BoneIndex], Reach(ChildIndex));
						LowestZ[BoneIndex] = FMath::Min(LowestZ[BoneIndex], LowestZ[ChildIndex]);
						HighestZ[BoneIndex] = FMath::Max(HighestZ[BoneIndex], HighestZ[ChildIndex]);
						WidestX[BoneIndex] = FMath::Max(WidestX[BoneIndex], WidestX[ChildIndex]);
					}
				}
			}

			FName Name(const int32 BoneIndex) const { return RefSkeleton.GetBoneName(BoneIndex); }
			/** How far the skeleton goes on from the parent of a bone when it continues through that bone. */
			double Reach(const int32 BoneIndex) const
			{
				const int32 ParentIndex = RefSkeleton.GetParentIndex(BoneIndex);
				const double Length = ParentIndex == INDEX_NONE ? 0.0 : FVector::Dist(Globals[BoneIndex].GetLocation(), Globals[ParentIndex].GetLocation());
				return Length + LengthBelow[BoneIndex];
			}
			double X(const int32 BoneIndex) const { return Globals[BoneIndex].GetLocation().X; }
			double Z(const int32 BoneIndex) const { return Globals[BoneIndex].GetLocation().Z; }
		};

		/** +1 for the character's left side, -1 for its right side. Names win, the position decides otherwise. */
		int32 GetSide(const FHierarchy& Hierarchy, const int32 BoneIndex)
		{
			const FString Name = Hierarchy.Name(BoneIndex).ToString().ToLower();
			const auto Has = [&Name](const TCHAR* Word, const TCHAR* Prefix, const TCHAR* Suffix, const TCHAR* Middle)
			{
				return Name.Contains(Word) || Name.StartsWith(Prefix) || Name.EndsWith(Suffix) || Name.Contains(Middle);
			};
			const bool bLeft = Has(TEXT("left"), TEXT("l_"), TEXT("_l"), TEXT("_l_"));
			const bool bRight = Has(TEXT("right"), TEXT("r_"), TEXT("_r"), TEXT("_r_"));
			if (bLeft != bRight)
			{
				return bLeft ? 1 : -1;
			}
			return Hierarchy.X(BoneIndex) >= Hierarchy.CentreX ? 1 : -1;
		}

		/** Walks down from a bone, always into the child chosen by Pick, until Stop says so or a leaf is reached. */
		template <typename PickType, typename StopType>
		TArray<int32> FollowPath(const FHierarchy& Hierarchy, const int32 StartIndex, PickType Pick, StopType Stop)
		{
			TArray<int32> Path;
			int32 BoneIndex = StartIndex;
			while (BoneIndex != INDEX_NONE)
			{
				Path.Add(BoneIndex);
				if (Hierarchy.Children[BoneIndex].IsEmpty() || Stop(BoneIndex))
				{
					break;
				}
				int32 Best = INDEX_NONE;
				for (const int32 ChildIndex : Hierarchy.Children[BoneIndex])
				{
					if (Best == INDEX_NONE || Pick(ChildIndex, Best))
					{
						Best = ChildIndex;
					}
				}
				BoneIndex = Best;
			}
			return Path;
		}

		int32 CountBranches(const FHierarchy& Hierarchy, const int32 BoneIndex, const int32 MinDepth)
		{
			int32 Count = 0;
			for (const int32 ChildIndex : Hierarchy.Children[BoneIndex])
			{
				if (Hierarchy.Depth[ChildIndex] >= MinDepth)
				{
					++Count;
				}
			}
			return Count;
		}

		const TCHAR* GetFingerName(const FString& LowerBoneName)
		{
			if (LowerBoneName.Contains(TEXT("thumb"))) { return TEXT("Thumb"); }
			if (LowerBoneName.Contains(TEXT("index"))) { return TEXT("Index"); }
			if (LowerBoneName.Contains(TEXT("middle"))) { return TEXT("Middle"); }
			if (LowerBoneName.Contains(TEXT("ring"))) { return TEXT("Ring"); }
			if (LowerBoneName.Contains(TEXT("pinky")) || LowerBoneName.Contains(TEXT("little"))) { return TEXT("Pinky"); }
			return nullptr;
		}

		/** Fingers are told apart by name; without names there is no telling which is which. */
		void AddFingerChains(const FHierarchy& Hierarchy, const int32 HandIndex, const TCHAR* Side, FRetargetDefinition& OutDefinition)
		{
			TSet<FName> UsedNames;
			for (const int32 FingerStart : Hierarchy.Children[HandIndex])
			{
				if (Hierarchy.Depth[FingerStart] < 1)
				{
					continue;
				}
				const TCHAR* Finger = GetFingerName(Hierarchy.Name(FingerStart).ToString().ToLower());
				if (!Finger)
				{
					continue;
				}
				const FName ChainName(*FString::Printf(TEXT("%s%s"), Side, Finger));
				if (UsedNames.Contains(ChainName))
				{
					continue;
				}
				UsedNames.Add(ChainName);
				const TArray<int32> FingerPath = FollowPath(Hierarchy, FingerStart,
					[&Hierarchy](const int32 A, const int32 B) { return Hierarchy.Depth[A] > Hierarchy.Depth[B]; },
					[](const int32) { return false; });
				OutDefinition.AddBoneChain(ChainName, Hierarchy.Name(FingerPath[0]), Hierarchy.Name(FingerPath.Last()));
			}
		}
	}

	void LogHierarchy(const USkeletalMesh* Mesh)
	{
		if (!Mesh)
		{
			return;
		}
		const FHierarchy Hierarchy(Mesh->GetRefSkeleton());
		UE_LOG(LogTemp, Warning, TEXT("OneClickRetarget: bone hierarchy of '%s' (%d bones)"), *Mesh->GetName(), Hierarchy.RefSkeleton.GetNum());
		for (int32 BoneIndex = 0; BoneIndex < Hierarchy.RefSkeleton.GetNum(); ++BoneIndex)
		{
			const int32 ParentIndex = Hierarchy.RefSkeleton.GetParentIndex(BoneIndex);
			const FVector Location = Hierarchy.Globals[BoneIndex].GetLocation();
			UE_LOG(LogTemp, Warning, TEXT("OneClickRetarget:   %-32s parent %-32s at (%8.2f %8.2f %8.2f)"),
				*Hierarchy.Name(BoneIndex).ToString(),
				ParentIndex == INDEX_NONE ? TEXT("-") : *Hierarchy.Name(ParentIndex).ToString(),
				Location.X, Location.Y, Location.Z);
		}
	}

	bool BuildDefinitionFromHierarchy(const USkeletalMesh* Mesh, FRetargetDefinition& OutDefinition, FString& OutWhyNot)
	{
		if (!Mesh || Mesh->GetRefSkeleton().GetNum() < 8)
		{
			OutWhyNot = TEXT("the skeleton has fewer than 8 bones");
			return false;
		}

		FHierarchy Hierarchy(Mesh->GetRefSkeleton());
		Hierarchy.Summarize(0.0);
		const int32 NumBones = Hierarchy.RefSkeleton.GetNum();
		const double Reach = Hierarchy.Height * 0.2;
		if (Hierarchy.Height <= UE_KINDA_SMALL_NUMBER)
		{
			OutWhyNot = TEXT("all bones are at the same height");
			return false;
		}

		// Pelvis: the first bone from the top of the hierarchy that a spine rises from and two legs hang down from.
		// The legs may hang off the bone itself or off a single bone in between (hip > pelvis > thighs).
		int32 PelvisIndex = INDEX_NONE;
		int32 SpineStart = INDEX_NONE;
		TArray<int32> LegStarts;
		for (int32 BoneIndex = 0; BoneIndex < NumBones && PelvisIndex == INDEX_NONE; ++BoneIndex)
		{
			int32 Up = INDEX_NONE;
			for (const int32 ChildIndex : Hierarchy.Children[BoneIndex])
			{
				if (Hierarchy.Depth[ChildIndex] >= 1 &&
					Hierarchy.HighestZ[ChildIndex] > Hierarchy.Z(BoneIndex) + Reach &&
					(Up == INDEX_NONE || Hierarchy.HighestZ[ChildIndex] > Hierarchy.HighestZ[Up]))
				{
					Up = ChildIndex;
				}
			}
			if (Up == INDEX_NONE)
			{
				continue;
			}

			int32 Fork = BoneIndex;
			for (int32 Step = 0; Step < 3; ++Step)
			{
				TArray<int32> Down;
				for (const int32 ChildIndex : Hierarchy.Children[Fork])
				{
					if (ChildIndex != Up && Hierarchy.Depth[ChildIndex] >= 1 && Hierarchy.LowestZ[ChildIndex] < Hierarchy.Z(BoneIndex) - Reach)
					{
						Down.Add(ChildIndex);
					}
				}
				if (Down.Num() >= 2)
				{
					// the two that reach lowest are the legs (a tail or a skirt would not reach the floor)
					Down.Sort([&Hierarchy](const int32 A, const int32 B) { return Hierarchy.LowestZ[A] < Hierarchy.LowestZ[B]; });
					PelvisIndex = BoneIndex;
					SpineStart = Up;
					LegStarts = { Down[0], Down[1] };
					break;
				}
				if (Down.Num() != 1)
				{
					break;
				}
				Fork = Down[0];
			}
		}
		if (PelvisIndex == INDEX_NONE)
		{
			OutWhyNot = TEXT("no bone was found that a spine rises from and two legs hang down from");
			return false;
		}
		Hierarchy.Summarize(Hierarchy.X(PelvisIndex));

		OutDefinition = FRetargetDefinition();
		OutDefinition.RootBone = Hierarchy.Name(PelvisIndex);

		// a root bone above the pelvis carries the root motion
		const int32 PelvisParent = Hierarchy.RefSkeleton.GetParentIndex(PelvisIndex);
		if (PelvisParent != INDEX_NONE)
		{
			OutDefinition.AddBoneChain(TEXT("Root"), Hierarchy.Name(PelvisParent), Hierarchy.Name(PelvisParent));
		}

		// Legs: hip, knee, ankle and one foot bone. Anything further down is a toe tip.
		{
			const bool bFirstIsLeft = Hierarchy.X(LegStarts[0]) > Hierarchy.X(LegStarts[1]);
			for (int32 LegIndex = 0; LegIndex < 2; ++LegIndex)
			{
				TArray<int32> Path = FollowPath(Hierarchy, LegStarts[LegIndex],
					[&Hierarchy](const int32 A, const int32 B) { return Hierarchy.LowestZ[A] < Hierarchy.LowestZ[B]; },
					[](const int32) { return false; });
				if (Path.Num() < 3)
				{
					OutWhyNot = FString::Printf(TEXT("the leg starting at '%s' has fewer than 3 bones"), *Hierarchy.Name(LegStarts[LegIndex]).ToString());
					return false;
				}
				Path.SetNum(FMath::Min(Path.Num(), 4));
				const bool bLeft = (LegIndex == 0) == bFirstIsLeft;
				OutDefinition.AddBoneChain(bLeft ? TEXT("LeftLeg") : TEXT("RightLeg"), Hierarchy.Name(Path[0]), Hierarchy.Name(Path.Last()));
			}
		}

		// An arm is a branch of at least three bones that reaches well out to one side.
		// Bones for clothes, breasts or pockets branch off the spine too, but stay close to the body.
		const auto FindArms = [&Hierarchy](const int32 BoneIndex, int32& OutLeft, int32& OutRight)
		{
			OutLeft = INDEX_NONE;
			OutRight = INDEX_NONE;
			for (const int32 ChildIndex : Hierarchy.Children[BoneIndex])
			{
				if (Hierarchy.Depth[ChildIndex] < 2 || Hierarchy.WidestX[ChildIndex] < Hierarchy.Height * 0.12)
				{
					continue;
				}
				int32& Best = Hierarchy.WidestSide[ChildIndex] > 0 ? OutLeft : OutRight;
				if (Best == INDEX_NONE || Hierarchy.WidestX[ChildIndex] > Hierarchy.WidestX[Best])
				{
					Best = ChildIndex;
				}
			}
			return OutLeft != INDEX_NONE && OutRight != INDEX_NONE;
		};

		// Spine: up from the pelvis to the chest, the bone both arms are attached to.
		int32 LeftArmStart = INDEX_NONE;
		int32 RightArmStart = INDEX_NONE;
		const TArray<int32> SpinePath = FollowPath(Hierarchy, SpineStart,
			[&Hierarchy](const int32 A, const int32 B) { return Hierarchy.HighestZ[A] > Hierarchy.HighestZ[B]; },
			[&FindArms](const int32 BoneIndex) { int32 Left; int32 Right; return FindArms(BoneIndex, Left, Right); });
		const int32 ChestIndex = SpinePath.Last();
		if (!FindArms(ChestIndex, LeftArmStart, RightArmStart))
		{
			OutWhyNot = FString::Printf(TEXT("no bone above '%s' has an arm on each side"), *Hierarchy.Name(PelvisIndex).ToString());
			return false;
		}
		OutDefinition.AddBoneChain(TEXT("Spine"), Hierarchy.Name(SpinePath[0]), Hierarchy.Name(ChestIndex));

		// the neck is whatever else rises highest from the chest
		const TArray<int32> ArmStarts = { LeftArmStart, RightArmStart };
		int32 NeckStart = INDEX_NONE;
		for (const int32 ChildIndex : Hierarchy.Children[ChestIndex])
		{
			if (ChildIndex == LeftArmStart || ChildIndex == RightArmStart || Hierarchy.HighestZ[ChildIndex] < Hierarchy.Z(ChestIndex) + Hierarchy.Height * 0.03)
			{
				continue;
			}
			if (NeckStart == INDEX_NONE || Hierarchy.HighestZ[ChildIndex] > Hierarchy.HighestZ[NeckStart])
			{
				NeckStart = ChildIndex;
			}
		}

		// Neck and head
		if (NeckStart != INDEX_NONE)
		{
			const TArray<int32> NeckPath = FollowPath(Hierarchy, NeckStart,
				[&Hierarchy](const int32 A, const int32 B) { return Hierarchy.HighestZ[A] > Hierarchy.HighestZ[B]; },
				[&Hierarchy](const int32 BoneIndex) { return Hierarchy.Children[BoneIndex].Num() >= 2; });

			int32 HeadAt = NeckPath.IndexOfByPredicate([&Hierarchy](const int32 BoneIndex)
			{
				return Hierarchy.Name(BoneIndex).ToString().Contains(TEXT("head"), ESearchCase::IgnoreCase);
			});
			if (HeadAt == INDEX_NONE)
			{
				// without a name to go by: the last bone, unless it is just the tip of the head
				const bool bEndsInTip = Hierarchy.Children[NeckPath.Last()].IsEmpty() && NeckPath.Num() >= 3;
				HeadAt = bEndsInTip ? NeckPath.Num() - 2 : NeckPath.Num() - 1;
			}
			if (HeadAt > 0)
			{
				OutDefinition.AddBoneChain(TEXT("Neck"), Hierarchy.Name(NeckPath[0]), Hierarchy.Name(NeckPath[HeadAt - 1]));
			}
			OutDefinition.AddBoneChain(TEXT("Head"), Hierarchy.Name(NeckPath[HeadAt]), Hierarchy.Name(NeckPath[HeadAt]));
		}

		// Arms: down the longest path until the hand, the bone the fingers spread out from (or the last bone).
		// Sleeves, armour and twist helpers also spread out from the shoulder or the upper arm. The hand is told apart
		// by what is left below it: fingers are a small part of the arm, the rest of the arm is not.
		for (const int32 ArmStart : ArmStarts)
		{
			const double ArmLength = Hierarchy.LengthBelow[ArmStart];
			const TArray<int32> Path = FollowPath(Hierarchy, ArmStart,
				[&Hierarchy](const int32 A, const int32 B) { return Hierarchy.Reach(A) > Hierarchy.Reach(B); },
				[&Hierarchy, ArmLength](const int32 BoneIndex)
				{
					return CountBranches(Hierarchy, BoneIndex, 1) >= 3 && Hierarchy.LengthBelow[BoneIndex] <= ArmLength * 0.4;
				});
			if (Path.Num() < 3)
			{
				OutWhyNot = FString::Printf(TEXT("the arm starting at '%s' has fewer than 3 bones"), *Hierarchy.Name(ArmStart).ToString());
				return false;
			}
			const bool bLeft = ArmStart == LeftArmStart;
			const TCHAR* Side = bLeft ? TEXT("Left") : TEXT("Right");

			// with four or more bones the first one is the collar bone
			const int32 ArmFirst = Path.Num() >= 4 ? 1 : 0;
			if (ArmFirst == 1)
			{
				OutDefinition.AddBoneChain(FName(*FString::Printf(TEXT("%sClavicle"), Side)), Hierarchy.Name(Path[0]), Hierarchy.Name(Path[0]));
			}
			OutDefinition.AddBoneChain(FName(*FString::Printf(TEXT("%sArm"), Side)), Hierarchy.Name(Path[ArmFirst]), Hierarchy.Name(Path.Last()));

			AddFingerChains(Hierarchy, Path.Last(), Side, OutDefinition);
		}

		return true;
	}

	FOneClickRetargetManualBones GetManualBonesFromDefinition(const FRetargetDefinition& Definition)
	{
		const auto Start = [&Definition](const TCHAR* ChainName)
		{
			const FBoneChain* Chain = Definition.BoneChains.FindByPredicate([ChainName](const FBoneChain& Each) { return Each.ChainName == FName(ChainName); });
			return Chain ? Chain->StartBone.BoneName : FName();
		};
		const auto End = [&Definition](const TCHAR* ChainName)
		{
			const FBoneChain* Chain = Definition.BoneChains.FindByPredicate([ChainName](const FBoneChain& Each) { return Each.ChainName == FName(ChainName); });
			return Chain ? Chain->EndBone.BoneName : FName();
		};

		FOneClickRetargetManualBones Bones;
		Bones.Pelvis = Definition.RootBone;
		Bones.Chest = End(TEXT("Spine"));
		Bones.Head = Start(TEXT("Head"));
		Bones.LeftUpperArm = Start(TEXT("LeftArm"));
		Bones.LeftHand = End(TEXT("LeftArm"));
		Bones.RightUpperArm = Start(TEXT("RightArm"));
		Bones.RightHand = End(TEXT("RightArm"));
		Bones.LeftThigh = Start(TEXT("LeftLeg"));
		Bones.LeftFoot = End(TEXT("LeftLeg"));
		Bones.RightThigh = Start(TEXT("RightLeg"));
		Bones.RightFoot = End(TEXT("RightLeg"));
		return Bones;
	}

	bool BuildDefinitionFromManualBones(const USkeletalMesh* Mesh, const FOneClickRetargetManualBones& Bones, FRetargetDefinition& OutDefinition, FString& OutWhyNot)
	{
		if (!Mesh)
		{
			OutWhyNot = TEXT("there is no mesh");
			return false;
		}

		FHierarchy Hierarchy(Mesh->GetRefSkeleton());
		Hierarchy.Summarize(0.0);
		const FReferenceSkeleton& RefSkeleton = Hierarchy.RefSkeleton;

		const auto Find = [&RefSkeleton, &OutWhyNot](const FName BoneName, const TCHAR* Label, const bool bRequired, int32& OutIndex)
		{
			OutIndex = BoneName.IsNone() ? INDEX_NONE : RefSkeleton.FindBoneIndex(BoneName);
			if (OutIndex != INDEX_NONE)
			{
				return true;
			}
			if (BoneName.IsNone())
			{
				if (!bRequired)
				{
					return true;
				}
				OutWhyNot = FString::Printf(TEXT("no bone was picked for %s"), Label);
				return false;
			}
			OutWhyNot = FString::Printf(TEXT("'%s', picked for %s, is not a bone of this skeleton"), *BoneName.ToString(), Label);
			return false;
		};

		// the bones from just below Ancestor down to Bone; empty when Bone is not below Ancestor
		const auto PathBelow = [&RefSkeleton](const int32 Ancestor, const int32 Bone)
		{
			TArray<int32> Path;
			int32 BoneIndex = Bone;
			while (BoneIndex != INDEX_NONE && BoneIndex != Ancestor)
			{
				Path.Insert(BoneIndex, 0);
				BoneIndex = RefSkeleton.GetParentIndex(BoneIndex);
			}
			if (BoneIndex == INDEX_NONE)
			{
				Path.Reset();
			}
			return Path;
		};

		int32 Pelvis, Chest, Head;
		if (!Find(Bones.Pelvis, TEXT("Pelvis"), true, Pelvis) || !Find(Bones.Chest, TEXT("Chest"), true, Chest) || !Find(Bones.Head, TEXT("Head"), false, Head))
		{
			return false;
		}

		OutDefinition = FRetargetDefinition();
		OutDefinition.RootBone = Hierarchy.Name(Pelvis);

		const int32 PelvisParent = RefSkeleton.GetParentIndex(Pelvis);
		if (PelvisParent != INDEX_NONE)
		{
			OutDefinition.AddBoneChain(TEXT("Root"), Hierarchy.Name(PelvisParent), Hierarchy.Name(PelvisParent));
		}

		const TArray<int32> SpinePath = PathBelow(Pelvis, Chest);
		if (SpinePath.IsEmpty())
		{
			OutWhyNot = FString::Printf(TEXT("the chest '%s' has to be a bone below the pelvis '%s' in the bone hierarchy (a child, grandchild, ...)"),
				*Bones.Chest.ToString(), *Bones.Pelvis.ToString());
			return false;
		}
		OutDefinition.AddBoneChain(TEXT("Spine"), Hierarchy.Name(SpinePath[0]), Hierarchy.Name(Chest));

		if (Head != INDEX_NONE)
		{
			const TArray<int32> NeckPath = PathBelow(Chest, Head);
			if (NeckPath.IsEmpty())
			{
				OutWhyNot = FString::Printf(TEXT("the head '%s' has to be a bone below the chest '%s' in the bone hierarchy"), *Bones.Head.ToString(), *Bones.Chest.ToString());
				return false;
			}
			if (NeckPath.Num() >= 2)
			{
				OutDefinition.AddBoneChain(TEXT("Neck"), Hierarchy.Name(NeckPath[0]), Hierarchy.Name(NeckPath[NeckPath.Num() - 2]));
			}
			OutDefinition.AddBoneChain(TEXT("Head"), Hierarchy.Name(Head), Hierarchy.Name(Head));
		}

		struct FLimb
		{
			const TCHAR* Side;
			const TCHAR* Part;
			FName StartName;
			FName EndName;
			const TCHAR* StartLabel;
			const TCHAR* EndLabel;
		};
		const FLimb Limbs[] =
		{
			{ TEXT("Left"), TEXT("Arm"), Bones.LeftUpperArm, Bones.LeftHand, TEXT("Left Upper Arm"), TEXT("Left Hand") },
			{ TEXT("Right"), TEXT("Arm"), Bones.RightUpperArm, Bones.RightHand, TEXT("Right Upper Arm"), TEXT("Right Hand") },
			{ TEXT("Left"), TEXT("Leg"), Bones.LeftThigh, Bones.LeftFoot, TEXT("Left Thigh"), TEXT("Left Foot") },
			{ TEXT("Right"), TEXT("Leg"), Bones.RightThigh, Bones.RightFoot, TEXT("Right Thigh"), TEXT("Right Foot") },
		};
		for (const FLimb& Limb : Limbs)
		{
			int32 Start, End;
			if (!Find(Limb.StartName, Limb.StartLabel, true, Start) || !Find(Limb.EndName, Limb.EndLabel, true, End))
			{
				return false;
			}
			if (PathBelow(Start, End).IsEmpty())
			{
				OutWhyNot = FString::Printf(TEXT("%s '%s' has to be a bone below %s '%s' in the bone hierarchy"),
					Limb.EndLabel, *Limb.EndName.ToString(), Limb.StartLabel, *Limb.StartName.ToString());
				return false;
			}

			const bool bArm = FCString::Strcmp(Limb.Part, TEXT("Arm")) == 0;
			if (bArm)
			{
				// whatever sits between the chest and the upper arm is the collar bone
				const TArray<int32> FromChest = PathBelow(Chest, Start);
				if (FromChest.Num() >= 2)
				{
					OutDefinition.AddBoneChain(FName(*FString::Printf(TEXT("%sClavicle"), Limb.Side)), Hierarchy.Name(FromChest[0]), Hierarchy.Name(FromChest[FromChest.Num() - 2]));
				}
			}
			OutDefinition.AddBoneChain(FName(*FString::Printf(TEXT("%s%s"), Limb.Side, Limb.Part)), Hierarchy.Name(Start), Hierarchy.Name(End));
			if (bArm)
			{
				AddFingerChains(Hierarchy, End, Limb.Side, OutDefinition);
			}
		}
		return true;
	}
}
