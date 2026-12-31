--[[
================================================================================
  !!  DO NOT RUN PREMAKE ON THIS REPOSITORY  !!
  This file is a DECOY / historical artifact, not the build definition.
================================================================================

  The real project is HAND-MAINTAINED at:  build/skygfx.vcxproj
  (plus build/skygfx.sln, build/skygfx.vcxproj.filters, build/skygfx.vcxproj.user)

  Running `premake5.cmd` (which invokes `premake5 vs2015`) or `premake5.exe`
  will OVERWRITE that hand-tuned project with a generated one that is wrong
  in every way that matters:

    - PlatformToolset:  generates VS2015/v140  ->  real project is v143 (VS2022)
    - WindowsTargetPlatformVersion: real project pins 10.0.19041.0
    - OutDir:           real project outputs straight to
                        E:\games\gtasa_skygfx_plus\ (with a post-build copy
                        to skygfx.asi) -> premake would emit bin/<config>
    - Include dirs:     the real project adds plugin-sdk, normalmap_byDK,
                        GTASource RE headers, third_party/bullet, etc.
    - Shaders:          premake uses `for /r ... /E main` loops, which cannot
                        express the per-file entry points in
                        tools/fast_build.py's multi_entry list
                        (VehiclePBR_Modern.hlsl has 7 entry points).
    - File list:        the real project is the source of truth for compiled
                        and excluded files.

  The actual build path is:   python tools/fast_build.py
  See:                        docs/Build System.md  ("premake5.lua is a decoy")

  On `location`: it is NOT safe to "fix" by moving it.  `location "build"`
  is what puts the generated project on top of the real one, but the
  prebuild/postbuild commands below use paths relative to the project file
  (`../resources/cso`, `../shaders/...`).  Moving the location to a scratch
  dir would silently break those relative paths unless they are all rewritten,
  and it would still leave a second, stale project definition that somebody
  could build by mistake.  Since premake is no longer part of the pipeline,
  the correct fix is to not run it at all (this comment + the docs).
================================================================================
]]

workspace "skygfx"
	configurations { "Release", "Debug" }
	location "build"
   
	defines { "rsc_CompanyName=\"aap\"" }
	defines { "rsc_LegalCopyright=\"\""} 
	defines { "rsc_FileVersion=\"4.2.0.0\"", "rsc_ProductVersion=\"4.2.0.0\"" }
	defines { "rsc_InternalName=\"%{prj.name}\"", "rsc_ProductName=\"%{prj.name}\"", "rsc_OriginalFilename=\"%{prj.name}.dll\"" }
	defines { "rsc_FileDescription=\"https://github.com/aap\"" }
	defines { "rsc_UpdateUrl=\"https://github.com/aap/skygfx\"" }
   
	files { "external/*.*" }
	files { "resources/*.*" }
	files { "shaders/*.*" }
	files { "src/*.*" }
	files { "src/Core/*.*" }
	files { "src/entities/*.*" }
	files { "src/extras/*.*" }
	files { "src/render/*.*" }
	files { "src/rw/*.*" }
files { "E:/SDKs/imgui-master/*.cpp" }
	files { "E:/SDKs/imgui-master/backends/imgui_impl_dx9.cpp" }
	files { "E:/SDKs/imgui-master/backends/imgui_impl_win32.cpp" }

	-- Bullet Physics (vendored)
	files { "third_party/bullet/src/**.*" }

	includedirs { "external/injector/include" }
	includedirs { "external" }
	includedirs { "resources" }
	includedirs { "shaders" }
	includedirs { "src" }
	includedirs { "src/rw" }
	includedirs { "src/entities" }
	includedirs { "src/extras" }
	includedirs { "src/render" }
	includedirs { "src/Core" }
	includedirs { "third_party/bullet/src" }
	includedirs { "E:/SDKs/imgui-master" }
	includedirs { "E:/SDKs/imgui-master/backends" }
	includedirs { "E:/SDKs/plugin-sdk-master/plugin_sa/game_sa" }
	includedirs { "E:/SDKs/plugin-sdk-master/shared" }
	includedirs { "E:/SDKs/Microsoft DirectX SDK (June 2010)/Include" }
	libdirs { "E:/SDKs/Microsoft DirectX SDK (June 2010)/Lib/x86" }
	includedirs { os.getenv("RWSDK36") }
   
	prebuildcommands {
		-- Bundled building PS
		"\"%DXSDK_DIR%\\Utilities\\bin\\x86\\fxc.exe\" /T ps_3_0 /nologo /E main_simple /Fo ../resources/cso/buildingPipePS.cso \"../shaders/buildingPipePS.hlsl\"",
		"\"%DXSDK_DIR%\\Utilities\\bin\\x86\\fxc.exe\" /T vs_3_0 /nologo /E main_vehicle /Fo ../resources/cso/buildingPipeVS.cso \"../shaders/buildingPipeVS.hlsl\"",
		-- Bundled vehicle PS
		"\"%DXSDK_DIR%\\Utilities\\bin\\x86\\fxc.exe\" /T ps_3_0 /nologo /E main_envCar /Fo ../resources/cso/vehiclePipePS.cso \"../shaders/vehiclePipePS.hlsl\"",
		"\"%DXSDK_DIR%\\Utilities\\bin\\x86\\fxc.exe\" /T vs_3_0 /nologo /E main_vehicle /Fo ../resources/cso/vehiclePipeVS.cso \"../shaders/vehiclePipeVS.hlsl\"",
		-- All remaining PS shaders
		"for /r \"../shaders/ps/\" %%f in (*.hlsl) do \"%DXSDK_DIR%\\Utilities\\bin\\x86\\fxc.exe\" /T ps_3_0 /nologo /E main /Fo ../resources/cso/%%~nf.cso %%f",
		-- All remaining VS shaders
		"for /r \"../shaders/vs/\" %%f in (*.hlsl) do \"%DXSDK_DIR%\\Utilities\\bin\\x86\\fxc.exe\" /T vs_3_0 /nologo /E main /Fo ../resources/cso/%%~nf.cso %%f",
	}
      
project "skygfx"
	kind "SharedLib"
	language "C++"
	targetdir "bin/%{cfg.buildcfg}"
	targetextension ".dll"
	characterset ("MBCS")
	systemversion "10.0.26100.0"

	defines { "_CRT_USE_MM_LOADU_SI64=0" }
	defines { "_CRT_NONSTDC_NO_WARNINGS", "_CRT_SECURE_NO_WARNINGS" }
	buildoptions { "/FS", "/Zc:threadSafeInit-" }

	links { "d3dx9" }

filter "configurations:Debug"
		defines { "DEBUG" }
		symbols "On"
		flags { "StaticRuntime" }
		links { "DxErr" }
		debugdir "E:/games/gtasa_skygfx_plus"
		debugcommand "E:/games/gtasa_skygfx_plus/gta_sa.exe"
		postbuildcommands "copy /y \"$(TargetPath)\" \"E:\\games\\gtasa_skygfx_plus\\skygfx.asi\""

	filter "configurations:Release"
		defines { "NDEBUG" }
		optimize "On"
		flags { "StaticRuntime" }
		debugdir "E:/games/gtasa_skygfx_plus"
		debugcommand "E:/games/gtasa_skygfx_plus/gta_sa.exe"
		postbuildcommands "copy /y \"$(TargetPath)\" \"E:\\games\\gtasa_skygfx_plus\\skygfx.asi\""
