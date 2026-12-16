"""Run owned external growing/load worker on225 and preserve exact evidence."""
import argparse
import hashlib
import importlib.util
import json
from pathlib import Path
import re
import shlex
import time

p=argparse.ArgumentParser();p.add_argument('--case',choices=('growing','load'),required=True)
a=p.parse_args();root=Path(__file__).resolve().parents[3]
web=root.parent/'opensagetv-vibe-WebClient-Plugin'
if not web.is_dir():web=Path('/workspace/web-client-plugin')
spec=importlib.util.spec_from_file_location('c',web/'scripts/commission-mobile.py')
C=importlib.util.module_from_spec(spec);spec.loader.exec_module(C);cfg=C.configuration('ubuntu_gpu')
out=(root.parent.parent / 'workspace/opensagetv-vibe-ffmpeg-mim/tmp/active/MIM-NVENC-003');out.mkdir(parents=True,exist_ok=True)
stamp=time.strftime('%Y%m%dT%H%M%SZ',time.gmtime())
result={'case':a.case,'passed':False}
worker=Path(__file__).with_name('nvenc_extended_worker.py').read_text()
with C.ssh(cfg) as ssh:
    assert C.activity(cfg)['safeToRestart'],'Preserve unrelated playback/recordings'
    prefix='docker exec -w /opt/sagetv/server '+shlex.quote(cfg['unraid_container_name'])+' '
    protected='sha256sum -c /usr/local/share/sagetv-stock/protected.sha256'
    assert C.remote(ssh,prefix+protected).count(': OK')==20
    runtime='/opt/sagetv/server/plugins/SageTVFFmpegPlugin/runtime/'
    hashes='sha256sum '+' '.join(runtime+v for v in ('ffmpeg_MIM','ffmpeg.real','ffprobe','ffmpeg.real.ini','ffmpeg.real.ini.default'))
    before=C.remote(ssh,prefix+hashes)
    assert not json.loads(C.remote(ssh,prefix+runtime+'ffmpeg_MIM --mim-status')).get('activeJobs')
    stdin,stdout,stderr=ssh.exec_command('python3 - --case '+a.case,timeout=180)
    stdin.write(worker);stdin.flush();stdin.channel.shutdown_write()
    data=stdout.read().decode();error=stderr.read().decode()
    code=stdout.channel.recv_exit_status()
    if code or not data.strip():raise RuntimeError('Worker failed '+str(code)+': '+error[-1500:])
    result=json.loads(data)
    result['workerSha256']=hashlib.sha256(worker.encode()).hexdigest()
    result['workerStderr']=error[-1500:]
    scratch=result['scratch'];assert re.fullmatch(r'/tmp/vibe-nvenc003-[A-Za-z0-9]{8}',scratch)
    archive=out/(stamp+'-'+a.case+'-capture.tar.gz')
    _,stream,errors=ssh.exec_command(prefix+'tar -C '+shlex.quote(scratch)+' -czf - .',timeout=60)
    with archive.open('wb') as f:
        while True:
            block=stream.read(65536)
            if not block:break
            f.write(block)
    assert stream.channel.recv_exit_status()==0,errors.read().decode()[-1000:]
    result['captureSha256']=hashlib.sha256(archive.read_bytes()).hexdigest()
    # Only this mktemp scratch, after every exact child is reaped and archived.
    if not result['cleanupErrors']:
        C.remote(ssh,prefix+'rm -r -- '+shlex.quote(scratch));result['remoteScratchRemoved']=True
    result['protectedStockFiles']=C.remote(ssh,prefix+protected).count(': OK')
    result['runtimeAndIniUnchanged']=C.remote(ssh,prefix+hashes)==before
    result['finalActivity']=C.activity(cfg)
    assert result['protectedStockFiles']==20 and result['runtimeAndIniUnchanged']
target=out/(stamp+'-'+a.case+'.json');target.write_text(json.dumps(result,indent=2)+'\n')
print(json.dumps({'passed':result['passed'],'case':a.case,'failure':result.get('failure'),'report':str(target)}),flush=True)
raise SystemExit(0 if result['passed'] else 1)
