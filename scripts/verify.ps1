$ErrorActionPreference='Stop'
Add-Type -AssemblyName System.IO.Compression.FileSystem
Set-Location "$PSScriptRoot\.."
$digests=Get-Content dist\SHA256SUMS.txt
if($digests.Count -ne 4){throw 'Expected four release hashes'}
foreach($line in $digests){
  $digest,$file=$line -split '  '
  if($file -notin 'AuraBar.exe','AuraBar-Setup-x64.exe','AuraBar-Portable-x64.zip','AuraBar-Source.zip'){throw 'Invalid release filename'}
  if((Get-FileHash -LiteralPath "dist\$file").Hash -ne $digest){throw "Hash mismatch for $file"}
}
if((Get-FileHash dist\AuraBar.exe).Hash -ne (Get-FileHash build\AuraBar.exe).Hash){throw 'Build mismatch'}
foreach($file in 'AuraBar-Source.zip','AuraBar-Portable-x64.zip'){
  $zip=[IO.Compression.ZipFile]::OpenRead((Resolve-Path "dist\$file"))
  try{
    foreach($entry in $zip.Entries){
      $path=$entry.FullName.Replace('/','\')
      if($path.Contains('..') -or $path.StartsWith('\') -or $path.Contains(':') -or $path -match '^(build|Data|dist)\\|\.bmp$|workspace\.dat$'){throw "Unexpected archive path $path"}
      if(!$entry.Name){continue}
      if($path -eq 'portable.flag' -and $file -like '*Portable*'){continue}
      if($path -eq 'AuraBar.exe'){$path='build\AuraBar.exe'}
      $stream=$entry.Open()
      try{
        if((Get-FileHash -InputStream $stream).Hash -ne (Get-FileHash -LiteralPath $path).Hash){throw "Archive mismatch $path"}
      }finally{$stream.Dispose()}
    }
    "$file verified $($zip.Entries.Count) entries"
  }finally{$zip.Dispose()}
}
'All four release hashes verified'
Get-ChildItem dist|Select-Object Name,Length
