# Puts the library beside the Godot project and exports the game to dist\Coldwake. usage: package-windows.ps1 -Godot <path of godot.exe>
param([string]$Godot)
$ErrorActionPreference='Stop'; $root=(Get-Location).Path; $bin="$root\godot\bin"; $out="$root\dist\Coldwake"
New-Item -ItemType Directory -Force $bin,$out | Out-Null
foreach($f in Get-ChildItem "$root\godot\*" -Include *.gd,*.gdshader,*.gdshaderinc){ if([IO.File]::ReadAllText($f.FullName).Contains("`r")){ throw "$($f.Name) has Windows line endings, its shaders would not compile" } }
$dll=Get-ChildItem "$root\gx\build\win64" -Recurse -Filter zhe_godot.dll | Select-Object -First 1; if(!$dll){ throw 'zhe_godot.dll was not built' }
Copy-Item $dll.FullName $bin
foreach($f in 'SDL3.dll','SDL3_image.dll','zlib1.dll'){ $p=Get-ChildItem "$root\gx\build\win64" -Recurse -Filter $f | Select-Object -First 1; if(!$p){ throw "$f is missing" }; Copy-Item $p.FullName $bin }
Copy-Item "$root\gx\build\win64\vcpkg_installed\x64-windows\bin\*" $bin -Include 'av*.dll','sw*.dll'
Copy-Item "$root\runtime\*.dll" $bin
# the export template that Godot looks for itself, not the one on the developer's computer
$p="$root\godot\export_presets.cfg"; (Get-Content $p) -replace '^custom_template/release=.*','custom_template/release=""' | Set-Content $p
function Run([string[]]$a,[string]$name){ $q=Start-Process $Godot -PassThru -NoNewWindow -RedirectStandardOutput "$root\$name.log" -RedirectStandardError "$root\$name.err" -ArgumentList $a; $null=$q.Handle
  if(!$q.WaitForExit(600000)){ $q.Kill(); throw "$name took too long" }; Get-Content "$root\$name.log","$root\$name.err" | Select-Object -Last 25; if($q.ExitCode){ throw "$name ended with $($q.ExitCode)" } }
# Godot crashes the first time it runs on a computer, after it has made its settings; the second time it works.
try { Run '--headless','--path',"`"$root\godot`"",'--import' 'import' } catch { "$_"; Run '--headless','--path',"`"$root\godot`"",'--import' 'import' }
Run '--headless','--path',"`"$root\godot`"",'--export-release','Windows',"`"$out\Coldwake.exe`"" 'export'
if(!(Test-Path "$out\Coldwake.exe")){ throw 'nothing was exported' }
Copy-Item "$bin\*.dll" $out -Force
Copy-Item "$root\gx\LICENSE.md","$root\godot\NOTICE.txt","$root\godot\Coldwake.bar" $out
Compress-Archive -Path $out -DestinationPath "$root\dist\Coldwake-windows.zip" -Force
Get-ChildItem $out | ForEach-Object { "$($_.Name) $([int]($_.Length/1KB)) KB" }
