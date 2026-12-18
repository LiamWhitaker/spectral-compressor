<#
.SYNOPSIS
    Build the plugin and copy the VST3 into your plugin folder.

.EXAMPLE
    .\scripts\deploy.ps1              # build UI + plugin (UI embedded), then copy
    .\scripts\deploy.ps1 -Dev         # plugin loads the Vite dev server for hot reload
    .\scripts\deploy.ps1 -Debug       # debug build, for stepping through C++ in Visual Studio
    .\scripts\deploy.ps1 -NoBuild     # just copy the last build of the chosen config

    Dev workflow: run `npm run dev` in ui/, deploy once with -Dev, then edit the UI and it
    updates live in the plugin. Run without -Dev to put back a self-contained build.
    Debugging: see the notes at the end of this file.

    Where it copies to: -Dest if given, else the WEBGAIN_DEPLOY_DIR environment variable,
    else the standard VST3 folder (C:\Program Files\Common Files\VST3, which needs an
    elevated shell). To set your own folder once:
        [Environment]::SetEnvironmentVariable("WEBGAIN_DEPLOY_DIR", "D:\My\VSTs", "User")
#>
param(
    [switch]$NoBuild,
    [switch]$Dev,
    [switch]$Debug,
    [string]$Dest = $(if ($env:WEBGAIN_DEPLOY_DIR) { $env:WEBGAIN_DEPLOY_DIR } else { Join-Path $env:CommonProgramFiles "VST3" })
)

$ErrorActionPreference = "Stop"
$root    = Split-Path -Parent $PSScriptRoot
$name    = "Web Gain.vst3"
$config  = if ($Debug) { "Debug" } else { "Release" }
# JUCE builds a .vst3 *bundle folder*; the plugin itself is the single file inside it.
# Windows hosts load that single file fine, so that's what we deploy.
$built   = Join-Path $root "out\build\vs2022\WebGain_artefacts\$config\VST3\$name\Contents\x86_64-win\$name"

# --- Build ---------------------------------------------------------------
if (-not $NoBuild) {
    # Pick up CMake even if this shell started before it was installed.
    $env:Path = [Environment]::GetEnvironmentVariable("Path", "Machine") + ";" +
                [Environment]::GetEnvironmentVariable("Path", "User")
    if (-not (Get-Command cmake -ErrorAction SilentlyContinue)) {
        $env:Path += ";C:\Program Files\CMake\bin"
    }

    Push-Location $root
    try {
        # Configure first: it copies JUCE's JS bridge into ui/juce/, which the UI build imports.
        # Always pass the dev flag explicitly so a previous -Dev doesn't stick around.
        $devFlag = if ($Dev) { "ON" } else { "OFF" }
        Write-Host "Configuring (dev server: $devFlag)..." -ForegroundColor Cyan
        cmake --preset vs2022 "-DWEBGAIN_DEV_SERVER=$devFlag" | Out-Null
        if ($LASTEXITCODE -ne 0) { throw "CMake configure failed (exit code $LASTEXITCODE)" }

        # Build the UI before the plugin so the plugin embeds the latest version.
        # (Dev builds load the UI from the dev server, but still embed a build as a fallback.)
        Write-Host "Building UI..." -ForegroundColor Cyan
        Push-Location ui
        try {
            if (-not (Test-Path node_modules)) { npm install; if ($LASTEXITCODE -ne 0) { throw "npm install failed" } }
            npm run build
            if ($LASTEXITCODE -ne 0) { throw "UI build failed (exit code $LASTEXITCODE)" }
        }
        finally { Pop-Location }

        Write-Host "Building plugin ($config)..." -ForegroundColor Cyan
        cmake --build --preset ($config.ToLower()) --parallel
        if ($LASTEXITCODE -ne 0) { throw "Build failed (exit code $LASTEXITCODE)" }
    }
    finally { Pop-Location }
}

if (-not (Test-Path $built)) { throw "Nothing to deploy: $built not found. Run without -NoBuild." }

# --- Copy ----------------------------------------------------------------
if (-not (Test-Path $Dest)) { New-Item -ItemType Directory -Path $Dest | Out-Null }
$target = Join-Path $Dest $name

if (Test-Path $target -PathType Container) {
    throw "$target is a folder (a full VST3 bundle). This script deploys the single-file form; remove or rename that folder first."
}

Write-Host "Copying to $target" -ForegroundColor Cyan
try {
    Copy-Item -LiteralPath $built -Destination $target -Force
}
catch {
    throw "Copy failed: $($_.Exception.Message)`nIf the plugin is loaded, close Ableton (or remove the plugin from the project) - Windows locks loaded .vst3 files."
}

Write-Host "Done. Restart Ableton or rescan plugins to pick up the new build." -ForegroundColor Green
if ($Dev) {
    Write-Host "DEV build: the plugin UI is blank unless the dev server is running (cd ui; npm run dev)." -ForegroundColor Yellow
}
if ($Debug) {
    Write-Host "DEBUG build: slower than Release. To debug, see the notes at the end of scripts\deploy.ps1." -ForegroundColor Yellow
}

<#
DEBUGGING THE PLUGIN IN VISUAL STUDIO

Easiest - the standalone app (no DAW needed):
  1. File > Open > Folder... > this project folder. Visual Studio reads CMakePresets.json.
  2. Pick the "Visual Studio 2022 (x64)" preset and the Debug configuration.
  3. Set the startup item to "WebGain_Standalone" and press F5. Breakpoints in
     Source\PluginProcessor.cpp and Source\PluginEditor.cpp work as normal.

Inside Ableton:
  1. .\scripts\deploy.ps1 -Debug   (Ableton must not have the plugin loaded)
  2. Open the plugin in a Live set.
  3. In Visual Studio: Debug > Attach to Process > "Live.exe" (or "Ableton Live ...").
     Use "Native code" debugging. Symbols are found automatically: the build records where its
     .pdb file is, so this works even though the .vst3 was copied elsewhere.
  4. Set breakpoints, e.g. in processBlock. Note this runs on the audio thread, so pausing there
     will make Live's audio stop (expected). Stop debugging before closing Live.
#>

