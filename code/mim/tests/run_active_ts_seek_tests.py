"""Actual wrapper argv/refusal integration; fake probes are not media proof."""
import configparser,json,os,shutil,subprocess,tempfile
from pathlib import Path
root=Path(__file__).resolve().parents[3]
with tempfile.TemporaryDirectory(prefix='mim-active-seek-') as temporary:
    work=Path(temporary);binary=work/'ffmpeg_MIM';shutil.copy2(Path(os.environ.get('MIM_PROBE_TEST_BINARY',root/'../../workspace/opensagetv-vibe-ffmpeg-mim/output/linux-x64/ffmpeg_MIM')),binary)
    source=work/'input.ts';source.write_bytes(bytes(4000000))
    engine=work/'ffmpeg.real';engine.write_text('#!/usr/bin/python3\nimport json,sys\nprint(json.dumps(sys.argv[1:]))\n');engine.chmod(0o755)
    probe=work/'ffprobe'
    good='''#!/usr/bin/python3
import sys
if '-skip_initial_bytes' in sys.argv:print('start_time=119.456')
else:print('pts_time=119.7|pos=2068000|flags=K_\\nstart_time=0.032')
'''
    probe.write_text(good);probe.chmod(0o755)
    ini=configparser.ConfigParser(interpolation=None)
    ini.read_dict({'general':{'enabled':'true','mode':'passthrough','default_sagetv_action':'passthrough'},'paths':{'linux_x64_ffmpeg':str(engine),'linux_x64_ffprobe':str(probe)},'active_file':{'enabled':'true','strategy':'stock_follow','video_ready_gate':'false'},'logging':{'file':str(work/'mim.log')},'status':{'directory':str(work/'status')}})
    config=work/'config.ini'
    with config.open('w') as f:ini.write(f)
    env=dict(os.environ,SAGETV_FFMPEG_MIM_INI=str(config))
    def run(target,active=True):
        return subprocess.run([str(binary),'-nostdin',*(['-activefile'] if active else []),'-ss',str(target),'-i',str(source),'-f','null','-'],env=env,capture_output=True,text=True,timeout=10)
    for target in (0,2,120):
        p=run(target);assert p.returncode==0,(p.returncode,p.stderr)
        args=json.loads(p.stdout.strip().splitlines()[-1]);i=args.index('-i')
        assert args[args.index('-follow')+1]=='1'
        if target==0:assert '-ss' in args[:i] and '-skip_initial_bytes' not in args
        else:
            assert '-ss' not in args[:i] and 0<float(args[args.index('-ss')+1])<=8
            if target==120:assert args[args.index('-skip_initial_bytes')+1]==str(2068000-188*512)
    p=run(120,False);assert p.returncode==0
    args=json.loads(p.stdout.strip().splitlines()[-1]);assert '-follow' not in args and '-skip_initial_bytes' not in args and args[args.index('-ss')+1]=='120'
    probe.write_text('#!/bin/sh\nprintf "start_time=N/A\\n"\n');probe.chmod(0o755)
    p=run(120);assert p.returncode==78 and 'active_file_seek_unavailable' in p.stderr and not p.stdout
    probe.write_text('#!/bin/sh\nexit 17\n');probe.chmod(0o755)
    p=run(120);assert p.returncode==78 and 'active_file_seek_unavailable' in p.stderr and not p.stdout
print('PASS6 actual-wrapper active positive/short/zero/completed/malformed/probe-failure cases; no GPU claim')
