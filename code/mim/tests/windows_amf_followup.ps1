# Finite external native RX5500 experiments. Never replaces installed files.
param([Parameter(Mandatory=$true)][string]$OutputDirectory,
 [Parameter(Mandatory=$true)][string]$Engine,
 [ValidateSet('rate','filters','inventory')][string]$Case='rate',
 [ValidateSet('h264_amf','hevc_amf')][string]$Encoder='h264_amf',
 [string]$FixtureRoot='')
$ErrorActionPreference='Stop';$ProgressPreference='SilentlyContinue'
$root=[IO.Path]::GetFullPath($OutputDirectory)
if(!$root.StartsWith('C:\ProgramData\OpenSageTVVibe\qualification\MIM-AMD-WIN-002-',[StringComparison]::OrdinalIgnoreCase) -or (Test-Path -LiteralPath $root)){throw 'Require new owned scratch'}
New-Item -ItemType Directory -Path $root|Out-Null
$installed='C:\Program Files\SageTV\SageTV\plugins\SageTVFFmpegPlugin\runtime'
$probe=Join-Path $installed 'ffprobe.exe'
$r=[ordered]@{task='MIM-AMD-WIN-002';case=$Case;encoder=$Encoder;scope='External native experiment, not installed capability';engineSha256=(Get-FileHash -LiteralPath $Engine).Hash.ToLower();rows=@();passed=$false}
function Save {[IO.File]::WriteAllText((Join-Path $root 'result.json'),($r|ConvertTo-Json -Depth 12))}
function Quote([string]$v){if($v -notmatch '[\s"]' -and $v.Length){return $v};return '"'+[regex]::Replace([regex]::Replace($v,'(\\*)"','$1$1\"'),'(\\+)$','$1$1')+'"'}
function Run([string[]]$Arguments,[int]$Seconds=25,[string]$Executable=$Engine){
 $si=New-Object Diagnostics.ProcessStartInfo;$si.FileName=$Executable;$si.Arguments=($Arguments|ForEach-Object {Quote $_})-join ' ';$si.UseShellExecute=$false;$si.CreateNoWindow=$true;$si.RedirectStandardOutput=$true;$si.RedirectStandardError=$true
 $p=New-Object Diagnostics.Process;$p.StartInfo=$si
 try{if(!$p.Start()){throw 'Owned process not started'};$identity=@{pid=$p.Id;startedUtc=$p.StartTime.ToUniversalTime().ToString('o')};$o=$p.StandardOutput.ReadToEndAsync();$e=$p.StandardError.ReadToEndAsync();$timeout=!$p.WaitForExit($Seconds*1000);if($timeout){$p.Kill();$p.WaitForExit()};return @{exit=$p.ExitCode;timeout=$timeout;identity=$identity;stdout=$o.GetAwaiter().GetResult();stderr=$e.GetAwaiter().GetResult();arguments=$Arguments}}
 finally{$p.Dispose()}
}
Add-Type -TypeDefinition 'using System;using System.Runtime.InteropServices;public static class VibeAmdFollowupPower { [DllImport("kernel32.dll")] public static extern uint SetThreadExecutionState(uint flags); }'
try{
 if([VibeAmdFollowupPower]::SetThreadExecutionState([uint32]2147483649) -eq 0){throw 'Owned awake request failed'}
 if($Case -eq 'inventory'){
  foreach($help in @('encoder=h264_amf','encoder=hevc_amf','filter=vpp_amf','filter=scale_d3d11','filter=deinterlace_d3d12')){$r.rows+=,@{name=$help;run=Run @('-hide_banner','-h',$help)}}
  $r.passed=$true
 }elseif($Case -eq 'filters'){
  if(!$FixtureRoot.StartsWith('C:/ProgramData/OpenSageTVVibe/qualification/MIM-AMD-WIN-001-')){throw 'Require preserved authored fixtures'}
  # A pixel oracle needs declared colour metadata. The old API fixture has
  # unspecified matrix/primaries; AMF and Software use different defaults.
  # Author a new known709 source, preserving the original fixture unchanged.
  $source=Join-Path $root 'quality-source.mkv'
  $r.qualitySource=Run @('-v','error','-nostdin','-f','lavfi','-i','testsrc2=size=640x360:rate=30','-t','3','-an','-vf','setfield=tff','-c:v','mpeg2video','-q:v','2','-bf','0','-g','15','-flags','+ilme+ildct','-color_primaries','bt709','-color_trc','bt709','-colorspace','bt709','-color_range','tv','-y',$source)
  if($r.qualitySource.exit -ne 0){throw 'Explicit colour quality fixture generation failed'}
  $device=@('-init_hw_device','d3d11va=hw:0','-filter_hw_device','hw')
  $filters=@('vpp_amf=w=320:h=180:format=nv12','scale_d3d11=width=320:height=180:format=nv12')
  if((& $Engine -hide_banner -h filter=scale_d3d11 2>&1 | Out-String).Contains('render_target_only')){$filters+=@('scale_d3d11=width=320:height=180:format=nv12:render_target_only=1','scale_d3d11=width=640:height=360:format=nv12:render_target_only=1,vpp_amf=w=320:h=180:format=nv12')}
  $index=0
  foreach($filter in $filters){
   $name=($filter -split '=')[0]+'-'+$index;$index++;$target=Join-Path $root ($name+'.ts')
   $row=@{name=$name;passed=$false;run=Run ($device+@('-hide_banner','-v','verbose','-nostdin','-hwaccel','d3d11va','-hwaccel_device','hw','-hwaccel_output_format','d3d11','-i',$source,'-vf',$filter,'-frames:v','60','-an','-c:v',$Encoder,'-b:v','2000k','-bf','0','-f','mpegts','-y',$target))}
   if($row.run.exit -eq 0 -and !$row.run.timeout){
    $row.decode=Run @('-v','error','-nostdin','-xerror','-err_detect','explode','-i',$target,'-an','-f','framemd5','-')
    $frames=@($row.decode.stdout -split "`n"|Where-Object {$_ -match '^\d+,\s*\d+'});$row.frames=$frames.Count
    $row.uniqueFrames=@($frames|ForEach-Object {($_ -split ',')[-1].Trim()}|Select-Object -Unique).Count
    $row.dimensionsMatch=$row.decode.stdout -match '(?m)^#dimensions 0:\s*320x180\s*$'
    $row.passed=$row.decode.exit -eq 0 -and !$row.decode.timeout -and $row.frames -eq 60 -and $row.uniqueFrames -gt 10 -and $row.dimensionsMatch
    # Match frame index on the fixture's common30fps clock. Matroska's1/1000
    # and TS's1/90000 quantization otherwise compare neighbouring frames.
    # Timestamp continuity is independently checked by the rate experiment.
    # Isolate scaler correctness with the SAME decoder on both sides. The
    # separate decode/copy/scale control retains Software-vs-D3D11 differences;
    # do not relabel that full-pipeline comparison as a filter defect or PASS.
    $comparison='[0:v]hwdownload,format=nv12,scale=320:180:flags=bilinear,settb=1/30,setpts=N[reference];[1:v]settb=1/30,setpts=N[encoded];[reference][encoded]psnr'
    $row.quality=Run ($device+@('-hide_banner','-v','info','-nostdin','-hwaccel','d3d11va','-hwaccel_device','hw','-hwaccel_output_format','d3d11','-i',$source,'-hwaccel','none','-i',$target,'-lavfi',$comparison,'-frames:v','60','-an','-f','null','NUL'))
    $row.qualityScope='Same D3D11 decoder, CPU bilinear resize reference; not Software-vs-hardware decoder certification'
    if($row.quality.exit -eq 0 -and $row.quality.stderr -match 'average:([\d.]+|inf)'){
     $row.psnrAverage=if($Matches[1] -eq 'inf'){1000.0}else{[double]::Parse($Matches[1],[Globalization.CultureInfo]::InvariantCulture)}
     $row.passed=$row.passed -and $row.psnrAverage -gt 28
    }else{$row.passed=$false}
   }
   $r.rows+=,$row;Save
  }
  # Qualify the corrected D3D11 scaler used by the installed hardware test.
  # The separate AMF VideoConverter route is NOT selected by MIM and retains
  # its own stricter pixel result, even when process/frame checks succeed.
  $r.correctedPaths=@($r.rows|Where-Object {$_.name -eq 'scale_d3d11-2'})
  $r.optionalAmfVpp=@($r.rows|Where-Object {$_.name -eq 'scale_d3d11-3'})
  $r.passed=$r.correctedPaths.Count -eq 1 -and $r.correctedPaths[0].passed
  $r.scope='Corrected explicit D3D11 scaler only; every other filter result remains independent'
 }else{
  $target=Join-Path $root 'output.ts';$progress=Join-Path $root 'progress.log'
  $si=New-Object Diagnostics.ProcessStartInfo;$si.FileName=$Engine
  $a=@('-hide_banner','-v','verbose','-sagetvratectrl','-init_hw_device','d3d11va=hw:0','-filter_hw_device','hw','-re','-f','lavfi','-i','testsrc2=size=1280x720:rate=60','-t','39','-an','-vf','format=nv12,hwupload','-c:v',$Encoder,'-rc','cbr','-usage','lowlatency','-quality','speed','-b:v','6000k','-maxrate','6000k','-bufsize','6000k','-bf','0','-g','120','-progress',$progress,'-nostats','-f','mpegts','-y',$target)
  if((& $Engine -hide_banner -h full 2>&1 | Out-String).Contains('-sagetvamfratectrl')){$a=@('-sagetvamfratectrl')+$a}
  $si.Arguments=($a|ForEach-Object {Quote $_})-join ' ';$si.UseShellExecute=$false;$si.CreateNoWindow=$true;$si.RedirectStandardOutput=$true;$si.RedirectStandardError=$true;$si.RedirectStandardInput=$true
  $p=New-Object Diagnostics.Process;$p.StartInfo=$si;$r.arguments=$a;$r.changes=@()
  try{
   if(!$p.Start()){throw 'Owned encoder not started'};$r.identity=@{pid=$p.Id;startedUtc=$p.StartTime.ToUniversalTime().ToString('o')};$stdout=$p.StandardOutput.ReadToEndAsync();$stderr=$p.StandardError.ReadToEndAsync();$deadline=[DateTime]::UtcNow.AddSeconds(75)
   while(!$p.HasExited){
    if([DateTime]::UtcNow -gt $deadline){throw 'Bounded encode timeout'}
    $ms=0L;if(Test-Path -LiteralPath $progress){Get-Content -LiteralPath $progress -Tail 40|ForEach-Object {if($_ -match '^out_time_us=(\d+)$'){$ms=[long]$Matches[1]/1000}}}
    if(($r.changes.Count -eq 0 -and $ms -ge 13000) -or ($r.changes.Count -eq 1 -and $ms -ge 26000)){
     if($p.Id -ne $r.identity.pid -or $p.StartTime.ToUniversalTime().ToString('o') -ne $r.identity.startedUtc){throw 'Owned encoder identity changed'}
     $delta=if($r.changes.Count -eq 0){-4000}else{4000};$p.StandardInput.WriteLine('videorateadapt '+$delta);$p.StandardInput.Flush();$r.changes+=@{deltaKbps=$delta;producedMs=$ms;pid=$p.Id;startedUtc=$r.identity.startedUtc};Save
    };Start-Sleep -Milliseconds 100
   };$p.WaitForExit();$r.exit=$p.ExitCode
  }finally{if(!$p.HasExited){$p.Kill();$p.WaitForExit()};$r.stderr=$stderr.GetAwaiter().GetResult();$r.stdout=$stdout.GetAwaiter().GetResult();$p.Dispose();Save}
  if($r.exit -ne 0){throw ('Encoder exit '+$r.exit)}
  $packets=Run @('-v','error','-select_streams','v:0','-show_packets','-show_entries','packet=pts_time,dts_time,size','-of','csv=p=0',$target) 25 $probe
  if($packets.exit -ne 0 -or $packets.timeout){throw 'Independent packet query failed'}
  $origin=$null;$prior=$null;$sum=@(0L,0L,0L);$counts=@(0,0,0);$gapMax=0.0
  foreach($line in ($packets.stdout -split "`n")){$v=$line.Split(',');if($v.Count -lt 3 -or $v[0] -notmatch '^-?\d+\.\d+$'){continue};$pts=[double]::Parse($v[0],[Globalization.CultureInfo]::InvariantCulture);$dts=[double]::Parse($v[1],[Globalization.CultureInfo]::InvariantCulture);if($null -eq $origin){$origin=$pts};if($null -ne $prior){$gap=$dts-$prior;if($gap -le 0 -or $gap -gt .04){throw 'Non-continuous output DTS'};$gapMax=[math]::Max($gapMax,$gap)};$prior=$dts;$t=$pts-$origin;for($i=0;$i -lt 3;$i++){$begin=@(4,17,30)[$i];if($t -ge $begin -and $t -lt $begin+6){$sum[$i]+=[long]$v[2];$counts[$i]++}}}
  $r.videoKbps=@($sum|ForEach-Object {[math]::Round($_*8/6/1000,3)});$r.packetCounts=$counts;$r.maxDtsGapMs=[math]::Round($gapMax*1000,3)
  $r.decode=Run @('-hide_banner','-v','error','-nostdin','-xerror','-err_detect','explode','-i',$target,'-map','0:v:0','-an','-f','null','NUL') 30
  $b=$r.videoKbps;$r.passed=$r.changes.Count -eq 2 -and $r.decode.exit -eq 0 -and !$r.decode.timeout -and @($counts|Where-Object {$_ -lt 359 -or $_ -gt 361}).Count -eq 0 -and $b[0] -gt 4500 -and $b[1] -gt 1400 -and $b[1] -lt 2600 -and $b[2] -gt 4500 -and $b[2] -gt 2*$b[1]
 }
}catch{$r.error=$_.Exception.Message}finally{[void][VibeAmdFollowupPower]::SetThreadExecutionState([uint32]2147483648);Save}
