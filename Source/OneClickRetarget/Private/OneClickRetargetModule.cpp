#include "ContentBrowserMenuContexts.h"
#include "Engine/SkeletalMesh.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Docking/TabManager.h"
#include "Misc/CoreDelegates.h"
#include "Modules/ModuleManager.h"
#include "SOneClickRetargetWindow.h"
#include "Styling/AppStyle.h"
#include "ToolMenus.h"
#include "Widgets/Docking/SDockTab.h"

#define LOCTEXT_NAMESPACE "OneClickRetarget"

class FOneClickRetargetModule : public IModuleInterface
{
public:

	static const FName TabName;

	virtual void StartupModule() override
	{
		FGlobalTabmanager::Get()->RegisterNomadTabSpawner(TabName, FOnSpawnTab::CreateRaw(this, &FOneClickRetargetModule::SpawnTab))
			.SetDisplayName(LOCTEXT("TabTitle", "One Click Retarget"))
			.SetTooltipText(LOCTEXT("TabTooltip", "Retarget animations from one skeletal mesh to another in one click."))
			.SetIcon(FSlateIcon(FAppStyle::GetAppStyleSetName(), "ClassIcon.SkeletalMesh"))
			.SetMenuType(ETabSpawnerMenuType::Hidden);

		UToolMenus::RegisterStartupCallback(FSimpleMulticastDelegate::FDelegate::CreateRaw(this, &FOneClickRetargetModule::RegisterMenus));

		// the window owns a preview world: it has to be gone before the engine starts tearing itself down
		FCoreDelegates::OnEnginePreExit.AddRaw(this, &FOneClickRetargetModule::CloseWindow);
	}

	virtual void ShutdownModule() override
	{
		FCoreDelegates::OnEnginePreExit.RemoveAll(this);
		UToolMenus::UnRegisterStartupCallback(this);
		UToolMenus::UnregisterOwner(this);
		if (FSlateApplication::IsInitialized())
		{
			FGlobalTabmanager::Get()->UnregisterNomadTabSpawner(TabName);
		}
	}

private:

	TSharedRef<SDockTab> SpawnTab(const FSpawnTabArgs& Args)
	{
		return SNew(SDockTab)
			.TabRole(ETabRole::NomadTab)
			[
				SNew(SOneClickRetargetWindow)
			];
	}

	void CloseWindow()
	{
		if (FSlateApplication::IsInitialized())
		{
			if (const TSharedPtr<SDockTab> Tab = FGlobalTabmanager::Get()->FindExistingLiveTab(TabName))
			{
				Tab->RequestCloseTab();
			}
		}
	}

	static void OpenWindow(USkeletalMesh* SourceMesh, USkeletalMesh* TargetMesh)
	{
		const TSharedPtr<SDockTab> Tab = FGlobalTabmanager::Get()->TryInvokeTab(TabName);
		if (Tab.IsValid() && (SourceMesh || TargetMesh))
		{
			const TSharedRef<SOneClickRetargetWindow> Window = StaticCastSharedRef<SOneClickRetargetWindow>(Tab->GetContent());
			Window->SetMeshes(SourceMesh, TargetMesh);
		}
	}

	void RegisterMenus()
	{
		FToolMenuOwnerScoped OwnerScoped(this);

		// Tools > One Click Retarget
		if (UToolMenu* ToolsMenu = UToolMenus::Get()->ExtendMenu("LevelEditor.MainMenu.Tools"))
		{
			FToolMenuSection& Section = ToolsMenu->FindOrAddSection("OneClickRetarget", LOCTEXT("ToolsSection", "Animation"));
			Section.AddMenuEntry(
				"OpenOneClickRetarget",
				LOCTEXT("OpenLabel", "One Click Retarget"),
				LOCTEXT("OpenTooltip", "Retarget animations from one skeletal mesh to another in one click."),
				FSlateIcon(FAppStyle::GetAppStyleSetName(), "ClassIcon.SkeletalMesh"),
				FUIAction(FExecuteAction::CreateLambda([]() { OpenWindow(nullptr, nullptr); })));
		}

		// right click on one or two skeletal meshes in the content browser
		if (UToolMenu* MeshMenu = UToolMenus::Get()->ExtendMenu("ContentBrowser.AssetContextMenu.SkeletalMesh"))
		{
			FToolMenuSection& Section = MeshMenu->FindOrAddSection("GetAssetActions");
			Section.AddMenuEntry(
				"OneClickRetargetFromSelection",
				LOCTEXT("ContextLabel", "One Click Retarget..."),
				LOCTEXT("ContextTooltip", "Open One Click Retarget with the selected meshes. With two meshes selected the first becomes the source and the second the target."),
				FSlateIcon(FAppStyle::GetAppStyleSetName(), "ClassIcon.SkeletalMesh"),
				FToolMenuExecuteAction::CreateLambda([](const FToolMenuContext& MenuContext)
				{
					USkeletalMesh* SourceMesh = nullptr;
					USkeletalMesh* TargetMesh = nullptr;
					if (const UContentBrowserAssetContextMenuContext* Context = MenuContext.FindContext<UContentBrowserAssetContextMenuContext>())
					{
						const TArray<USkeletalMesh*> Meshes = Context->LoadSelectedObjects<USkeletalMesh>();
						if (Meshes.Num() > 0)
						{
							SourceMesh = Meshes[0];
						}
						if (Meshes.Num() > 1)
						{
							TargetMesh = Meshes[1];
						}
					}
					OpenWindow(SourceMesh, TargetMesh);
				}));
		}
	}
};

const FName FOneClickRetargetModule::TabName(TEXT("OneClickRetarget"));

IMPLEMENT_MODULE(FOneClickRetargetModule, OneClickRetarget)

#undef LOCTEXT_NAMESPACE
