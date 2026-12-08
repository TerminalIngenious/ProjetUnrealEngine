using UnrealBuildTool;

public class DernierPleinEditorTarget : TargetRules
{
	public DernierPleinEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("DernierPlein");
	}
}
