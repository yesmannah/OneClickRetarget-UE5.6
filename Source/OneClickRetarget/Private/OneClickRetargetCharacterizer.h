#pragma once

#include "CoreMinimal.h"

class USkeletalMesh;
struct FRetargetDefinition;
struct FOneClickRetargetManualBones;

namespace OneClickRetarget
{
	/**
	 * Finds pelvis, spine, neck, head, arms, legs and fingers of a humanoid skeleton from the shape of its bone
	 * hierarchy instead of from bone names. Used when the engine does not know the skeleton (it only knows a list of
	 * common naming conventions). The chains get the same names the engine uses, so both kinds can be mapped together.
	 * @return false when the skeleton does not look like a biped; OutWhyNot then says which part was not found.
	 */
	bool BuildDefinitionFromHierarchy(const USkeletalMesh* Mesh, FRetargetDefinition& OutDefinition, FString& OutWhyNot);

	/**
	 * Builds the same kind of definition from bones the user picked. Spine, neck and collar bones are the bones
	 * between the picked ones; fingers are found below the hands by name.
	 * @return false when a required bone is missing or the picked bones do not hang together; OutWhyNot says which.
	 */
	bool BuildDefinitionFromManualBones(const USkeletalMesh* Mesh, const FOneClickRetargetManualBones& Bones, FRetargetDefinition& OutDefinition, FString& OutWhyNot);

	/** Reads the main bones back out of a definition, to pre-fill the manual picks. */
	FOneClickRetargetManualBones GetManualBonesFromDefinition(const FRetargetDefinition& Definition);

	/** Writes every bone with its parent and position to the output log, to see why a skeleton was not understood. */
	void LogHierarchy(const USkeletalMesh* Mesh);
}
