# One Click Retarget (UE 5.6)

An editor plugin that retargets animations between two characters without any manual setup. Pick a source mesh and a target mesh: the plugin builds both IK Rigs and the IK Retargeter for you, exports the animations onto the target, and measures how closely the result follows the source.

![The One Click Retarget window: the source character on the left plays an animation and the target on the right follows it live](Docs/preview.gif)

## Installation

1. Create a `Plugins` folder in your project folder if there is none, and put the plugin inside it. You should end up with `MyProject/Plugins/OneClickRetarget/OneClickRetarget.uplugin`. There are three ways to get it:
   - **Download the release** (easiest): get `OneClickRetarget.zip` from the [Releases](https://github.com/yesmannah/OneClickRetarget-UE5.6/releases) page and extract it into `Plugins`.
   - **Download as ZIP**: on this repository page click **Code → Download ZIP** and extract it into `Plugins`. If the extracted folder is called `OneClickRetarget-main`, rename it to `OneClickRetarget`.
   - **Clone with git**: run this inside the `Plugins` folder.
     ```
     git clone https://github.com/yesmannah/OneClickRetarget-UE5.6.git OneClickRetarget
     ```
2. Open the project. The repository contains a binary built for UE 5.6 (Windows 64-bit), so on that setup the project opens without building anything. On another engine version or platform the editor asks whether to build the module; answer **Yes**. (That needs the C++ build tools, i.e. Visual Studio 2022.)
3. The engine's own **IK Rig** plugin is enabled automatically.

## Usage

1. In the Content Browser select two skeletal meshes, right-click → **One Click Retarget...**
   (The first one selected becomes the source, the second the target. If they ended up the wrong way round, press **Swap Source / Target**.)
   Or open the window from the menu **Tools → One Click Retarget** and assign the meshes there.
2. The preview on the right shows both characters side by side (source on the left, target on the right). The source stands in its own **reference pose**, and the target is automatically put into **the same pose as the source** (for example, if the source is in a T-pose, a target modelled in an A-pose becomes a T-pose too). The IK Rigs and the IK Retargeter are created at this point; there is nothing to prepare.
3. The list on the left shows **only the animations of the source mesh**. Click one and the source plays it while the target follows live.
4. Select the animations to save (Ctrl or Shift for several, Ctrl+A for all) and press **Retarget N Animations...**
5. In the dialog that asks where to save, choose the folder and the Prefix/Suffix and press **Export**. Only those animations are saved for the target.

About the preview:

- `Source Transform`, `Target Transform`: move, rotate or scale the two characters in the preview. This does not affect the saved animations.
- `Stay in Place`: keeps animations that walk away in view by holding the character in its spot.
- `Bones`: draws the skeletons as lines (source orange, target blue). Assets that are a skeleton without a visible mesh can be seen this way.
- The preview is the live result of the engine's retargeter. When saving, a per-frame direction correction is applied on top, so the saved animation is slightly more accurate than the preview (the difference is usually under 1 degree).

To retarget, the plugin has to know which bones are the pelvis, spine, arms and legs of both characters. For skeletons the engine recognises by bone names (UE mannequins, Mixamo and others) it uses the engine's result. For skeletons the engine does not recognise (for example SMPL-X or Character Creator rigs) it finds the parts from the shape of the bone hierarchy, so there is nothing to prepare. If that fails too, the log says why and the bone list is written to the Output Log. Fingers are told apart only when the bone names contain thumb/index/middle/ring/pinky.

### When detection fails or is wrong: picking bones by hand

Expand **Source Bones** / **Target Bones** in the panel and turn on **Pick Bones By Hand**. That character is then retargeted with the bones you choose instead of the detected ones. Turning it on fills in whatever the detection found, so you only change the wrong ones in the drop-downs. The preview is rebuilt on every change.

| Field | Bone to choose |
| --- | --- |
| Pelvis | The hip bone the spine and both legs hang off |
| Chest | The last spine bone, the one the neck and both arms are attached to. Bones between the pelvis and this bone become the spine |
| Head | The head bone (optional). Bones between the chest and the head become the neck |
| Left / Right Upper Arm | The first bone of the arm (the shoulder joint, not the collar bone). Bones between the chest and this bone become the clavicle |
| Left / Right Hand | The wrist bone |
| Left / Right Thigh | The first bone of the leg |
| Left / Right Foot | The ankle bone, or the toe bone if the toes should follow too |

An end bone (hand, foot, chest, head) has to be below its start bone in the hierarchy; otherwise the log names the bone that is the problem. Fingers are still found by name below the hand bone. Changing a mesh resets the picks for that character.

## Options

| Option | Default | Description |
| --- | --- | --- |
| Output Folder | `/Game/Retargeted` | Folder the resulting animations are saved to |
| Prefix / Suffix | none / `_RTG` | Text added in front of and behind the resulting names |
| Overwrite Existing | on | Replace the results of an earlier run |
| Keep Retarget Assets | on | Keep the generated IK Rigs and Retargeter as assets in the `RetargetSetup` folder |
| Save Assets | on | Save to disk when finished |
| Include Referenced Assets | on | Also retarget sequences referenced by montages and the like |
| Use T Pose | off | Off: the source keeps its reference pose and the target is matched to it. On: both characters are put into a T-pose (arms straight out, legs straight down) before retargeting |
| Exact Bone Alignment | on | For chains with the same number of bones, align every bone to its source bone and copy rotations one to one |
| Match Chain Bone Counts | on | When the same chain has a short extra bone at its end on one side only (a leg that goes to the toes vs. to the ankle, tail at most 25% of the chain length), cut the longer chain so the bone counts match. Without this the engine spreads rotation by length and the lower leg ends up 6–13 degrees off. Skipped when `Enable IK` is on |
| Match Bone Directions Per Frame | on | After exporting, go through every frame and nudge the bones of those chains until they point exactly like the source. When the source animation has translation or scale keys on bones, copying rotations alone leaves about 1 degree of error; this removes it. Skipped when `Enable IK` is on |
| Enable IK | off | IK pass that matches hand and foot positions. Bone directions match slightly less well when on |
| Key All Bones | on | Write keys for bones that do not move too |
| Verify | on | Measure the error after retargeting |
| Samples Per Animation | 12 | Number of poses compared per animation |
| Tolerance Degrees | 1.0 | Anything above this angle is marked FAIL |

## Reading the result log

```
Error on the 9 measured chains (4 bone by bone, 5 at their ends): mean 0.000 deg, max 0.002 deg (tolerance 1.00 deg).
VERDICT: measured chains are within the tolerance, but some target chains are unmapped (see above).
   ok  Spine                    <- Spine                    mean   0.000  max   0.002  (ends)
   ok  RightArm                 <- RightArm                 mean   0.000  max   0.002
   ok  LeftLeg                  <- LeftLeg                  mean   0.000  max   0.000
```

- Lines without a marker: chains with **the same number of bones** on source and target. The direction of every single bone was compared with the source.
- `(ends)`: chains with **a different number of bones, or a single bone**. There is no partner to compare directions with, so the first and the last bone of the chain are checked to **rotate exactly as far** as on the source over the animation. The bones in between are where the engine spreads the rotation, and they have nothing to be compared with. If the target chain is a single bone, it is compared with the first source bone.
- `ok` / `FAIL`: whether the chain is within the tolerance (Tolerance Degrees). The VERDICT is made from all measured chains.
- `Chain 'LeftLeg': ... now ends at 'foot_l'`: a chain that only has a short tail more on one side (one leg chain going down to the toes) is cut on the longer side so the bone counts match (Match Chain Bone Counts). The bone that was cut off (`ball_l`) keeps its own pose.
- `Unmapped`: target chains that **do not move** because the source has no matching chain.

## Measured results (UE 5.6, 12 mannequin animations, 12 poses per animation)

| Source → Target | Chains with equal bone counts | Largest error |
| --- | --- | --- |
| Manny → Quinn, engine default alignment only | 16 | 32.1 deg (fingers) |
| Manny → Quinn, Exact Bone Alignment | 16 | 0.086 deg |
| Manny → Quinn, + Match Bone Directions Per Frame | 16 | 0.003 deg |
| T2M → Manny, Exact Bone Alignment only | 2 (both arms) | 1.128 deg (scale keys on the source forearm bones) |
| T2M → Manny, + Match Bone Directions Per Frame | 2 (both arms) | 0.002 deg |
| Manny → T2M skeleton (22 bones), + Match Bone Directions Per Frame | 2 (both arms) | 0.055 deg |
| T2M → Manny, Match Chain Bone Counts off | shin (calf → foot) direction | 6–13 deg |
| T2M → Manny, all options on | 4 (both arms, both legs) + 5 end-bone checks | 0.002 deg |
| Manny → T2M, all options on (12 animations) | 5 (both arms, both legs, neck) + 4 end-bone checks | 0.115 deg |

The T2M skeleton has a different number of spine bones than the mannequin (3 vs. 5), so its spine is measured as `(ends)`. The bones at both ends rotate exactly like the source, but the ones in between have no partner.

## Tested with free characters from other sources

Besides the mannequins, the plugin was run on characters that anyone can download for free: three.js examples (Xbot, Soldier, Michelle, a Ready Player Me avatar, two Mixamo FBX files), Khronos glTF samples (CesiumMan, RiggedFigure), the pixiv VRM 1.0 sample and Babylon.js HVGirl. Every one of them was retargeted from Manny, to Quinn, and between each other (18 + 72 pairs).

| Pairs | Largest bone direction error | Body facing |
| --- | --- | --- |
| Manny → 10 characters, 8 characters → Quinn | 0.75 deg | same as the source |
| 70 of the 72 pairs between the downloaded characters | 0.24 deg | same as the source |
| Soldier → Xbot, Soldier → Michelle | 2.9 and 3.5 deg (left thumb, a chain with different bone counts) | same as the source |

What these characters needed, and what the plugin now does by itself:

- **Bones with a scale in the reference pose** (usual after a glTF import of Mixamo characters: the root carries a scale of 0.01). The engine's retargeter collapses such a target. The plugin retargets onto a temporary copy of the mesh with the scale folded into the bone offsets and then writes the result back for the real skeleton. The log says so with `has bones with a scale in its reference pose`.
- **A target that faces backwards or lies along another axis** in its reference pose. Its pelvis is turned in the starting pose so it stands like the source. Without that, every bone direction can match while the body is turned around with the arms crossed over. The report has a line `Body stands and faces like the source: yes/NO`, and `body_facing_error_degrees` in Python.
- **Targets without clavicles, and VRM arms** with helper bones next to the hand, are detected.

Not supported: characters that are not shaped like a biped or that the editor imports as several separate meshes (tested: the Khronos BrainStem robot and Fox, three.js RobotExpressive).

## The limits of "exactly the same"

- **Chains with the same number of bones** (most arms, legs and fingers) match the source bone directions within 0.1 degrees. The measurements above are the basis for that.
- **Chains with different bone counts** (a spine of 3 vs. 5 bones) have to spread the rotation, so the bones in between cannot match bone for bone. The first and the last bone of the chain rotate exactly like the source, so chest and head point the same way, but the curve of the spine can differ by a few degrees. (Chains that only have a short tail more, like a leg, are cut to the same bone count and match exactly.)
- When **the target chain is a single bone and the source chain has several** (a source with 2 neck bones, a target with 1), the engine blends the source rotations into that one bone, which left the neck up to 23 degrees off (measured Manny → T2M). So when the chain that follows that bone (the head) exists on both sides, the direction from "neck start" to "head start" is matched to the source. After that fix the same measurement gives 0.074 degrees for the neck and 0.115 degrees for the head. Without a following chain this correction is not applied and only the rotation of the first bone is compared.
- If the characters have **different proportions**, the absolute positions of hands and feet differ even when the directions match. A character with shorter arms reaches less far in the same pose. Turn on `Enable IK` if hand and foot positions matter more.
- Pelvis height and travel distance are scaled to the leg length of the target. (This is intended, to keep the feet from sliding.)
- Parts the source does not have (a source without finger bones → a target with fingers) have nothing to move them and stay `Unmapped`.
- Skeletons that are not shaped like a biped (quadrupeds, creatures), or that carry large extra bone branches such as wings or tails, can fail the automatic setup or be detected wrongly. Check the preview before exporting, and pick the bones by hand if needed (see above).
- The editor UI is required. It does not run in a commandlet (headless).

## Using it from Python / Blueprint

```python
import unreal

src = unreal.load_asset('/Game/Characters/Mannequins/Meshes/SKM_Manny')
tgt = unreal.load_asset('/Game/MyCharacter/SK_MyCharacter')

options = unreal.OneClickRetargetOptions()
report = unreal.OneClickRetargetLibrary.retarget_animations(src, tgt, [], options)
print(unreal.OneClickRetargetLibrary.report_to_string(report, options.tolerance_degrees))
```

## How it works

1. An IK Rig is created for each mesh. The pelvis and the chains come from the engine's auto characterizer, from the shape of the bone hierarchy when the engine does not know the skeleton, or from the bones picked by hand.
2. An IK Retargeter is created with the default op stack (pelvis, FK chains, IK, root motion, curves).
3. Chains are mapped by **exact name only**. (Fuzzy matching causes accidents such as toes being attached to fingers.)
4. The target's retarget pose is aligned to the source automatically. This is where the difference between an A-pose and a T-pose disappears.
   Chains with equal bone counts are then aligned bone by bone, and their rotation mode is switched to One to One.
5. The engine's batch retarget duplicates and converts the animations.
6. The source animation and the result are sampled at the same times and the difference in bone directions is measured.

## License

MIT License. Free to use, modify and distribute; see [LICENSE](LICENSE) for details.
