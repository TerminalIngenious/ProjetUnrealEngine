using UnrealBuildTool;

public class DernierPleinTarget : TargetRules
{
	public DernierPleinTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("DernierPlein");
	}
}
