param([string]$PreviousInstaller='')
$ErrorActionPreference='Stop'
Set-Location "$PSScriptRoot\.."
$reg='HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\AuraBar.AtharvHatwar.Desktop_is1'
$startup=Join-Path ([Environment]::GetFolderPath('Startup')) 'AuraBar - Atharv Hatwar.lnk'
if((Test-Path $reg) -or (Test-Path $startup) -or (Test-Path "$env:LOCALAPPDATA\AuraBar\restore.pending") -or (Get-Process AuraBar -ErrorAction SilentlyContinue)){throw 'Existing AuraBar state. Run installer tests on a clean user profile.'}
$dir=Join-Path $PWD ('build\smoke-'+[guid]::NewGuid().ToString('N'))
$portable=$dir+'-portable'
function Invoke-CheckedProcess([string]$File,[string]$Arguments){
 $p=Start-Process -FilePath $File -ArgumentList $Arguments -WindowStyle Hidden -PassThru
 if(!$p.WaitForExit(70000)){throw "Timed out waiting for $File"}
 if($p.ExitCode -ne 0){throw "Process failed $File with $($p.ExitCode)"}
}
Expand-Archive -LiteralPath dist\AuraBar-Portable-x64.zip -DestinationPath $portable
if(!(Test-Path "$portable\portable.flag")){throw 'Portable flag missing'}
$hash=(Get-FileHash build\AuraBar.exe).Hash
if((Get-FileHash "$portable\AuraBar.exe").Hash -ne $hash){throw 'Portable hash mismatch'}
Invoke-CheckedProcess "$portable\AuraBar.exe" '--benchmark-lite'
'Portable smoke passed'
$opts='/VERYSILENT /SUPPRESSMSGBOXES /NORESTART /SP- /TASKS="" /DIR="'+$dir+'"'
try{
 if($PreviousInstaller){
  Invoke-CheckedProcess $PreviousInstaller $opts
  if(!(Test-Path $reg) -or ((Get-Item "$dir\AuraBar.exe").VersionInfo.FileVersion -notin '0.1.0','2.0.0','2.1.0','2.2.0')){throw 'Unexpected baseline'}
  'Previous version installed'
 }
 foreach($step in 'Install','Reinstall'){
  Invoke-CheckedProcess '.\dist\AuraBar-Setup-x64.exe' $opts
  if(!(Test-Path $reg) -or (Get-FileHash "$dir\AuraBar.exe").Hash -ne $hash){throw 'Installation mismatch'}
  if((Get-Item "$dir\AuraBar.exe").VersionInfo.FileVersion -ne '3.0.0'){throw 'Unexpected installed version'}
  "$step passed"
 }
}finally{
 if((Test-Path "$dir\unins000.exe") -and ((Get-ItemProperty -LiteralPath $reg).InstallLocation.TrimEnd('\') -eq $dir)){
  Invoke-CheckedProcess "$dir\unins000.exe" '/VERYSILENT /SUPPRESSMSGBOXES /NORESTART'
 }
}
if((Test-Path "$dir\AuraBar.exe") -or (Test-Path $reg) -or (Test-Path $startup)){throw 'Uninstall left state'}
'Uninstall passed'
