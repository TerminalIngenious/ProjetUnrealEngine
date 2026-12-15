using UnrealBuildTool;

public class DernierPlein : ModuleRules
{
	public DernierPlein(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "Slate", "SlateCore", "ChaosVehicles", "PhysicsCore" });
	}
}
