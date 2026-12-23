using System.IO;
using EpicGames.Core;
using UnrealBuildTool;

public class Concrete : ModuleRules
{
	public Concrete(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		// The generator's files each have their own anonymous helpers.
		bUseUnity = false;

		PublicDependencyModuleNames.AddRange(new string[] {
			"Core", "CoreUObject", "Engine", "InputCore", "EnhancedInput"
		});

		string Generator = Path.GetFullPath(Path.Combine(ModuleDirectory, "../../../generator"));
		PrivateIncludePaths.Add(Generator);
		ConditionalAddModuleDirectory(new DirectoryReference(Generator));
	}
}
