"""Explicit AMD176 external experiments; no installed binary/INI changes."""
import argparse, hashlib, importlib.util, json, time, tomllib, uuid
from pathlib import Path
from urllib.parse import urlencode
from urllib.request import Request, ProxyHandler, build_opener
import paramiko

ROOT=Path(__file__).resolve().parents[3]
WORKSPACE=ROOT.parent.parent
spec=importlib.util.spec_from_file_location('windows_qualification',Path(__file__).with_name('windows_qualification.py'))
w=importlib.util.module_from_spec(spec);spec.loader.exec_module(w)

def activity(native=False):
 config=tomllib.loads((ROOT.parent/'../workspace/opensagetv-vibe-android-client/persistent/config/firetv.toml').read_text(encoding='utf-8'))['servers']['windows_amd' if native else 'windows_amd_wsl']
 assert config['address']=='192.168.10.176' and config['stock'] is True
 request=Request('http://192.168.10.176:8270/v1/control',data=urlencode({'action':'server.activity'}).encode(),headers={'Authorization':'Bearer '+config['core_mcp_token']})
 with build_opener(ProxyHandler({})).open(request,timeout=20) as reply:return json.load(reply)

def main():
 p=argparse.ArgumentParser();p.add_argument('--run-amd176',action='store_true',required=True);p.add_argument('--case',choices=['rate','filters','inventory'],required=True);p.add_argument('--encoder',choices=['h264_amf','hevc_amf'],default='h264_amf');p.add_argument('--candidate',action='store_true');p.add_argument('--candidate-receipt',type=Path);p.add_argument('--candidate-path',type=Path);p.add_argument('--native-server',action='store_true');args=p.parse_args()
 assert not args.candidate_path or args.candidate
 stamp=time.strftime('%Y%m%dT%H%M%SZ',time.gmtime());out=(ROOT.parent.parent / 'workspace/opensagetv-vibe-ffmpeg-mim/tmp/active/MIM-AMD-WIN-002');out.mkdir(parents=True,exist_ok=True)
 path=out/(stamp+'-'+args.case+'-'+args.encoder+('-candidate' if args.candidate else '-installed')+'.json');assert not path.exists()
 cfg=dict(w.configuration());assert cfg['host']=='192.168.10.226' and cfg['stock'] is True;cfg['host']='192.168.10.176'
 scratch='C:/ProgramData/OpenSageTVVibe/qualification/MIM-AMD-WIN-002-'+stamp+'-'+uuid.uuid4().hex[:8]
 r={'task':'MIM-AMD-WIN-002','passed':False,'operation':args.case,'candidate':args.candidate,'remoteScratch':scratch,'activityBefore':activity(args.native_server)};assert r['activityBefore']['safeToRestart'] is True
 try:
  with w.connect(cfg) as connection:
   code,host,error=w.powershell(connection,r'''@{computer=$env:COMPUTERNAME;gpu=@(Get-CimInstance Win32_VideoController|Select-Object Name,PNPDeviceID,DriverVersion);service=Get-CimInstance Win32_Service -Filter "Name='SageTV64'"|Select-Object State,StartMode}|ConvertTo-Json -Depth 4 -Compress''',timeout=25)
   assert code==0,error;r['host']=json.loads(host);assert r['host']['computer']=='DESKTOP-7JTN88T' and r['host']['service']['State']==('Running' if args.native_server else 'Stopped');assert any('VEN_1002&DEV_7340' in v['PNPDeviceID'] for v in r['host']['gpu'])
   engine='C:/Program Files/SageTV/SageTV/plugins/SageTVFFmpegPlugin/runtime/ffmpeg.real.exe'
   script=Path(__file__).with_suffix('.ps1');payload=script.read_bytes();r['scriptSha256']=hashlib.sha256(payload).hexdigest()
   with paramiko.SFTPClient.from_transport(connection) as sftp:
    with sftp.open(scratch+'.ps1','wx') as stream:stream.write(payload)
    if args.candidate:
     candidate=(args.candidate_path or ROOT/'../../workspace/opensagetv-vibe-ffmpeg-mim/output/windows-x64/ffmpeg.real.exe').resolve()
     assert candidate==ROOT/'../../workspace/opensagetv-vibe-ffmpeg-mim/output/windows-x64/ffmpeg.real.exe' or candidate.is_relative_to((WORKSPACE/'workspace/opensagetv-vibe-ffmpeg-mim/tmp/staging').resolve())
     assert candidate.is_file() and not candidate.is_symlink();r['candidateSha256']=hashlib.sha256(candidate.read_bytes()).hexdigest()
     if args.candidate_receipt:
      receipt=args.candidate_receipt.resolve();assert receipt.is_relative_to(out.resolve())
      prior=json.loads(receipt.read_text());assert prior.get('candidate') is True and prior['candidateSha256']==r['candidateSha256']
      # Reuse verified bytes, not a PASS verdict or an ordered experiment.
      # A completed filter failure can still prove the candidate's transfer;
      # every new test has its own intent/scratch/activity guards below.
      assert prior.get('remoteExit')==0 and prior.get('result',{}).get('engineSha256')==r['candidateSha256']
      r['reusedCandidateGatePassed']=prior.get('passed') is True
      assert prior['remoteScratch'].startswith('C:/ProgramData/OpenSageTVVibe/qualification/MIM-AMD-WIN-002-')
      engine=prior.get('candidatePath',prior['remoteScratch']+'-ffmpeg.exe');r['candidateReuseReceipt']=str(receipt.relative_to(ROOT))
      code,digest,error=w.powershell(connection,"(Get-FileHash -LiteralPath '"+engine+"').Hash.ToLower()",timeout=20)
      assert code==0 and digest.strip()==r['candidateSha256'],error
     else:
      engine=scratch+'-ffmpeg.exe'
      with sftp.open(engine,'wx') as stream:stream.write(candidate.read_bytes())
    else:assert not args.candidate_receipt
    if args.candidate:r['candidatePath']=engine
   state=json.loads((WORKSPACE/'workspace/opensagetv-vibe-ffmpeg-mim/persistent/qualification/amd176-scratch.json').read_text());fixture=state['remote'];assert fixture.startswith('C:/ProgramData/OpenSageTVVibe/qualification/MIM-AMD-WIN-001-')
   path.write_text(json.dumps(r,indent=2)+'\n',encoding='utf-8')
   command="& powershell.exe -NoProfile -NonInteractive -ExecutionPolicy Bypass -File '"+scratch+".ps1' -OutputDirectory '"+scratch+"' -Engine '"+engine+"' -Case '"+args.case+"' -Encoder '"+args.encoder+"' -FixtureRoot '"+fixture+"'; Get-Content -LiteralPath '"+scratch+"/result.json' -Raw"
   code,output,error=w.powershell(connection,command,timeout=130);r['remoteExit']=code;r['stderr']=error;r['result']=json.loads(output);r['passed']=code==0 and r['result']['passed'] is True
   if args.candidate:assert r['result']['engineSha256']==r['candidateSha256']
 except Exception as exc:r['error']=type(exc).__name__+': '+str(exc)
 finally:
  try:r['activityAfter']=activity(args.native_server)
  except Exception as exc:r['afterError']=type(exc).__name__
  path.write_text(json.dumps(r,indent=2)+'\n',encoding='utf-8')
 print(json.dumps({'passed':r['passed'],'report':str(path),'error':r.get('error',r.get('result',{}).get('error')),'rates':r.get('result',{}).get('videoKbps'),'rows':[(v['name'],v.get('passed')) for v in r.get('result',{}).get('rows',[])]}),flush=True)
 return 0 if r['passed'] else 1
if __name__=='__main__':raise SystemExit(main())
