// Copyright Silvanei Martins. Todos os direitos reservados.

#include "ClaudeLanguage.h"
#include "UnrealClaudeSettings.h"
#include "Internationalization/ILocalizedTextSource.h"
#include "Internationalization/TextLocalizationManager.h"
#include "Internationalization/TextLocalizationResource.h"
#include <atomic>

namespace
{
	/** Read by the engine's localization worker thread */
	std::atomic<EClaudePanelLanguage> CurrentLanguage{ EClaudePanelLanguage::Portuguese };

	/** Both languages are written explicitly, so switching back to Portuguese also replaces the English texts */
	void AddTexts(FTextLocalizationResource& Resource)
	{
		const FTextKey Namespace(TEXT("UnrealClaude"));
		const bool bEnglish = CurrentLanguage == EClaudePanelLanguage::English;
		for (const FClaudeTextEntry& Entry : FClaudeLanguage::GetTexts())
		{
			Resource.AddEntry(Namespace, FTextKey(Entry.Key), FString(Entry.Portuguese),
				FString(bEnglish ? Entry.English : Entry.Portuguese), 0);
		}
	}

	/** Keeps the plugin's texts in the chosen language when the engine reloads its translations (e.g. editor language changed) */
	class FClaudeTextSource : public ILocalizedTextSource
	{
	public:
		virtual bool GetNativeCultureName(const ELocalizedTextSourceCategory InCategory, FString& OutNativeCultureName) override
		{
			return false;
		}

		virtual void GetLocalizedCultureNames(const ELocalizationLoadFlags InLoadFlags, TSet<FString>& OutLocalizedCultureNames) override
		{
			// Not tied to the editor's cultures
		}

		virtual void LoadLocalizedResources(const ELocalizationLoadFlags InLoadFlags, TArrayView<const FString> InPrioritizedCultures,
			FTextLocalizationResource& InOutNativeResource, FTextLocalizationResource& InOutLocalizedResource) override
		{
			AddTexts(InOutLocalizedResource);
		}
	};
}

void FClaudeLanguage::Startup()
{
	// The engine has no way to unregister a source, so it is added once per editor session
	static bool bRegistered = false;
	if (!bRegistered)
	{
		bRegistered = true;
		FTextLocalizationManager::Get().RegisterTextSource(MakeShared<FClaudeTextSource>(), false);
	}
	Apply(GetDefault<UUnrealClaudeUserSettings>()->PanelLanguage);
}

EClaudePanelLanguage FClaudeLanguage::Get()
{
	return CurrentLanguage;
}

void FClaudeLanguage::Apply(EClaudePanelLanguage Language)
{
	CurrentLanguage = Language;

	FTextLocalizationResource Resource;
	AddTexts(Resource);
	FTextLocalizationManager::Get().UpdateFromLocalizationResource(Resource);

	OnChanged().Broadcast();
}

void FClaudeLanguage::Choose(EClaudePanelLanguage Language)
{
	UUnrealClaudeUserSettings* Settings = GetMutableDefault<UUnrealClaudeUserSettings>();
	Settings->PanelLanguage = Language;
	Settings->SaveConfig();
	Apply(Language);
}

FSimpleMulticastDelegate& FClaudeLanguage::OnChanged()
{
	static FSimpleMulticastDelegate Delegate;
	return Delegate;
}
