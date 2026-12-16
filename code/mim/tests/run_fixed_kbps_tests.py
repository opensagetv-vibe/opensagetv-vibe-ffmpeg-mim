#!/usr/bin/env python3
"""Compare real negotiated legacy Fixed output with explicit bitrate units."""
import configparser, json, os, shutil, subprocess, sys, tempfile
from pathlib import Path
ROOT=Path(__file__).resolve().parents[3]
sys.path.insert(0,str(ROOT));import workspace
paths=workspace.ensure();built=paths['output']/'linux-x64'
def run(args,**kwargs):
    p=subprocess.run([str(a) for a in args],capture_output=True,timeout=30,**kwargs)
    assert p.returncode==0,p.stderr[-2500:]
    return p
with tempfile.TemporaryDirectory(prefix='fixed-kbps-',dir=paths['tmp']) as scratch:
    work=Path(scratch);wrapper=work/'ffmpeg_MIM';shutil.copy2(built/'ffmpeg_MIM',wrapper)
    engine=(built/'ffmpeg.real').resolve();probe=(built/'ffprobe').resolve();source=work/'source.ts'
    run([engine,'-hide_banner','-v','error','-f','lavfi','-i','testsrc2=size=320x180:rate=30:duration=3',
         '-f','lavfi','-i','sine=frequency=440:sample_rate=48000:duration=3','-c:v','mpeg2video',
         '-threads','1','-c:a','mp2','-b:a','128k','-f','mpegts',source])
    ini=configparser.ConfigParser(interpolation=None);ini.read(ROOT/'ffmpeg.real.ini')
    ini['general'].update(enabled='true')
    ini['paths'].update(linux_x64_ffmpeg=str(engine),linux_x64_ffprobe=str(probe))
    ini['hardware'].update(backend='software');ini['stdinctrl'].update(enabled='false',runtime_bitrate_control='false')
    ini['caption_side_channel'].update(enabled='false');ini['logging'].update(file=str(work/'wrapper.log'))
    ini['status'].update(directory=str(work/'status'))
    config=work/'test.ini'
    with config.open('w') as stream:ini.write(stream)
    env=dict(os.environ,SAGETV_FFMPEG_MIM_INI=str(config));rows=[]
    def packets(path):
        d=json.loads(run([probe,'-v','error','-show_packets','-show_data_hash','sha256','-of','json',path]).stdout)
        return [(p['codec_type'],p['data_hash']) for p in d['packets']]
    for codec in ('aac','mp2','ac3'):
        outputs=[]
        for label,video,audio in (('profile-kbps','1024','128'),
                                  ('stock-expanded-bps','1024000','128000'),
                                  ('explicit-suffix','1024k','128k')):
            command=[wrapper,'-sagetvwaitcaption','-stdinctrl','-i',source,'-c:v','mpeg4','-threads','1',
                     '-b',video,'-c:a',codec,'-ab',audio,
                     '-ac','2','-f','mpegts','pipe:1']
            p=run(command,env=env);media=work/(codec+label+'.ts');media.write_bytes(p.stdout)
            outputs.append(packets(media))
            run([engine,'-v','error','-xerror','-i',media,'-f','null','-'])
        assert outputs[0]==outputs[1]==outputs[2],codec
        assert {'audio','video'}=={kind for kind,digest in outputs[0]},codec
        rows.append(dict(audioCodec=codec,identicalPackets=len(outputs[0]),strictDecode=True))
    print(json.dumps(dict(passed=True,hardware=False,scope='negotiated Fixed kbps versus explicit units',rows=rows)))
