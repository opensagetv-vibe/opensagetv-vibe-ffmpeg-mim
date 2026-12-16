"""Bounded installed stock-active-file NVENC filter check; no tuner/Core edits.

Run on the commissioned native Windows tooling host. Feed a uniquely owned
container temporary file in chunks while the installed wrapper consumes it.
The existing stock -activefile/-stdinctrl contract is used, not a new API.
"""
import base64,hashlib,importlib.util,json,statistics,subprocess,time
from pathlib import Path
ROOT=Path(__file__).resolve().parents[5]
spec=importlib.util.spec_from_file_location('commission',ROOT/'projects/opensagetv-vibe-WebClient-Plugin/scripts/commission-mobile.py')
C=importlib.util.module_from_spec(spec);spec.loader.exec_module(C);cfg=C.configuration('ubuntu_gpu')
assert C.activity(cfg).get('safeToRestart') is True,'Preserve recordings/clients'
OUT=ROOT/'../../workspace/opensagetv-vibe-ffmpeg-mim/output/opensagetv-vibe-ffmpeg-mim/active/MIM-DEINT-001';OUT.mkdir(parents=True,exist_ok=True)
stamp=time.strftime('%Y%m%dT%H%M%SZ',time.gmtime())
inner=r'''
import base64,json,re,subprocess,tempfile,threading,time
base=['docker','exec','-i','sagetvopen-sagetv-server-java11-gpu']
runtime='/opt/sagetv/server/plugins/SageTVFFmpegPlugin/runtime/'
source='/var/media/OpenSageTV_Vibe_Tests/VibeFields-480i-TFF-MPEG2-AC3.ts'
owned=subprocess.run(base+['mktemp','-d','/tmp/vibe-active-deint-XXXXXX'],capture_output=True,text=True,check=True,timeout=10).stdout.strip()
assert re.fullmatch(r'/tmp/vibe-active-deint-[A-Za-z0-9]+',owned)
path=owned+'/growing.ts';initial=188*16
data=subprocess.run(base+['cat',source],capture_output=True,check=True,timeout=10).stdout
subprocess.run(base+['sh','-c','cat > '+path],input=data[:initial],check=True,timeout=10)
stop=threading.Event();chunks=[];first={};output=[];start=time.monotonic();writer=reader=p=None
append=subprocess.Popen(base+['sh','-c','cat >> '+path],stdin=subprocess.PIPE,stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL)
try:
 args=base+[runtime+'ffmpeg_MIM','-stdinctrl','-activefile','-v','3','-y','-threads','2','-sn','-vsync','0','-async','1','-i',path,'-threads','7','-f','mpegts','-vcodec','mpeg4','-b','4000000','-r','29.97','-s','720x480','-g','300','-bf','0','-acodec','aac','-ab','128000','-ar','48000','-ac','2','-packetsize','1024','-aspect','16:9','-deinterlace','-muxrate','2000000','-maxrate','4000000','-bufsize','4000000','-map','0:0','-map','0:1','-t','2','-']
 def feed():
  position=initial
  while position<len(data) and not stop.wait(.1):
   part=data[position:position+188*256];append.stdin.write(part);append.stdin.flush();position+=len(part);chunks.append(position)
 def collect(pipe):
  while True:
   part=pipe.read(188*64)
   if not part:return
   if not first:first.update(seconds=time.monotonic()-start,inputBytes=int(subprocess.run(base+['stat','-c','%s',path],capture_output=True,text=True,check=True,timeout=10).stdout),chunks=len(chunks))
   output.append(part)
 with tempfile.TemporaryFile() as errors:
  p=subprocess.Popen(args,stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=errors)
  writer=threading.Thread(target=feed);reader=threading.Thread(target=collect,args=(p.stdout,));writer.start();reader.start()
  try:
   p.wait(timeout=40)
  except subprocess.TimeoutExpired:
   # Terminating the host docker-exec client does not prove its container
   # encoder stopped. Use the installed wrapper's own stdinctrl STOP once.
   p.stdin.write(b'STOP\n');p.stdin.flush();p.wait(timeout=10)
   raise
  finally:
   stop.set();writer.join(timeout=3);p.stdin.close();reader.join(timeout=3)
   if p.poll() is not None:p.stdout.close()
  errors.seek(0);stderr=errors.read().decode(errors='replace')[-4000:]
  status=json.loads(subprocess.run(base+[runtime+'ffmpeg_MIM','--mim-status'],capture_output=True,text=True,check=True,timeout=10).stdout)
  final=int(subprocess.run(base+['stat','-c','%s',path],capture_output=True,text=True,check=True,timeout=10).stdout)
  print(json.dumps(dict(exit=p.returncode,argv=args,firstOutput=first,initialBytes=initial,finalBytes=final,chunks=len(chunks),stderr=stderr,job=status.get('lastTranscodeJob'),data=base64.b64encode(b''.join(output)).decode())))
finally:
 stop.set()
 if writer:writer.join(timeout=3)
 append.stdin.close();append.wait(timeout=10)
 if p is not None and p.poll() is None:raise RuntimeError('Owned encoder did not stop; preserve input at '+owned)
 subprocess.run(base+['rm','--',path],check=True,timeout=10)
 subprocess.run(base+['rmdir','--',owned],check=True,timeout=10)
'''
with C.ssh(cfg) as ssh:
    processes=C.remote(ssh,'docker exec sagetvopen-sagetv-server-java11-gpu ps -eo pid,args')
    assert not any('ffmpeg.real ' in line and ' -i ' in line for line in processes.splitlines())
    encoded=base64.b64encode(inner.encode()).decode()
    result=json.loads(C.remote(ssh,"python3 -c \"import base64;exec(base64.b64decode('"+encoded+"'))\""))
data=base64.b64decode(result.pop('data'));assert result['exit']==0 and len(data)>20000,result
assert result['firstOutput']['chunks']>0 and result['firstOutput']['inputBytes']>result['initialBytes']
assert result['job']['activeFile'] and result['job']['hardwareEncode'] and result['job']['encoder']=='h264_nvenc'
assert result['job']['hardwareDecode'] is False,'This gate specifically owns the changed CPU-decoded active-file branch'
capture=OUT/(stamp+'-active-legacy-deinterlace.ts');capture.write_bytes(data)
ff=ROOT/'projects/opensagetv-vibe-ffmpeg-mim/output/windows-x64/ffmpeg.real.exe'
raw=subprocess.run([str(ff),'-v','error','-i',str(capture),'-map','0:v:0','-vf','crop=iw:48:0:8,format=gray','-frames:v','16','-f','rawvideo','pipe:1'],capture_output=True,check=True,timeout=30).stdout
size=720*48;assert len(raw)>=size*8 and len(raw)%size==0
pairs=[]
for offset in range(0,len(raw),size):
    image=raw[offset:offset+size];pair=[]
    for parity in (0,1):
        number=0
        for bit in range(8):
            x=int((bit+.5)*720/8)
            if statistics.median(image[y*720+x] for y in range(4+parity,44+parity,2))>128:number|=1<<bit
        pair.append(number)
    pairs.append(pair)
result.update(task='MIM-DEINT-001',parent='STOCK-009',capture=str(capture.relative_to(ROOT)),captureSha256=hashlib.sha256(data).hexdigest(),fieldIds=pairs,wovenFrames=sum(a!=b for a,b in pairs),remoteTemporaryCleanupVerified=True,finalActivity=C.activity(cfg))
result['passed']=result['wovenFrames']==0 and result['finalActivity'].get('safeToRestart') is True
target=OUT/(stamp+'-active-legacy-deinterlace.json');target.write_text(json.dumps(result,indent=2)+'\n')
print(json.dumps(dict(passed=result['passed'],report=str(target.relative_to(ROOT)),firstOutput=result['firstOutput'],chunks=result['chunks'],wovenFrames=result['wovenFrames'],job=result['job']),indent=2))
raise SystemExit(0 if result['passed'] else 1)
