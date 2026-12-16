#!/usr/bin/env python3
"""Actual launcher exit-status contract with a finite synthetic child; no GPU."""
import json,os,shutil,subprocess,tempfile
from pathlib import Path
ROOT=Path(__file__).resolve().parents[3]
DATA=ROOT.parent.parent/'workspace/opensagetv-vibe-ffmpeg-mim'
def main():
    (DATA/'tmp').mkdir(parents=True,exist_ok=True)
    rows=[]
    with tempfile.TemporaryDirectory(prefix='mim-child-exit-',dir=DATA/'tmp') as temporary:
        root=Path(temporary);wrapper=root/'ffmpeg_MIM'
        shutil.copy2(DATA/'output/linux-x64/ffmpeg_MIM',wrapper)
        child=root/'ffmpeg.real'
        child.write_text('#!/usr/bin/env python3\nimport os,sys\nprint("synthetic finite child",flush=True)\nsys.exit(int(os.environ["MIM_TEST_CHILD_EXIT"]))\n')
        child.chmod(0o755);fixture=root/'input.ts';fixture.write_bytes(bytes(188))
        ini=root/'ffmpeg.real.ini'
        ini.write_text('[general]\nenabled=true\nmode=passthrough\n[stdinctrl]\nenabled=true\nruntime_bitrate_control=true\nvideorateadapt_mode=forward\n[hardware]\npreflight_hardware_encode=false\n[safety]\nclean_exit_on_ffmpeg_failure=true\n')
        cases=[('owned-direct-control',['-sagetvdirect','-stdinctrl','-i',str(fixture),'-c:v','copy','-f','mpegts','-'],False),
               ('stock-control',['-stdinctrl','-i',str(fixture),'-c:v','copy','-f','mpegts','-'],True),
               ('owned-native-rate',['-sagetvruntimebitrate','-i',str(fixture),'-c:v','h264_qsv','-b:v','2500k','-f','hls',str(root/'out.m3u8')],False),
               ('ordinary',['-i',str(fixture),'-c:v','copy','-f','mpegts','-'],False)]
        for label,arguments,contained in cases:
            for rc in (0,7,139):
                p=subprocess.Popen([str(wrapper),*arguments],env=dict(os.environ,MIM_TEST_CHILD_EXIT=str(rc)),stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True)
                try:
                    actual=p.wait(timeout=15);out=p.stdout.read();err=p.stderr.read()
                finally:
                    if p.poll() is None:p.terminate();p.wait(timeout=5)
                    p.stdin.close();p.stdout.close();p.stderr.close()
                assert 'synthetic finite child' in out,(label,actual,err)
                if label=='owned-native-rate':assert 'VIBE_RATE_CONTROL revision=1' in err,err
                expected=0 if contained else rc
                assert actual==expected,(label,rc,actual,err[-1000:])
                rows.append(dict(profile=label,syntheticChildExit=rc,wrapperExit=actual))
    print(json.dumps(dict(passed=True,syntheticChild=True,gpu=False,rows=rows)))
if __name__=='__main__':main()
