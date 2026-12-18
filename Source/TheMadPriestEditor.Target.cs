using UnrealBuildTool;

public class TheMadPriestEditorTarget : TargetRules
{
    public TheMadPriestEditorTarget(TargetInfo Target) : base(Target)
    {
        Type = TargetType.Editor;
        DefaultBuildSettings = BuildSettingsVersion.V7;
        IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_8;
        ExtraModuleNames.Add("TheMadPriest");
    }
}
