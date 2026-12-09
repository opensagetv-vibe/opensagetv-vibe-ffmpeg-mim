# External installed-engine test. No SageTV/plugin/INI modification or clients.
param([Parameter(Mandatory=$true)][string]$OutputDirectory,[string]$Wrapper='',
 [ValidateSet('h264_nvenc','hevc_nvenc')][string]$VideoEncoder='h264_nvenc',
 [switch]$Growing,[switch]$StartupPolicy)
$ErrorActionPreference='Stop'
$runtime='C:\Program Files\SageTV\SageTV\plugins\SageTVFFmpegPlugin\runtime'
if(Test-Path -LiteralPath $OutputDirectory){throw 'Existing experiment directory: inspect, never replay'}
New-Item -ItemType Directory -Path $OutputDirectory|Out-Null
$engine=Join-Path $runtime 'ffmpeg.real.exe';$probe=Join-Path $runtime 'ffprobe.exe'
if($Wrapper -and $VideoEncoder -ne 'h264_nvenc'){throw 'HEVC mailbox is not qualified; use the external engine experiment first'}
if($Growing -and !$Wrapper){throw 'Growing qualification requires the explicit MIM wrapper'}
$result=[ordered]@{task=$(if($VideoEncoder -eq 'h264_nvenc' -and !$Growing){'MIM-WIN-002'}else{'MIM-WIN-003'});scope='Windows external installed NVENC engine, not client';videoEncoder=$VideoEncoder;mimMailbox=($Wrapper -ne '');startupPolicy=[bool]$StartupPolicy;passed=$false;rows=@();engineSha256=(Get-FileHash -LiteralPath $engine).Hash.ToLowerInvariant();errors=@()}
try {
 if($Wrapper -and !$Growing) {
  if(!(Test-Path -LiteralPath $Wrapper -PathType Leaf)){throw 'Missing explicit candidate wrapper'}
  $result.wrapperSha256=(Get-FileHash -LiteralPath $Wrapper).Hash.ToLowerInvariant()
  $fixture=Join-Path $OutputDirectory 'fixture.ts'
  # Closed/intra input GOPs prevent decoder preroll from dropping the first
  # open GOP at each loop. Do not relax output frame/clock assertions instead.
  & $engine -hide_banner -loglevel error -nostdin -f lavfi -i testsrc2=size=1280x720:rate=60 -t 6 -an -c:v mpeg2video -g 1 -bf 0 -q:v 2 -y $fixture
  if($LASTEXITCODE -ne 0){throw 'Synthetic source generation failed'}
 }
 foreach($mode in @('baseline','adaptive')) {
  $progress=Join-Path $OutputDirectory ($mode+'-progress.log')
  $video=Join-Path $OutputDirectory ($mode+'.ts')
  $args='-hide_banner -loglevel verbose -sagetvratectrl -re -f lavfi -i testsrc2=size=1280x720:rate=60 -t 60 -an -c:v '+$VideoEncoder+' -preset p1 -tune ull -rc cbr -b:v 6000k -maxrate 6000k -bufsize 6000k -rc-lookahead 0 -zerolatency 1 -bf 0 -g 120 -progress "'+$progress+'" -nostats -f mpegts -y "'+$video+'"'
  $ownerRoot='';$generation='';$encoderIdentity=$null;$mediaStream=$null;$writer=$null
  if($Growing) {
   $fixture=Join-Path $OutputDirectory ($mode+'-growing.ts')
   $writerInfo=New-Object Diagnostics.ProcessStartInfo
   $writerInfo.FileName=$engine
   $writerInfo.Arguments='-hide_banner -loglevel error -nostdin -re -i "V:\OpenSageTV_Vibe_Tests\VibeSeekTest-1080i-MPEG2-AC3-CC.ts" -t 72 -map 0:v:0 -map 0:a:0 -c copy -f mpegts "'+$fixture+'"'
   $writerInfo.UseShellExecute=$false;$writerInfo.CreateNoWindow=$true
   $writerInfo.RedirectStandardOutput=$true;$writerInfo.RedirectStandardError=$true
   $writer=New-Object Diagnostics.Process;$writer.StartInfo=$writerInfo
   if(!$writer.Start()){throw 'Owned growing writer launch failed'}
   $writerOut=$writer.StandardOutput.ReadToEndAsync();$writerError=$writer.StandardError.ReadToEndAsync()
   $deadline=[DateTime]::UtcNow.AddSeconds(25)
   while(!(Test-Path -LiteralPath $fixture) -or (Get-Item -LiteralPath $fixture).Length -lt 1000000){
    if($writer.HasExited -or [DateTime]::UtcNow -gt $deadline){if(!$writer.HasExited){$writer.Kill();$writer.WaitForExit()};throw 'Owned growing input did not start'}
    Start-Sleep -Milliseconds 100
   }
   $initialInputBytes=(Get-Item -LiteralPath $fixture).Length
  }
  if($Wrapper) {
   $status=Join-Path $OutputDirectory ($mode+'-status');$owner=[Guid]::NewGuid().ToString('N')
   $ownerRoot=Join-Path $status ('push-control\'+$owner);New-Item -ItemType Directory -Path $ownerRoot -Force|Out-Null
   [IO.File]::WriteAllText((Join-Path $ownerRoot 'authorized'),'1')
   if($StartupPolicy){[IO.File]::WriteAllText((Join-Path $ownerRoot 'startup-policy'),'1 250 6000 6000')}
   $ini=Join-Path $OutputDirectory ($mode+'.ini')
   $config="[general]`nenabled=true`nmode=passthrough`n[paths]`nwindows_x64_ffmpeg=$engine`nwindows_x64_ffprobe=$probe`n[hardware]`nbackend=nvenc`nhardware_decode=false`n[filters]`ndeinterlace=off`n[closed_captions]`npreserve_a53cc=false`n[stdinctrl]`nenabled=true`nruntime_bitrate_control=true`nvideorateadapt_mode=forward`n[status]`ndirectory=$status`n[logging]`nfile=$OutputDirectory\$mode-mim.log`n[safety]`nclean_exit_on_ffmpeg_failure=false`n"
   [IO.File]::WriteAllText($ini,$config)
   $args='-hide_banner -loglevel verbose -stdinctrl -sagetvruntimebitrate -sagetvpushowner '+$owner+' -sagetvpushceiling 6000 -re -stream_loop -1 -i "'+$fixture+'" -t 60 -an -c:v h264_nvenc -preset p1 -tune ull -rc cbr -b:v 6000k -maxrate 6000k -bufsize 6000k -rc-lookahead 0 -zerolatency 1 -bf 0 -g 120 -nostats -f mpegts pipe:1'
   if($Growing){$args=$args.Replace('-stream_loop -1','-activefile').Replace('-t 60 -an','-t 60 -vf scale=1280:720,fps=60 -an')}
   if($StartupPolicy){$args='-sagetvpushstartup 1 '+$args}
  }
  $info=New-Object Diagnostics.ProcessStartInfo
  $info.FileName=if($Wrapper){$Wrapper}else{$engine};$info.Arguments=$args;$info.UseShellExecute=$false;$info.CreateNoWindow=$true
  if($Wrapper){$info.EnvironmentVariables['SAGETV_FFMPEG_MIM_INI']=$ini}
  $info.RedirectStandardInput=$true;$info.RedirectStandardError=$true;$info.RedirectStandardOutput=$true
  $p=New-Object Diagnostics.Process;$p.StartInfo=$info
  if(!$p.Start()){throw 'Encoder launch failed'}
  $identity=@{pid=$p.Id;startedUtc=$p.StartTime.ToUniversalTime().ToString('o')}
  $stderr=$p.StandardError.ReadToEndAsync()
  if($Wrapper){$mediaStream=[IO.File]::Open($video,[IO.FileMode]::CreateNew,[IO.FileAccess]::Write,[IO.FileShare]::Read);$stdout=$p.StandardOutput.BaseStream.CopyToAsync($mediaStream)}else{$stdout=$p.StandardOutput.ReadToEndAsync()}
  $changes=@();$began=[DateTime]::UtcNow
  try {
   while(!$p.HasExited) {
    if(([DateTime]::UtcNow-$began).TotalSeconds -gt 95){throw 'Bounded native encoder timeout'}
    $position=0L
    if($Wrapper -and !$generation) {
     $dirs=@(Get-ChildItem -LiteralPath $ownerRoot -Directory)
     if($dirs.Count -gt 1){throw 'Ambiguous native owner generation'}
     if($dirs.Count -eq 1){$generation=$dirs[0].Name;if($generation -notlike ($p.Id.ToString()+'-*')){throw 'Wrong wrapper generation'};$progress=Join-Path $dirs[0].FullName 'progress'}
     if(!$generation -and ([DateTime]::UtcNow-$began).TotalSeconds -gt 25){throw 'No owned bitrate-control generation for the requested source'}
    }
    if(Test-Path -LiteralPath $progress){foreach($line in Get-Content -LiteralPath $progress){if($line -match '^out_time_us=(\d+)$'){$position=[long]$Matches[1]/1000}}}
    if($Wrapper -and $position -gt 1000 -and !$encoderIdentity){
     $children=@(Get-CimInstance Win32_Process -Filter ("ParentProcessId="+$p.Id+" AND Name='ffmpeg.real.exe'"))
     if($children.Count -ne 1){throw 'Exact encoder child is unknown'}
     $encoderIdentity=@{pid=$children[0].ProcessId;createdUtc=$children[0].CreationDate.ToUniversalTime().ToString('o')}
     if(!(Test-Path -LiteralPath (Join-Path $ownerRoot ($generation+'\alive')))){throw 'Native OS-owned marker is not readable'}
    }
    if($mode -eq 'adaptive' -and (($changes.Count -eq 0 -and $position -ge 20000) -or ($changes.Count -eq 1 -and $position -ge 40000))) {
     if($p.Id -ne $identity.pid -or $p.StartTime.ToUniversalTime().ToString('o') -ne $identity.startedUtc){throw 'Encoder identity changed'}
     $delta=if($changes.Count -eq 0){-4000}else{4000}
     if($Wrapper) {
      $target=if($changes.Count -eq 0){2000}else{2500};$delta=if($changes.Count -eq 0){-4000}else{500}
      $child=Get-CimInstance Win32_Process -Filter ("ProcessId="+$encoderIdentity.pid)
      if(!$child -or $child.CreationDate.ToUniversalTime().ToString('o') -ne $encoderIdentity.createdUtc){throw 'Encoder child changed before rate request'}
      $request=Join-Path $ownerRoot ($generation+'\request');$temporary=$request+'-new'
      [IO.File]::WriteAllText($temporary,($generation+' '+($changes.Count+1)+' '+$target+"`n"));[IO.File]::Move($temporary,$request)
     }else{$p.StandardInput.WriteLine('videorateadapt '+$delta);$p.StandardInput.Flush()}
     $changes+=@{deltaKbps=$delta;producedMs=$position;pid=$p.Id;startedUtc=$identity.startedUtc;encoder=$encoderIdentity}
    }
    Start-Sleep -Milliseconds 100
   }
   $p.WaitForExit();$log=$stderr.GetAwaiter().GetResult();$null=$stdout.GetAwaiter().GetResult()
   [IO.File]::WriteAllText((Join-Path $OutputDirectory ($mode+'-stderr.log')),$log)
   if($p.ExitCode -ne 0){throw ('Native encoder exited '+$p.ExitCode)}
  } finally {
   if(!$p.HasExited){$p.Kill();$p.WaitForExit()};if($mediaStream){$mediaStream.Dispose()};$p.Dispose()
   if($writer){
    $finalInputBytes=(Get-Item -LiteralPath $fixture).Length
    if(!$writer.HasExited){$writer.Kill();$writer.WaitForExit()}
    [IO.File]::WriteAllText((Join-Path $OutputDirectory ($mode+'-writer.log')),$writerError.GetAwaiter().GetResult())
    $writer.Dispose()
   }
  }
  $csv=@(& $probe -v error -select_streams v:0 -show_packets -show_entries packet=pts_time,dts_time,size -of csv=p=0 $video)
  if($LASTEXITCODE -ne 0){throw 'Packet inspection failed'}
  $origin=$null;$lastPts=$null;$lastDts=$null;$sums=@(0L,0L,0L);$counts=@(0,0,0);$frames=0
  foreach($line in $csv) {
   $fields=$line.Split(',');if($fields.Count -lt 3 -or $fields[0] -notmatch '^-?[0-9]+\.[0-9]+$'){continue}
   $pts=[double]::Parse($fields[0],[Globalization.CultureInfo]::InvariantCulture)
   $dts=[double]::Parse($fields[1],[Globalization.CultureInfo]::InvariantCulture);$size=[long]$fields[2]
   if($null -eq $origin){$origin=$pts}
   if($null -ne $lastPts -and ($pts -le $lastPts -or $dts -le $lastDts -or $pts-$lastPts -gt .04 -or $dts-$lastDts -gt .04)){throw 'Packet clock discontinuity'}
   $lastPts=$pts;$lastDts=$dts;$time=$pts-$origin;$frames++
   for($i=0;$i -lt 3;$i++){if($time -ge (8+$i*20) -and $time -lt (18+$i*20)){$sums[$i]+=$size;$counts[$i]++}}
  }
  $rates=@();for($i=0;$i -lt 3;$i++){if($counts[$i] -lt 598 -or $counts[$i] -gt 602){throw 'Incomplete packet measurement window'};$rates+=[Math]::Round($sums[$i]*8/10/1000,3)}
  $decode=@(& $engine -hide_banner -v error -nostdin -i $video -map 0:v:0 -f null - 2>&1)
  if($LASTEXITCODE -ne 0 -or ($decode -join '').Trim()){throw 'Output full decode failed'}
  if($Wrapper -and (Test-Path -LiteralPath (Join-Path $ownerRoot ($generation+'\alive')))){throw 'Owned marker survived encoder completion'}
  $result.rows+=@{mode=$mode;identity=$identity;encoderIdentity=$encoderIdentity;generation=$generation;changes=$changes;videoKbps=$rates;frames=$frames;monotonicClocks=$true;decode=$true;nativeReceipts=@($log -split "`n"|Where-Object {$_ -match 'SageTV videorateadapt encoder=|avg bitrate change:|max bitrate change:'}|ForEach-Object {[string]$_})}
  if($Growing){
   $result.rows[-1].inputGrowthBytes=$finalInputBytes-$initialInputBytes
   if($result.rows[-1].inputGrowthBytes -lt 1000000){throw 'Input did not genuinely grow during encoding'}
   $result.rows[-1].generatedGrowingInput=$true
  }
 }
 $b=$result.rows[0].videoKbps;$a=$result.rows[1].videoKbps
 $recoveryLow=if($Wrapper){2000}else{4500};$recoveryHigh=if($Wrapper){3300}else{7500};$recoveryRatio=if($Wrapper){1.10}else{2.0}
 if(@($b|Where-Object {$_ -lt 4500 -or $_ -gt 7500}).Count -or $a[0] -lt 4500 -or $a[0] -gt 7500 -or $a[1] -lt 1400 -or $a[1] -gt 2600 -or $a[2] -lt $recoveryLow -or $a[2] -gt $recoveryHigh -or $a[1] -ge $b[1]*.5 -or $a[2] -le $a[1]*$recoveryRatio){throw 'Actual packet bitrate did not follow bounded high/low/recovery'}
 if($result.rows[1].changes.Count -ne 2){throw 'Incomplete same-process control sequence'}
 $result.passed=$true
} catch {$result.errors+=@($_.Exception.Message)}
$result|ConvertTo-Json -Depth 8|Set-Content -LiteralPath (Join-Path $OutputDirectory 'RESULT.json') -Encoding UTF8
$result|ConvertTo-Json -Depth 8
if(!$result.passed){exit 1}
