#!/usr/bin/env python3
"""Process-level obsolete-Push tests; fake encoder, NOT hardware latency proof."""
import json
import os
from pathlib import Path
import shutil
import signal
import subprocess
import tempfile
import time

ROOT=Path(__file__).resolve().parents[3]
BINARY=Path(os.environ.get('MIM_PROBE_TEST_BINARY',str(ROOT/'../../workspace/opensagetv-vibe-ffmpeg-mim/output/linux-x64/ffmpeg_MIM')))
CHILD='''#!/usr/bin/env python3
import json,os,signal,subprocess,sys,time
from pathlib import Path
if '-encoders' in sys.argv:
 print(' V....D h264_qsv\\n V..... libx264');sys.exit(0)
root=Path(os.environ['FAST_STOP_CASE'])
(root/'argv.json').write_text(json.dumps(sys.argv[1:]))
(root/'pid').write_text(str(os.getpid()))
def terminate(signum,frame):
 (root/'term').write_text('graceful')
 time.sleep(1.2);sys.exit(0)
signal.signal(signal.SIGTERM,terminate)
descendant=subprocess.Popen([sys.executable,'-c','import signal,time; signal.signal(signal.SIGTERM,lambda s,f:exit(0)); time.sleep(60)'])
(root/'descendant.pid').write_text(str(descendant.pid))
(root/'ready').touch()
while True:time.sleep(.05)
'''


def main():
    with tempfile.TemporaryDirectory(prefix='vibe-fast-push-stop-') as temporary:
        root=Path(temporary);shutil.copy2(BINARY,root/'ffmpeg_MIM')
        (root/'ffmpeg.real').write_text(CHILD);(root/'ffmpeg.real').chmod(0o755)
        fixture=root/'input.ts';fixture.write_bytes(bytes(188))
        cases=[('ordinary-signal',False,[],False,'signal'),
               ('fast-signal',True,[],True,'signal'),('fast-eof',True,[],True,'eof'),
               ('active-excluded',True,['-activefile'],False,'signal'),
               ('direct-excluded',True,['-sagetvdirect'],False,'signal'),
               ('disc-excluded',True,['-sagetvdiscstream'],False,'signal'),
               ('file-output-excluded',True,[],False,'file'),
               ('directory-input-excluded',True,[],False,'directory')]
        rows=[]
        for name,hint,flags,fast,action in cases:
            case=root/name;case.mkdir()
            ini=case/'test.ini'
            ini.write_text('[general]\nenabled=true\n[hardware]\nbackend=qsv\npreflight_hardware_encode=false\n'
                           '[logging]\nfile='+str(case/'mim.log')+'\n[status]\ndirectory='+str(case/'status')+'\n'
                           '[active_file]\nwait_for_video=false\n')
            command=[str(root/'ffmpeg_MIM'),'-stdinctrl']+flags+(['-sagetvpushfaststop'] if hint else [])+[
                '-i',str(case if action=='directory' else fixture),'-vcodec','mpeg4','-b','4000000','-f','mpegts',str(case/'conversion.ts') if action=='file' else '-']
            process=subprocess.Popen(command,stdin=subprocess.PIPE,stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL,
                env=dict(os.environ,FAST_STOP_CASE=str(case),SAGETV_FFMPEG_MIM_INI=str(ini)))
            unrelated=subprocess.Popen(['sleep','60'])
            try:
                deadline=time.monotonic()+8
                while not (case/'ready').exists():
                    assert process.poll() is None,'Child failed before readiness'
                    assert time.monotonic()<deadline,'Bounded readiness failed'
                    time.sleep(.01)
                assert '-sagetvpushfaststop' not in json.loads((case/'argv.json').read_text()),'Private flag leaked to FFmpeg'
                started=time.monotonic()
                if action=='eof':process.stdin.close()
                else:process.send_signal(signal.SIGTERM)
                assert process.wait(timeout=5)==0
                duration=time.monotonic()-started
                if fast:
                    assert duration<.8,(name,duration)
                    assert not (case/'term').exists(),'Fast abandoned output was gracefully drained'
                else:
                    assert duration>=1.1,(name,duration)
                    assert (case/'term').exists(),'Non-Push shutdown lost graceful handling'
                pid=int((case/'pid').read_text())
                try:os.kill(pid,0)
                except ProcessLookupError:pass
                else:raise AssertionError('Owned child was not reaped')
                descendant=int((case/'descendant.pid').read_text())
                deadline=time.monotonic()+2
                while Path('/proc/'+str(descendant)+'/stat').exists():
                    # A killed orphan can briefly await init reaping; it must
                    # not remain runnable or hold either media pipe open.
                    state=Path('/proc/'+str(descendant)+'/stat').read_text().split()[2]
                    if state=='Z':break
                    assert time.monotonic()<deadline,'Owned descendant still running'
                    time.sleep(.01)
                assert unrelated.poll() is None,'Unrelated process was signalled'
                rows.append({'case':name,'elapsedMs':round(duration*1000),'fast':fast})
            finally:
                if process.poll() is None:process.terminate();process.wait(timeout=5)
                if not process.stdin.closed:process.stdin.close()
                unrelated.terminate();unrelated.wait(timeout=5)
        print(json.dumps({'passed':True,'hardware':False,'rows':rows}))


if __name__=='__main__':main()
