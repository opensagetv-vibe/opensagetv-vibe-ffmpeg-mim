"""Bounded external reproduction of stock legacy -deinterlace translation.

No server files/configuration are changed. Finite subprocess stdout is captured
by its owner, not a live client's pipe. Keep stdin open for the stock stdinctrl
contract until the finite conversion exits naturally.
"""
import base64,hashlib,importlib.util,json,statistics,subprocess,time
from pathlib import Path
ROOT=Path(__file__).resolve().parents[5]
spec=importlib.util.spec_from_file_location('commission',ROOT/'projects/opensagetv-vibe-WebClient-Plugin/scripts/commission-mobile.py')
C=importlib.util.module_from_spec(spec);spec.loader.exec_module(C);cfg=C.configuration('ubuntu_gpu')
FF=ROOT/'projects/opensagetv-vibe-ffmpeg-mim/output/windows-x64/ffmpeg.real.exe'
OUT=ROOT/'../../workspace/opensagetv-vibe-ffmpeg-mim/output/opensagetv-vibe-ffmpeg-mim/active/MIM-DEINT-001';OUT.mkdir(parents=True,exist_ok=True)
stamp=time.strftime('%Y%m%dT%H%M%SZ',time.gmtime())
assert C.activity(cfg).get('safeToRestart') is True,'Preserve active recording/client'
with C.ssh(cfg) as client:
    processes=C.remote(client,'docker exec sagetvopen-sagetv-server-java11-gpu ps -eo pid,args')
    assert not any('ffmpeg.real ' in p and ' -i ' in p for p in processes.splitlines()),'Other encoder active'
    script=r'''
import base64,json,subprocess,tempfile
base=['docker','exec','-i','sagetvopen-sagetv-server-java11-gpu']
runtime='/opt/sagetv/server/plugins/SageTVFFmpegPlugin/runtime/'
source='/var/media/OpenSageTV_Vibe_Tests/VibeFields-480i-TFF-MPEG2-AC3.ts'
legacy=['-v','3','-y','-threads','2','-sn','-vsync','0','-async','1','-i',source,'-threads','7','-f','mpegts','-vcodec','mpeg4','-b','4000000','-r','29.97','-s','720x480','-g','300','-bf','0','-acodec','aac','-ab','128000','-ar','48000','-ac','2','-packetsize','1024','-aspect','16:9','-deinterlace','-muxrate','2000000','-rc_init_cplx','130','-maxrate','4000000','-minrate','0','-bufsize','4000000','-mbd','2','-map','0:0','-map','0:1','-t','2','-']
legacy.insert(0,'-stdinctrl')
reference=['-v','error','-i',source,'-vf','yadif=deint=interlaced','-c:v','h264_nvenc','-b:v','4000000','-bf','0','-c:a','aac','-t','2','-f','mpegts','-']
results=[]
jobs=[('legacy-wrapper','ffmpeg_MIM',legacy),('explicit-yadif-reference','ffmpeg.real',reference)]
for progressive in (False,True):
 for policy in ('auto','on','off'):
  src=source.replace('VibeFields-480i-TFF','VibePictures-480p') if progressive else source
  jobs.append(('direct-software-'+('progressive-' if progressive else 'interlaced-')+policy,'ffmpeg_MIM',
    ['-sagetvdirect','-sagetvencoderpolicy','software','-sagetvdeinterlace',policy,'-i',src,'-vcodec','mpeg4','-b','4000000','-acodec','aac','-t','2','-f','mpegts','-']))
for label,engine,args in jobs:
 with tempfile.TemporaryFile() as output,tempfile.TemporaryFile() as errors:
  p=subprocess.Popen(base+[runtime+engine]+args,stdin=subprocess.PIPE,stdout=output,stderr=errors)
  try:p.wait(timeout=45)
  except subprocess.TimeoutExpired:p.terminate();p.wait(timeout=10);raise
  finally:p.stdin.close()
  output.seek(0);errors.seek(0)
  row=dict(label=label,argv=args,exit=p.returncode,stderr=errors.read().decode(errors='replace')[-4000:],data=base64.b64encode(output.read()).decode())
  if engine=='ffmpeg_MIM':
   status=subprocess.run(base+[runtime+'ffmpeg_MIM','--mim-status'],capture_output=True,text=True,check=True,timeout=10)
   row['actualJob']=json.loads(status.stdout).get('lastTranscodeJob')
  results.append(row)
print(json.dumps(results))
'''
    encoded=base64.b64encode(script.encode()).decode()
    value=json.loads(C.remote(client,"python3 -c \"import base64;exec(base64.b64decode('"+encoded+"'))\""))
for row in value:
    data=base64.b64decode(row.pop('data'));assert row['exit']==0 and len(data)>20000,row
    path=OUT/(stamp+'-'+row['label']+'.ts');path.write_bytes(data)
    raw=subprocess.run([str(FF),'-v','error','-i','pipe:0','-map','0:v:0','-vf','crop=iw:48:0:8,format=gray','-frames:v','16','-f','rawvideo','pipe:1'],input=data,capture_output=True,check=True,timeout=30).stdout
    size=720*48;assert len(raw)>=size*8 and len(raw)%size==0
    ids=[];deltas=[]
    for start in range(0,len(raw),size):
        f=raw[start:start+size];even=odd=0;delta=[]
        for bit in range(8):
            x=int((bit+.5)*720/8)
            a=statistics.median(f[y*720+x] for y in range(4,44,2));b=statistics.median(f[y*720+x] for y in range(5,45,2))
            if a>128:even|=1<<bit
            if b>128:odd|=1<<bit
            delta.append(abs(a-b))
        ids.append([even,odd]);deltas.append(max(delta))
    row.update(output=str(path.relative_to(ROOT)),sha256=hashlib.sha256(data).hexdigest(),fieldIds=ids,wovenFrames=sum(a!=b for a,b in ids),medianParityDelta=statistics.median(deltas))
    woven=row['label']=='direct-software-interlaced-off'
    row['pixelPolicyPassed']=(row['wovenFrames']>=12 and row['medianParityDelta']>64) if woven else (row['wovenFrames']==0 and row['medianParityDelta']<24)
    if row['label'].startswith('direct-software-'):
        assert row['actualJob']['encoder']=='libx264' and not row['actualJob']['hardwareEncode'],row['actualJob']
report=dict(task='MIM-DEINT-001',parent='STOCK-009',server='192.168.10.225',rows=value,finalActivity=C.activity(cfg))
report['passed']=all(r['pixelPolicyPassed'] for r in value) and report['finalActivity'].get('safeToRestart') is True
target=OUT/(stamp+'-legacy-deinterlace.json');target.write_text(json.dumps(report,indent=2)+'\n')
print(json.dumps(dict(report=str(target.relative_to(ROOT)),rows=[{k:r[k] for k in ('label','exit','wovenFrames','medianParityDelta')} for r in value]),indent=2))
