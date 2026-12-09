param([Parameter(Mandatory=$true)][string]$OutputDirectory,[string]$Fixture='V:\OpenSageTV_Vibe_Tests\VibeSeekTest-1080i-MPEG2-AC3-CC.ts',[switch]$Growing)
$ErrorActionPreference='Stop'
if(Test-Path -LiteralPath $OutputDirectory){throw 'Existing owned experiment; inspect instead of replay'}
$null=New-Item -ItemType Directory -Path $OutputDirectory
$runtime='C:\Program Files\SageTV\SageTV\plugins\SageTVFFmpegPlugin\runtime'
$engine=Join-Path $runtime 'ffmpeg.real.exe';$probe=Join-Path $runtime 'ffprobe.exe';$wrapper=Join-Path $runtime 'ffmpeg_MIM.exe'
$fixture=$Fixture
if(!(Test-Path -LiteralPath $fixture)){throw 'Commissioned source missing in SSH token; preserve mappings'}
$ini=Join-Path $OutputDirectory 'experiment.ini'
$configuration="[general]`nenabled=true`nmode=passthrough`ndefault_sagetv_action=passthrough`n[paths]`nwindows_x64_ffmpeg=$engine`nwindows_x64_ffprobe=$probe`n[active_file]`nenabled=true`nstrategy=stock_follow`nvideo_ready_gate=false`n[logging]`nfile=$OutputDirectory\mim.log`n[status]`ndirectory=$OutputDirectory\status`n"
[IO.File]::WriteAllText($ini,$configuration)
$r=@{task='MIM-WIN-004';source=$fixture;wrapperSha256=(Get-FileHash -LiteralPath $wrapper).Hash.ToLower();rows=@();passed=$false}
function Decode([string]$Executable,[string[]]$Arguments,[string]$Label,[bool]$Active) {
 $info=New-Object Diagnostics.ProcessStartInfo
 $info.FileName=$Executable;$info.Arguments=$Arguments -join ' ';$info.UseShellExecute=$false;$info.CreateNoWindow=$true
 $info.RedirectStandardOutput=$true;$info.RedirectStandardError=$true
 if($Active){$info.EnvironmentVariables['SAGETV_FFMPEG_MIM_INI']=$ini}
 $process=New-Object Diagnostics.Process;$process.StartInfo=$info
 if(!$process.Start()){throw 'Owned external decoder launch failed'}
 $output=$process.StandardOutput.ReadToEndAsync();$errorText=$process.StandardError.ReadToEndAsync()
 if(!$process.WaitForExit(45000)){$process.Kill();$process.WaitForExit();throw 'Bounded external decoder timeout'}
 $data=$output.GetAwaiter().GetResult();$diagnostic=$errorText.GetAwaiter().GetResult()
 [IO.File]::WriteAllText((Join-Path $OutputDirectory ($Label+'.stderr.log')),$diagnostic)
 [IO.File]::WriteAllText((Join-Path $OutputDirectory ($Label+'.framemd5')),$data)
 if($process.ExitCode -ne 0){throw ($Label+' decoder exited '+$process.ExitCode+': '+$diagnostic.Substring(0,[Math]::Min(600,$diagnostic.Length)))}
 return @($data -split "`n"|Where-Object {$_ -match '^0,'}|ForEach-Object {($_ -split ',')[-1].Trim()})
}
try {
 $targets=if($Growing){@(0,2,120)}else{@(0,2,120,480)}
 $r.inputBytesBefore=(Get-Item -LiteralPath $fixture).Length
 foreach($target in $targets) {
  # Keep the selected source audio enabled, as in production A/V playback.
  # -an can rebase FFmpeg to the first video PTS rather than the A/V origin.
  # Compare only stream0 video hashes, but never change the reference clock.
  $common=@('-hide_banner','-v','error','-nostdin','-ss',$target.ToString(),'-i',('"'+$fixture+'"'),'-map','0:v:0','-map','0:a:0','-c:a','pcm_s16le','-frames:v','3','-fps_mode','passthrough','-f','framemd5','pipe:1')
  # Decode the source prefix independently. Input-side MPEG2 seeking can
  # discard open-GOP reference pictures and is not an exact frame oracle.
  $referenceArgs=@('-hide_banner','-v','error','-nostdin','-i',('"'+$fixture+'"'),'-ss',$target.ToString(),'-map','0:v:0','-map','0:a:0','-c:a','pcm_s16le','-frames:v','4','-fps_mode','passthrough','-f','framemd5','pipe:1')
  $reference=Decode $engine $referenceArgs ('reference-'+$target) $false
  $actual=Decode $wrapper (@('-activefile')+$common) ('active-'+$target) $true
  $frameOffset=-1
  if($actual.Count -eq 3 -and $reference.Count -eq 4){foreach($offset in @(0,1)){if(@(Compare-Object $reference[$offset..($offset+2)] $actual -SyncWindow 0).Count -eq 0){$frameOffset=$offset;break}}}
  # Existing MIM40 acceptance is within one source frame (not clock-only).
  # Report exactness separately; never accept the input-seek reference gap.
  $r.rows+=@{targetSeconds=$target;reference=$reference;actual=$actual;exactSourceFrameMatch=($frameOffset -eq 0);sourceFrameOffset=$frameOffset;withinOneFrame=($frameOffset -ge 0)}
  if($frameOffset -lt 0){throw ('Independent source-frame mismatch at '+$target+' seconds')}
 }
 $r.inputBytesAfter=(Get-Item -LiteralPath $fixture).Length
 if($Growing -and $r.inputBytesAfter -le $r.inputBytesBefore){throw 'Actual owned input did not grow during the frame comparison'}
 $r.genuinelyGrowing=[bool]$Growing
 $r.passed=$true
}catch{$r.error=$_.Exception.Message}finally{[IO.File]::WriteAllText((Join-Path $OutputDirectory 'result.json'),($r|ConvertTo-Json -Depth 6));$r|ConvertTo-Json -Depth 6 -Compress}
if(!$r.passed){exit 1}
