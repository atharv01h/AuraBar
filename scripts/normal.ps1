# Exercise normal Companion startup, tray and shell notifications with isolated defaults.
$ErrorActionPreference='Stop'
Set-Location "$PSScriptRoot\.."
$root=Join-Path $PWD ('build\normal-'+[guid]::NewGuid().ToString('N'))
$null=New-Item -ItemType Directory -Path "$root\Data"
Copy-Item build\AuraBar.exe -Destination $root
$null=New-Item -ItemType File -Path "$root\portable.flag"
$exe=Join-Path $root 'AuraBar.exe'
$rows=foreach($n in 0,1,2,3,4){
 if(Get-Process AuraBar -ErrorAction SilentlyContinue){throw 'Close other instances before sampling'}
 $prefs=@{version=3;profile=$(if($n -lt 3){$n}else{1})}
 if($n -eq 3){$prefs+=@{tools=0;hubButton=0;zoom=0;preview=0;motion=0;recent=0;files=0;folders=0;hotkey=3}}
 if($n -eq 4){$prefs+=@{tools=127;cpu=1;ram=1;battery=1;network=1;island=1;media=1;desktop=1;seconds=1;contents=1}}
 $prefs|ConvertTo-Json -Compress | Set-Content -Encoding ascii "$root\Data\settings.json"
 $p=Start-Process -FilePath $exe -WindowStyle Hidden -PassThru
 try {
  Start-Sleep -Seconds 4
  $p.Refresh()
  if($p.HasExited -or !$p.Responding){ throw 'No responsive desktop instance' }
  $start=$p.TotalProcessorTime
  $timer=[Diagnostics.Stopwatch]::StartNew()
  Start-Sleep -Seconds 5
  $p.Refresh()
  $cpu=100*($p.TotalProcessorTime-$start).TotalMilliseconds/$timer.Elapsed.TotalMilliseconds
  $name=@('lite','balanced','premium','lean','widgets')[$n]
  $snapshot=Get-CimInstance Win32_Process -Property ProcessId,ParentProcessId,WorkingSetSize
  $family=@($p.Id)
  do {
    $children=@($snapshot | Where-Object {$_.ParentProcessId -in $family -and $_.ProcessId -notin $family} | Select-Object -ExpandProperty ProcessId)
    $family+=$children
  }while($children.Count -gt 0)
  $count=$family.Count
  $tree=($snapshot|Where-Object {$_.ProcessId -in $family}|Measure-Object WorkingSetSize -Sum).Sum
  if(!$tree){throw 'Missing process sample'}
  "$name total_WS_KiB=$($p.WorkingSet64/1024) private_commit_KiB=$($p.PrivateMemorySize64/1024) CPU_pct_one_core=$([math]::Round($cpu,3)) processes=$count tree_WS_KiB=$($tree/1024)"
 } finally {
  if(!$p.HasExited -and $p.Path -eq $exe){
    $exitRequest=Start-Process -FilePath $exe -WindowStyle Hidden -ArgumentList '--exit' -PassThru
    if(!$exitRequest.WaitForExit(6000) -or !$p.WaitForExit(6000) -or $p.ExitCode -ne 0){throw 'Desktop did not exit normally'}
  }
 }
}
$rows | Set-Content -Encoding ascii build\normal.txt
$rows
