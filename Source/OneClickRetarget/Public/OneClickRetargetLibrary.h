#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "OneClickRetargetTypes.h"
#include "OneClickRetargetLibrary.generated.h"

class USkeletalMesh;
class UIKRetargeter;

/** One click retargeting, callable from C++, Blueprint (editor utility) and Python. */
UCLASS()
class ONECLICKRETARGET_API UOneClickRetargetLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:

	/**
	 * Builds both IK Rigs and a ready to use IK Retargeter for the given pair of meshes.
	 * Chains are detected from the skeletons, mapped by name and the target retarget pose is aligned to the source.
	 * @return the retargeter, or null when one of the skeletons could not be characterized.
	 */
	UFUNCTION(BlueprintCallable, Category = "One Click Retarget")
	static UIKRetargeter* BuildRetargeter(
		USkeletalMesh* SourceMesh,
		USkeletalMesh* TargetMesh,
		const FOneClickRetargetOptions& Options,
		FOneClickRetargetReport& Report);

	/**
	 * The main bones the automatic detection finds on a mesh, as a starting point for picking bones by hand.
	 * Bones that were not found stay empty. Enabled is left off.
	 */
	UFUNCTION(BlueprintCallable, Category = "One Click Retarget")
	static FOneClickRetargetManualBones SuggestManualBones(USkeletalMesh* Mesh);

	/**
	 * The engine's retargeter cannot write onto a skeleton whose bones carry a scale in their reference pose, which is
	 * what many glTF imports produce. For such a mesh this returns a temporary copy that has the scale folded into the
	 * bone offsets: it looks and deforms the same and shares the skeleton asset. Any other mesh is returned as it is.
	 */
	UFUNCTION(BlueprintCallable, Category = "One Click Retarget")
	static USkeletalMesh* GetUnscaledMesh(USkeletalMesh* Mesh);

	/** Finds every animation sequence in the project that uses the skeleton of the given mesh. */
	UFUNCTION(BlueprintCallable, Category = "One Click Retarget")
	static TArray<FAssetData> FindAnimationsForMesh(const USkeletalMesh* Mesh);

	/**
	 * The whole pipeline: build the retargeter, export the animations onto the target and verify the result.
	 * @param Animations assets to retarget. When empty, every animation sequence of the source skeleton is used.
	 * @return true when the animations were exported. Check Report.bWithinTolerance for the accuracy verdict.
	 */
	UFUNCTION(BlueprintCallable, Category = "One Click Retarget")
	static bool RetargetAnimations(
		USkeletalMesh* SourceMesh,
		USkeletalMesh* TargetMesh,
		const TArray<FAssetData>& Animations,
		const FOneClickRetargetOptions& Options,
		FOneClickRetargetReport& Report);

	/** Text summary of a report, for printing from Blueprint or Python. */
	UFUNCTION(BlueprintPure, Category = "One Click Retarget")
	static FString ReportToString(const FOneClickRetargetReport& Report, float ToleranceDegrees = 1.0f);
};
