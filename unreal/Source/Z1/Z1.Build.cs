using System.IO;
using UnrealBuildTool;

// One module. Every dependency the folders need is listed here so that nobody has to edit this file.
public class Z1 : ModuleRules
{
	public Z1(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		// each .cpp on its own: two folders may then use the same file-local names
		bUseUnity = false;

		PublicIncludePaths.Add(ModuleDirectory);
		PublicIncludePaths.Add(Path.Combine(ModuleDirectory, "Core", "Rules"));

		PublicDependencyModuleNames.AddRange(new string[] {
			"Core", "CoreUObject", "Engine", "InputCore",
			"Json", "WebSockets", "ProceduralMeshComponent",
			"UMG", "Slate", "SlateCore", "AudioMixer", "ImageWrapper",
			"MeshDescription", "StaticMeshDescription", "RenderCore", "RHI", "HTTP", "AssetRegistry"
		});
	}
}
