param([Parameter(Mandatory=$true)][string]$OutputDirectory,[Parameter(Mandatory=$true)][string]$Wrapper,[Parameter(Mandatory=$true)][string]$Fixture,[Parameter(Mandatory=$true)][string]$SourceIni)
$ErrorActionPreference='Stop'
if(Test-Path -LiteralPath $OutputDirectory){throw 'Existing stop experiment: inspect before replay'}
New-Item -ItemType Directory -Path $OutputDirectory|Out-Null
$status=Join-Path $OutputDirectory 'status';$ini=Join-Path $OutputDirectory 'test.ini'
[IO.File]::WriteAllText($ini,([IO.File]::ReadAllText($SourceIni)+"`n[status]`ndirectory=$status`n[logging]`nfile=$OutputDirectory\mim.log`n"))
$result=@{task='MIM-WIN-002';passed=$false;synthetic=$true;rows=@();error=''};$workers=@()
function Start-Owned {
 $owner=[Guid]::NewGuid().ToString('N');$root=Join-Path $status ('push-control\'+$owner)
 New-Item -ItemType Directory -Path $root -Force|Out-Null
 [IO.File]::WriteAllText((Join-Path $root 'authorized'),'1')
 $info=New-Object Diagnostics.ProcessStartInfo;$info.FileName=$Wrapper
 $info.Arguments='-hide_banner -stdinctrl -sagetvruntimebitrate -sagetvpushowner '+$owner+' -sagetvpushceiling 6000 -re -stream_loop -1 -i "'+$Fixture+'" -t 60 -an -c:v h264_nvenc -b:v 6000k -f mpegts pipe:1'
 $info.UseShellExecute=$false;$info.CreateNoWindow=$true;$info.RedirectStandardInput=$true;$info.RedirectStandardOutput=$true;$info.RedirectStandardError=$true;$info.EnvironmentVariables['SAGETV_FFMPEG_MIM_INI']=$ini
 $p=New-Object Diagnostics.Process;$p.StartInfo=$info;if(!$p.Start()){throw 'Owned wrapper launch failed'}
 $stdout=$p.StandardOutput.BaseStream.CopyToAsync([IO.Stream]::Null);$stderr=$p.StandardError.ReadToEndAsync()
 return @{process=$p;root=$root;stdout=$stdout;stderr=$stderr;encoder=$null;generation='';alive='';progress=''}
}
function Read-Progress($w) {
 if(!$w.generation){$dirs=@(Get-ChildItem -LiteralPath $w.root -Directory);if($dirs.Count -gt 1){throw 'Ambiguous owned generation'};if($dirs.Count -eq 1){$w.generation=$dirs[0].Name;$w.alive=Join-Path $dirs[0].FullName 'alive';$w.progress=Join-Path $dirs[0].FullName 'progress'}}
 $value=0L;if($w.progress -and (Test-Path -LiteralPath $w.progress)){foreach($line in Get-Content -LiteralPath $w.progress){if($line -match '^out_time_us=(\d+)$'){$value=[long]$Matches[1]/1000}}};return $value
}
try {
 for($i=0;$i -lt 2;$i++) {
  $w=Start-Owned;$workers+=,$w;$deadline=[DateTime]::UtcNow.AddSeconds(25)
  while((Read-Progress $w) -lt 1500){if($w.process.HasExited -or [DateTime]::UtcNow -gt $deadline){throw 'Owned encoder did not start'};Start-Sleep -Milliseconds 100}
  if(!(Test-Path -LiteralPath $w.alive)){throw 'Native alive marker unavailable'}
  $children=@(Get-CimInstance Win32_Process -Filter ("ParentProcessId="+$w.process.Id+" AND Name='ffmpeg.real.exe'"))
  if($children.Count -ne 1){throw 'Exact owned child unknown'}
  $w.encoder=@{pid=$children[0].ProcessId;createdUtc=$children[0].CreationDate.ToUniversalTime().ToString('o')}
 }
 $survivorBefore=Read-Progress $workers[1]
 $unrelated=Join-Path $workers[0].root 'preserve-unrelated.txt';[IO.File]::WriteAllText($unrelated,'keep')
 for($i=0;$i -lt 2;$i++) {
  $w=$workers[$i];$w.process.Kill();$w.process.WaitForExit();$null=$w.stdout.GetAwaiter().GetResult();$log=$w.stderr.GetAwaiter().GetResult()
  [IO.File]::WriteAllText((Join-Path $OutputDirectory ('stderr-'+$i+'.log')),$log)
  $deadline=[DateTime]::UtcNow.AddSeconds(5)
  do {
   $child=Get-CimInstance Win32_Process -Filter ('ProcessId='+$w.encoder.pid)
   $same=$child -and $child.CreationDate.ToUniversalTime().ToString('o') -eq $w.encoder.createdUtc
   if(!$same -and !(Test-Path -LiteralPath $w.alive)){break};Start-Sleep -Milliseconds 100
  }while([DateTime]::UtcNow -lt $deadline)
  if($same -or (Test-Path -LiteralPath $w.alive)){throw 'Owned child or generation survived forced wrapper stop'}
  $row=@{wrapperPid=$w.process.Id;encoder=$w.encoder;generation=$w.generation;childGone=$true;kernelMarkerRemoved=$true}
  if($i -eq 0){
   Start-Sleep -Milliseconds 1200;$survivorAfter=Read-Progress $workers[1]
   if($workers[1].process.HasExited -or $survivorAfter -le $survivorBefore+500 -or !(Test-Path -LiteralPath $workers[1].alive) -or [IO.File]::ReadAllText($unrelated) -ne 'keep'){throw 'Unrelated encoder/file was affected'}
   $row.survivorAdvancedMs=$survivorAfter-$survivorBefore;$row.unrelatedPreserved=$true
  }
  $result.rows+=,$row
 }
 $result.passed=$true
}catch{$result.error=$_.Exception.Message}
finally{foreach($w in $workers){if(!$w.process.HasExited){$w.process.Kill();$w.process.WaitForExit()};$w.process.Dispose()}}
$result|ConvertTo-Json -Depth 6|Set-Content -LiteralPath (Join-Path $OutputDirectory 'RESULT.json') -Encoding UTF8
$result|ConvertTo-Json -Depth 6
if(!$result.passed){exit 1}
