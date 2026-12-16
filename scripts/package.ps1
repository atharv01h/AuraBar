$ErrorActionPreference='Stop'
Set-Location "$PSScriptRoot\.."
$compiler=@("$env:LOCALAPPDATA\Programs\Inno Setup 6\ISCC.exe","${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe") | Where-Object {Test-Path -LiteralPath $_} | Select-Object -First 1
if(!$compiler){throw 'Inno Setup 6 not found'}
$files=@('README.md','LICENSE','SECURITY.md','KNOWN_LIMITATIONS.md','CHANGELOG.md','PERFORMANCE.md','ARCHITECTURE.md')
$excludeDocs=@('AUDIT.md','IMPLEMENTATION_PLAN.md','PREMIUM.md','PRODUCTIVITY.md','PROJECT.md','UPGRADE.md')
$null=New-Item -ItemType Directory -Force -Path dist
$stage=Join-Path $PWD ('build\release-'+[guid]::NewGuid().ToString('N'))
$srcStage=Join-Path $PWD ('build\srcstage-'+[guid]::NewGuid().ToString('N'))
$null=New-Item -ItemType Directory -Path $stage,$srcStage,"$stage\docs"
Copy-Item -Path ($files+@('build\AuraBar.exe')) -Destination $stage -Force
Get-ChildItem docs | Where-Object { $_.Name -notin $excludeDocs } | Copy-Item -Destination "$stage\docs" -Recurse
& $compiler /Qp "/DStage=$stage" installer\AuraBar.iss
if($LASTEXITCODE){throw 'Installer compilation failed'}
New-Item -ItemType File -Path "$stage\portable.flag" | Out-Null
Compress-Archive -Path "$stage\*" -DestinationPath dist\AuraBar-Portable-x64.zip -Force
Copy-Item -Path ($files+@('src','resources','tests','benchmarks','CMakeLists.txt','installer','.clang-format','.gitignore')) -Destination $srcStage -Recurse
$null=New-Item -ItemType Directory -Path "$srcStage\docs","$srcStage\scripts"
Get-ChildItem docs | Where-Object { $_.Name -notin $excludeDocs } | Copy-Item -Destination "$srcStage\docs" -Recurse
Get-ChildItem scripts | Where-Object { $_.Name -ne 'record.ps1' } | Copy-Item -Destination "$srcStage\scripts" -Recurse
Compress-Archive -Path "$srcStage\*" -DestinationPath dist\AuraBar-Source.zip -Force
Remove-Item -Recurse -Force -ErrorAction SilentlyContinue $stage,$srcStage
Copy-Item build\AuraBar.exe dist\AuraBar.exe -Force
Get-ChildItem dist\AuraBar.exe,dist\AuraBar-Portable-x64.zip,dist\AuraBar-Source.zip,dist\AuraBar-Setup-x64.exe | ForEach-Object {
 $hash=Get-FileHash -Algorithm SHA256 -LiteralPath $_.FullName
 "$($hash.Hash.ToLowerInvariant())  $($_.Name)"
} | Set-Content dist\SHA256SUMS.txt -Encoding ascii
Copy-Item docs\RELEASE_NOTES.md -Destination dist\RELEASE_NOTES.md -Force
Get-Content dist\SHA256SUMS.txt
