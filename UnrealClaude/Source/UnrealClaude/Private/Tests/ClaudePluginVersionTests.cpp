// Copyright Silvanei Martins. Todos os direitos reservados.

/**
 * Tests for the plugin update check: finding the GitHub repository in the .uplugin DocsURL,
 * reading the version from a release tag and parsing the "latest release" response. No network.
 */

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "ClaudePluginVersion.h"
#include "Interfaces/IPluginManager.h"

#if WITH_DEV_AUTOMATION_TESTS

BEGIN_DEFINE_SPEC(
	FClaudePluginVersionSpec,
	"UnrealClaude.PluginVersion",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
END_DEFINE_SPEC(FClaudePluginVersionSpec)

void FClaudePluginVersionSpec::Define()
{
	It("finds the GitHub repository in a URL", [this]()
	{
		TestEqual(TEXT("repo"), FClaudePluginVersion::ParseGitHubRepo(TEXT("https://github.com/SilvaneiMartins/MartinsUrealClaude")), FString(TEXT("SilvaneiMartins/MartinsUrealClaude")));
		TestEqual(TEXT("sub page"), FClaudePluginVersion::ParseGitHubRepo(TEXT("https://github.com/Owner/Repo/issues")), FString(TEXT("Owner/Repo")));
		TestEqual(TEXT(".git"), FClaudePluginVersion::ParseGitHubRepo(TEXT("https://github.com/Owner/Repo.git")), FString(TEXT("Owner/Repo")));
		TestTrue(TEXT("user page only"), FClaudePluginVersion::ParseGitHubRepo(TEXT("https://github.com/Owner")).IsEmpty());
		TestTrue(TEXT("not GitHub"), FClaudePluginVersion::ParseGitHubRepo(TEXT("https://example.com/Owner/Repo")).IsEmpty());
		TestTrue(TEXT("empty"), FClaudePluginVersion::ParseGitHubRepo(FString()).IsEmpty());
	});

	It("reads the version from a release tag", [this]()
	{
		TestEqual(TEXT("v prefix"), FClaudePluginVersion::TagToVersion(TEXT("v1.2.0")), FString(TEXT("1.2.0")));
		TestEqual(TEXT("V prefix"), FClaudePluginVersion::TagToVersion(TEXT("V2.0")), FString(TEXT("2.0")));
		TestEqual(TEXT("bare"), FClaudePluginVersion::TagToVersion(TEXT(" 1.0.1 ")), FString(TEXT("1.0.1")));
	});

	It("parses the latest release response", [this]()
	{
		FString Version, Url;
		TestTrue(TEXT("parsed"), FClaudePluginVersion::ParseLatestRelease(
			TEXT("{\"tag_name\":\"v1.1.0\",\"html_url\":\"https://github.com/Owner/Repo/releases/tag/v1.1.0\",\"draft\":false}"), Version, Url));
		TestEqual(TEXT("version"), Version, FString(TEXT("1.1.0")));
		TestEqual(TEXT("url"), Url, FString(TEXT("https://github.com/Owner/Repo/releases/tag/v1.1.0")));

		FString NoVersion, NoUrl;
		TestFalse(TEXT("404 body"), FClaudePluginVersion::ParseLatestRelease(TEXT("{\"message\":\"Not Found\"}"), NoVersion, NoUrl));
		TestFalse(TEXT("not JSON"), FClaudePluginVersion::ParseLatestRelease(TEXT("<html>"), NoVersion, NoUrl));
	});

	It("reads the installed version and repository from the .uplugin", [this]()
	{
		const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("UnrealClaude"));
		if (TestTrue(TEXT("plugin found"), Plugin.IsValid()))
		{
			TestFalse(TEXT("has a version"), Plugin->GetDescriptor().VersionName.IsEmpty());
			TestFalse(TEXT("DocsURL is a GitHub repository"), FClaudePluginVersion::ParseGitHubRepo(Plugin->GetDescriptor().DocsURL).IsEmpty());
		}
	});
}

#endif
