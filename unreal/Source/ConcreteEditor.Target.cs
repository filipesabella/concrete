using UnrealBuildTool;

public class ConcreteEditorTarget : TargetRules
{
	public ConcreteEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.V8;
		IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_9;
		ExtraModuleNames.Add("Concrete");
	}
}
