"""MIM-NVENC-002 readback + explicit existing settings diagnostic on stock225.

Never resubmits an installation, changes live INI, or restarts a service.
Actual client gates remain separate from this synthetic encoder test.
"""
import argparse,hashlib,importlib.util,json,time,urllib.request
from pathlib import Path
ROOT=Path(__file__).resolve().parents[3]
p=argparse.ArgumentParser();p.add_argument('--receipt',type=Path,required=True);p.add_argument('--output',type=Path,required=True);a=p.parse_args()
spec=importlib.util.spec_from_file_location('commission',ROOT.parent.parent / 'projects/opensagetv-vibe-WebClient-Plugin/scripts/commission-mobile.py')
C=importlib.util.module_from_spec(spec);spec.loader.exec_module(C);cfg=C.configuration('ubuntu_gpu')
receipt=json.loads(a.receipt.read_text());r={'task':'MIM-NVENC-002','passed':False,'clientPlayback':False}
assert not a.output.exists();a.output.parent.mkdir(parents=True,exist_ok=True)
def core(action,**values):return C.request(cfg,'/v1/control',dict(action=action,**values),mcp=True)
def diagnostic(start=False):
    with urllib.request.urlopen(urllib.request.Request('http://192.168.10.225:31910/v1/diagnostics/bitrate-test',data=b'' if start else None),timeout=20) as reply:return json.load(reply)
try:
    assert receipt['restartSubmitted'] and receipt['job']['phase'] in ('complete','restart_required')
    r['activityBefore']=C.activity(cfg);assert r['activityBefore']['safeToRestart']
    r['installed']=core('plugin.inspect',plugin_id='SageTVFFmpegPluginLinux',refresh='true')
    assert r['installed']['installedVersion']==receipt['version']
    with C.ssh(cfg) as ssh:
        prefix='docker exec sagetvopen-sagetv-server-java11-gpu '
        runtime='/opt/sagetv/server/plugins/SageTVFFmpegPlugin/runtime/'
        actual=C.remote(ssh,prefix+'sha256sum '+runtime+'ffmpeg_MIM /opt/sagetv/server/JARs/SageTVFFmpegPlugin.jar').splitlines()
        assert actual[0].split()[0]==receipt['wrapperSha256'] and actual[1].split()[0]==receipt['jarSha256']
        r['wrapperSha256']=actual[0].split()[0];r['jarSha256']=actual[1].split()[0]
        r['runtimeVersion']=C.remote(ssh,prefix+runtime+'ffmpeg_MIM --mim-version').strip();assert '0.4.25' in r['runtimeVersion']
        before=C.remote(ssh,prefix+'sha256sum '+runtime+'ffmpeg.real '+runtime+'ffprobe '+runtime+'ffmpeg.real.ini '+runtime+'ffmpeg.real.ini.default')
        assert before==receipt['unchangedBefore']
        r['stockBefore']=C.remote(ssh,prefix+'sh -c "cd /opt/sagetv/server && sha256sum -c /usr/local/share/sagetv-stock/protected.sha256"').count(': OK');assert r['stockBefore']==20
    r['start']=diagnostic(True);assert r['start']['state']=='running' and r['start']['encoder']=='h264_nvenc'
    deadline=time.monotonic()+130
    while True:
        time.sleep(2);r['diagnostic']=diagnostic()
        if r['diagnostic']['state'] in ('PASS','FAIL'):break
        assert time.monotonic()<deadline,'Read status; never automatically start another test'
    assert r['diagnostic']['state']=='PASS',r['diagnostic']
    with C.ssh(cfg) as ssh:
        after=C.remote(ssh,prefix+'sha256sum '+runtime+'ffmpeg.real '+runtime+'ffprobe '+runtime+'ffmpeg.real.ini '+runtime+'ffmpeg.real.ini.default')
        assert after==before;r['enginesAndIniUnchanged']=True
        r['stockAfter']=C.remote(ssh,prefix+'sh -c "cd /opt/sagetv/server && sha256sum -c /usr/local/share/sagetv-stock/protected.sha256"').count(': OK');assert r['stockAfter']==20
    r['activityAfter']=C.activity(cfg);assert r['activityAfter']['safeToRestart'];r['passed']=True
except Exception as exc:r['failure']=type(exc).__name__+': '+str(exc)[:2000]
finally:a.output.write_text(json.dumps(r,indent=2)+'\n');print(json.dumps({'passed':r['passed'],'failure':r.get('failure'),'diagnostic':r.get('diagnostic'),'report':str(a.output)}),flush=True)
raise SystemExit(0 if r['passed'] else 1)
