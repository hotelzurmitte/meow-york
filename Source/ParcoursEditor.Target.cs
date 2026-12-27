using UnrealBuildTool;

public class ParcoursEditorTarget : TargetRules
{
	public ParcoursEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("Parcours");
	}
}
