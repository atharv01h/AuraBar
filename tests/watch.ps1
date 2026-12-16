param([Parameter(Mandatory)][string]$Binary)
# Never use a user's data directory. Both cases run in a new portable folder with no recovery marker.
$ErrorActionPreference='Stop'
$dir=Join-Path (Split-Path $Binary) ('watch-'+[guid]::NewGuid().ToString('N'))
$null=New-Item -ItemType Directory -Path $dir
Copy-Item -LiteralPath $Binary -Destination $dir
$null=New-Item -ItemType File -Path "$dir\portable.flag"
$exe=Join-Path $dir 'AuraBar.exe'
foreach($mode in 'dismiss','exit'){
 $parent=Start-Process -FilePath "$PSHOME\powershell.exe" -ArgumentList '-NoProfile -NonInteractive -Command "Start-Sleep -Milliseconds 1800"' -WindowStyle Hidden -PassThru
 $name="Local\AuraBar.Guard.$($parent.Id)"
 $ready=[Threading.EventWaitHandle]::new($false,[Threading.EventResetMode]::ManualReset,$name)
 $stop=[Threading.EventWaitHandle]::new($false,[Threading.EventResetMode]::ManualReset,"$name.Stop")
 try {
  $watcher=Start-Process -FilePath $exe -ArgumentList "--watch $($parent.Id)" -WindowStyle Hidden -PassThru
  if(!$ready.WaitOne(2500) -or $parent.HasExited){throw 'Readiness handshake failed'}
  if($mode -eq 'dismiss'){
   $null=$stop.Set()
   if(!$watcher.WaitForExit(1000) -or $parent.HasExited){throw 'Dismissal failed'}
  }else{
   if(!$parent.WaitForExit(5000)){throw 'Test parent timed out'}
  }
  if(!$watcher.WaitForExit(2000) -or $watcher.ExitCode -ne 0){throw 'Watcher failed'}
  if(Test-Path "$dir\Data"){throw 'Unexpected data directory'}
  Write-Output "$mode passed"
 }finally{
  $null=$stop.Set()
  $ready.Dispose()
  $stop.Dispose()
 }
}
Remove-Item -LiteralPath $exe
Remove-Item -LiteralPath "$dir\portable.flag"
[IO.Directory]::Delete($dir)
