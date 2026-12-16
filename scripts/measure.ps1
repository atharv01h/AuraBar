$ErrorActionPreference='Stop'
Set-Location "$PSScriptRoot\.."
foreach($profile in 'balanced','lite','premium'){
 $arg=if($profile -eq 'lite'){'--benchmark-lite'}elseif($profile -eq 'premium'){'--benchmark-premium'}else{'--benchmark'}
 $before=(Get-CimInstance Win32_OperatingSystem).FreePhysicalMemory
 $p=Start-Process -FilePath .\build\AuraBar.exe -WindowStyle Hidden -ArgumentList $arg -PassThru
 Start-Sleep -Milliseconds 3300
 $gpu='no matching counter instance'
 try {
  $counters=Get-CimInstance Win32_PerfFormattedData_GPUPerformanceCounters_GPUProcessMemory | Where-Object {$_.Name -like "pid_$($p.Id)_*"}
  if($counters){
   $gpu="dedicated_bytes=$(($counters|Measure-Object DedicatedUsage -Sum).Sum) shared_bytes=$(($counters|Measure-Object SharedUsage -Sum).Sum)"
  }
 }catch{$gpu='counter unavailable'}
 if(!$p.WaitForExit(70000)){throw 'Benchmark did not finish'}
 if($p.ExitCode -ne 0){throw "Benchmark failed with $($p.ExitCode)"}
 $after=(Get-CimInstance Win32_OperatingSystem).FreePhysicalMemory
 Add-Content "build\$profile.txt" "gpu_idle $gpu"
 Add-Content "build\$profile.txt" "system_free_KiB_before=$before after=$after"
 Get-Content "build\$profile.txt"
}
