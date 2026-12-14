# One Click Retarget (UE 5.6)

소스 메쉬와 타겟 메쉬만 넣으면 IK Rig 2개와 IK Retargeter를 자동으로 만들고, 애니메이션을 타겟으로 내보낸 뒤 결과 오차까지 측정해 주는 에디터 플러그인입니다.

## 설치

1. 프로젝트 폴더에 `Plugins` 폴더가 없으면 만들고, 그 안에 플러그인을 넣습니다. 결과가 `내프로젝트/Plugins/OneClickRetarget/OneClickRetarget.uplugin`이면 됩니다. 받는 방법은 둘 중 하나입니다.
   - **ZIP으로 받기**: 이 저장소 페이지에서 **Code → Download ZIP**을 눌러 받은 뒤 `Plugins` 안에 풉니다. 풀린 폴더 이름이 `OneClickRetarget-main`이면 `OneClickRetarget`으로 바꿉니다.
   - **git으로 받기**: `Plugins` 폴더에서 아래를 실행합니다.
     ```
     git clone https://github.com/yesmannah/OneClickRetarget.git
     ```
2. 프로젝트를 엽니다. 저장소에는 UE 5.6 (Windows 64비트)용으로 빌드된 바이너리가 들어 있어 그 환경에서는 빌드 없이 바로 열립니다. 다른 엔진 버전이나 플랫폼에서는 모듈을 빌드하겠냐고 물으며, **예**를 누르면 됩니다. (이때는 C++ 빌드 도구, 즉 Visual Studio 2022가 필요합니다.)
3. 엔진 기본 플러그인인 **IK Rig**는 자동으로 켜집니다.

## 사용법

1. 콘텐츠 브라우저에서 스켈레탈 메쉬 두 개를 선택하고 우클릭 → **One Click Retarget...**
   (먼저 선택된 것이 소스, 두 번째가 타겟으로 들어갑니다. 반대로 들어갔으면 **Swap Source / Target**을 누르세요.)
   또는 상단 메뉴 **Tools → One Click Retarget**으로 창을 열고 메쉬를 직접 지정합니다.
2. 오른쪽 미리보기에 두 캐릭터가 나란히 섭니다(왼쪽이 소스, 오른쪽이 타겟). 소스는 자기 **레퍼런스 포즈** 그대로 서고, 타겟은 자동으로 **소스와 같은 포즈**로 바뀝니다(예: 소스가 T포즈면 A포즈로 만들어진 타겟도 T포즈가 됩니다). IK Rig와 IK Retargeter는 이 시점에 자동으로 만들어지며 따로 준비할 필요가 없습니다.
3. 왼쪽 목록에는 **소스 메쉬의 애니메이션만** 나옵니다. 하나를 클릭하면 소스가 그 애니메이션을 재생하고 타겟이 실시간으로 따라 움직입니다.
4. 저장할 애니메이션을 선택하고(Ctrl, Shift로 여러 개, Ctrl+A로 전체) **Retarget N Animations...** 를 누릅니다.
5. 저장 위치를 묻는 창에서 폴더와 Prefix/Suffix를 정하고 **Export**를 누르면 그 애니메이션만 타겟용으로 저장됩니다.

미리보기 관련:

- `Source Transform`, `Target Transform`: 미리보기에서 두 캐릭터의 위치, 회전, 크기를 조절합니다. 저장되는 애니메이션에는 영향을 주지 않습니다.
- `Stay in Place`: 걸어서 멀리 가는 애니메이션도 제자리에서 보이게 붙잡아 둡니다.
- `Bones`: 뼈대를 선으로 그립니다(소스 주황, 타겟 파랑). 메시가 없는 뼈대뿐인 에셋도 이것으로 볼 수 있습니다.
- 미리보기는 엔진 리타게터의 실시간 결과입니다. 저장할 때는 여기에 프레임별 방향 보정이 추가로 적용되므로 저장본이 미리보기보다 조금 더 정확합니다(차이는 보통 1도 이내).

리타겟하려면 두 캐릭터의 골반, 척추, 팔다리가 어느 본인지 알아야 합니다. 엔진이 본 이름으로 알아보는 스켈레톤(UE 마네킹, Mixamo 등)은 엔진의 인식 결과를 쓰고, 알아보지 못하는 스켈레톤(예: SMPL-X 계열, Character Creator 계열)은 본 계층의 모양으로 직접 찾으므로 따로 준비할 것이 없습니다. 그래도 찾지 못하면 로그에 이유가 나오고 본 목록이 Output Log에 기록됩니다. 손가락은 본 이름에 thumb/index/middle/ring/pinky가 들어 있어야 구분됩니다.

### 자동 인식이 안 되거나 틀릴 때: 본 직접 지정

패널의 **Source Bones** / **Target Bones**를 펼치고 **Pick Bones By Hand**를 켜면 그 캐릭터는 자동 인식 대신 직접 고른 본으로 리타겟합니다. 켜는 순간 자동 인식이 찾은 본이 미리 채워지므로 틀린 것만 드롭다운에서 바꾸면 됩니다. 바꿀 때마다 미리보기가 다시 만들어집니다.

| 항목 | 고를 본 |
| --- | --- |
| Pelvis | 척추와 두 다리가 달린 골반 본 |
| Chest | 목과 두 팔이 달린 마지막 척추 본. 골반과 이 본 사이가 척추가 됨 |
| Head | 머리 본(선택). 가슴과 머리 사이가 목이 됨 |
| Left / Right Upper Arm | 팔의 첫 본(쇄골이 아니라 어깨 관절). 가슴과 이 본 사이가 쇄골이 됨 |
| Left / Right Hand | 손목 본 |
| Left / Right Thigh | 다리의 첫 본 |
| Left / Right Foot | 발목 본. 발가락까지 따라가게 하려면 발가락 본 |

끝 본(손, 발, 가슴, 머리)은 시작 본의 아래쪽 계층에 있어야 하며, 아니면 로그에 어느 본이 문제인지 나옵니다. 손가락은 직접 지정에서도 손 본 아래에서 이름으로 찾습니다. 메시를 바꾸면 그 캐릭터의 지정은 초기화됩니다.

## 옵션

| 옵션 | 기본값 | 설명 |
| --- | --- | --- |
| Output Folder | `/Game/Retargeted` | 결과 애니메이션 저장 폴더 |
| Prefix / Suffix | 없음 / `_RTG` | 결과 이름 앞뒤에 붙는 글자 |
| Overwrite Existing | 켬 | 이전 실행 결과를 덮어씀 |
| Keep Retarget Assets | 켬 | 생성된 IK Rig, Retargeter를 `RetargetSetup` 폴더에 에셋으로 남김 |
| Save Assets | 켬 | 끝나면 디스크에 저장 |
| Include Referenced Assets | 켬 | 몽타주 등이 참조하는 시퀀스도 함께 리타겟 |
| Use T Pose | 끔 | 끄면 소스는 자기 레퍼런스 포즈를 유지하고 타겟이 그 포즈로 맞춰짐. 켜면 두 캐릭터를 모두 T포즈(팔은 옆으로 수평, 다리는 수직)로 만든 뒤 리타겟 |
| Exact Bone Alignment | 켬 | 본 개수가 같은 체인은 본 하나하나를 소스와 같은 방향으로 정렬하고 회전을 1:1로 복사 |
| Match Chain Bone Counts | 켬 | 같은 체인인데 한쪽만 끝에 짧은 본이 더 있으면(다리가 발끝까지 vs 발목까지, 꼬리가 체인 길이의 25% 이하) 긴 쪽을 잘라 본 개수를 맞춤. 맞추지 않으면 엔진이 회전을 길이 비율로 나눠 담아 무릎 아래가 6~13도 어긋남. `Enable IK`를 켜면 건너뜀 |
| Match Bone Directions Per Frame | 켬 | 내보낸 뒤 모든 프레임을 돌며 위 체인의 본을 소스와 정확히 같은 방향으로 미세 보정. 소스 애니메이션에 본 이동·스케일 키가 있으면 회전 복사만으로는 1도 안팎이 어긋나는데 이를 없앰. `Enable IK`를 켜면 건너뜀 |
| Enable IK | 끔 | 손발 위치를 맞추는 IK 패스. 켜면 본 방향 일치도는 조금 떨어짐 |
| Key All Bones | 켬 | 움직이지 않는 본에도 키 기록 |
| Verify | 켬 | 리타겟 후 오차 측정 |
| Samples Per Animation | 12 | 애니메이션당 비교할 포즈 수 |
| Tolerance Degrees | 1.0 | 이 각도를 넘으면 FAIL로 표시 |

## 결과 로그 읽는 법

```
Error on the 9 measured chains (4 bone by bone, 5 at their ends): mean 0.000 deg, max 0.002 deg (tolerance 1.00 deg).
VERDICT: measured chains are within the tolerance, but some target chains are unmapped (see above).
   ok  Spine                    <- Spine                    mean   0.000  max   0.002  (ends)
   ok  RightArm                 <- RightArm                 mean   0.000  max   0.002
   ok  LeftLeg                  <- LeftLeg                  mean   0.000  max   0.000
```

- 표시가 없는 줄: 소스와 타겟의 **본 개수가 같은** 체인입니다. 본 하나하나의 방향을 소스와 비교한 값입니다.
- `(ends)`: 본 개수가 **다르거나 본이 하나뿐인** 체인입니다. 방향을 비교할 짝이 없으므로, 체인의 첫 본과 끝 본이 애니메이션 동안 소스와 **똑같은 만큼 회전하는지**를 잽니다. 가운데 본들은 엔진이 회전을 나눠 담는 부분이라 비교 대상이 없습니다. 타겟 체인이 본 하나면 소스의 첫 본과 비교합니다.
- `ok` / `FAIL`: 허용 오차(Tolerance Degrees) 이내인지 여부이며, 판정(VERDICT)은 측정된 모든 체인으로 내립니다.
- `Chain 'LeftLeg': ... now ends at 'foot_l'`: 한쪽 체인만 발끝까지 가는 경우처럼 끝에 짧은 꼬리만 더 있는 체인은, 긴 쪽을 잘라 본 개수를 맞춥니다(Match Chain Bone Counts). 잘린 본(`ball_l`)은 자기 포즈를 유지합니다.
- `Unmapped`: 소스에 대응하는 체인이 없어서 **움직이지 않는** 타겟 체인입니다.

## 실제 측정 결과 (UE 5.6, 마네킹 애니메이션 12개, 애니메이션당 12포즈)

| 소스 → 타겟 | 본 개수가 같은 체인 | 최대 오차 |
| --- | --- | --- |
| Manny → Quinn, 엔진 기본 정렬만 | 16개 | 32.1도 (손가락) |
| Manny → Quinn, Exact Bone Alignment | 16개 | 0.086도 |
| Manny → Quinn, + Match Bone Directions Per Frame | 16개 | 0.003도 |
| T2M → Manny, Exact Bone Alignment만 | 2개 (양팔) | 1.128도 (소스 팔뚝 본에 스케일 키) |
| T2M → Manny, + Match Bone Directions Per Frame | 2개 (양팔) | 0.002도 |
| Manny → T2M 스켈레톤 (본 22개), + Match Bone Directions Per Frame | 2개 (양팔) | 0.055도 |
| T2M → Manny, Match Chain Bone Counts 끔 | 정강이(calf → foot) 방향 | 6~13도 |
| T2M → Manny, 모든 옵션 켬 | 4개 (양팔, 양다리) + 끝 본 검사 5개 | 0.002도 |
| Manny → T2M, 모든 옵션 켬 (애니메이션 12개) | 5개 (양팔, 양다리, 목) + 끝 본 검사 4개 | 0.115도 |

T2M 스켈레톤은 척추 본 개수가 마네킹과 달라서(3개 vs 5개) 척추는 `(ends)`로 측정됩니다. 양 끝 본은 소스와 똑같이 회전하지만 가운데 본은 짝이 없습니다.

## "오차 없이 똑같이"의 한계

- **본 개수가 같은 체인**(대부분의 팔, 다리, 손가락)은 본 방향이 0.1도 이내로 일치합니다. 위 측정값이 그 근거입니다.
- **본 개수가 다른 체인**(척추 3개 vs 5개)은 회전을 나눠 담아야 해서 가운데 본은 본 단위로 같아질 수 없습니다. 체인의 첫 본과 끝 본은 소스와 똑같이 회전하므로 가슴, 머리의 방향은 일치하지만, 척추가 휘는 모양은 몇 도 다를 수 있습니다. (끝에 짧은 꼬리만 더 있는 다리 같은 체인은 본 개수를 맞춰 정확히 일치시킵니다.)
- 소스의 목 본이 2개이고 타겟이 1개인 경우처럼 **타겟 체인이 본 하나이고 소스가 여러 개**면 엔진은 소스 본들의 회전을 섞어서 그 본 하나에 담는데, 그대로 두면 목이 최대 23도 어긋납니다(Manny → T2M 측정). 그래서 그 본에 바로 이어지는 체인(머리)이 양쪽에 모두 있으면, "목 시작 → 머리 시작" 구간의 방향을 소스와 똑같이 맞춥니다. 수정 후 같은 측정에서 목 0.074도, 머리 0.115도입니다. 이어지는 체인이 없으면 이 보정은 적용되지 않고 첫 본의 회전량만 비교합니다.
- 캐릭터 **비율이 다르면** 방향이 같아도 손끝, 발끝의 절대 위치는 달라집니다. 팔이 짧은 캐릭터는 같은 포즈에서 손이 덜 뻗습니다. 손발 위치가 더 중요하면 `Enable IK`를 켜세요.
- 골반 높이와 이동 거리는 타겟의 다리 길이에 맞춰 스케일됩니다. (발이 미끄러지지 않게 하기 위한 의도된 동작입니다.)
- 소스에 없는 부위(예: 손가락 본이 없는 소스 → 손가락이 있는 타겟)는 움직일 정보가 없으므로 `Unmapped`로 남습니다.
- 엔진이 구조를 인식하지 못하는 스켈레톤(특이한 본 이름, 비인간형)은 자동 설정이 실패할 수 있습니다. 이 경우 `RetargetSetup` 폴더의 IK Rig를 열어 체인을 손으로 보완하면 됩니다.
- 에디터 UI가 필요합니다. 커맨드렛(헤드리스)에서는 실행되지 않습니다.

## Python / Blueprint에서 쓰기

```python
import unreal

src = unreal.load_asset('/Game/Characters/Mannequins/Meshes/SKM_Manny')
tgt = unreal.load_asset('/Game/MyCharacter/SK_MyCharacter')

options = unreal.OneClickRetargetOptions()
report = unreal.OneClickRetargetLibrary.retarget_animations(src, tgt, [], options)
print(unreal.OneClickRetargetLibrary.report_to_string(report, options.tolerance_degrees))
```

## 내부 동작

1. 두 메쉬 각각에 대해 IK Rig를 만들고 엔진의 자동 캐릭터라이저로 골반과 체인을 생성합니다.
2. IK Retargeter를 만들고 기본 Op 스택(골반, FK 체인, IK, 루트 모션, 커브)을 올립니다.
3. 체인을 **이름 정확 일치**로만 매핑합니다. (퍼지 매칭은 발가락을 손가락에 붙이는 사고를 냅니다.)
4. 타겟의 리타겟 포즈를 소스에 맞춰 자동 정렬합니다. A포즈와 T포즈 차이가 여기서 사라집니다.
   본 개수가 같은 체인은 이어서 본 단위로 정밀 정렬하고 회전 복사 방식을 One to One으로 바꿉니다.
5. 엔진의 배치 리타겟으로 애니메이션을 복제, 변환합니다.
6. 소스와 결과 애니메이션을 같은 시간에 샘플링해 본 방향 차이를 측정합니다.

## 라이선스

MIT 라이선스입니다. 자유롭게 쓰고 고치고 배포할 수 있으며, 자세한 내용은 [LICENSE](LICENSE)를 보세요.

