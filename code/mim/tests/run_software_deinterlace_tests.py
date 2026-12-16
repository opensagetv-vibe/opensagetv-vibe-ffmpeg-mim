#!/usr/bin/env python3
"""MIM-DEINT-001 exact argv policy guards; fake encoders are not GPU proof."""
import configparser, hashlib, os, shlex, shutil, subprocess, tempfile
from pathlib import Path

root=Path(__file__).resolve().parents[3]
with tempfile.TemporaryDirectory(prefix='vibe-sw-deint-') as scratch:
    work=Path(scratch)
    shutil.copy2(Path(os.environ.get('MIM_PROBE_TEST_BINARY',root/'../../workspace/opensagetv-vibe-ffmpeg-mim/output/linux-x64/ffmpeg_MIM')),work/'ffmpeg_MIM')
    real=work/'ffmpeg.real'
    real.write_text('#!/bin/sh\nprintf " V..... libx264\\n V..... h264_nvenc\\n"\n')
    real.chmod(0o755)
    ini=configparser.ConfigParser(interpolation=None);ini.read(root/'ffmpeg.real.ini')
    for section,values in {'general':{'enabled':'true'},'hardware':{'preflight_hardware_encode':'false','hardware_decode':'false','direct_hardware_decode':'false'},'logging':{'file':str(work/'mim.log')},'status':{'directory':str(work/'status')}}.items():
        for key,value in values.items():ini.set(section,key,value)
    path=work/'test.ini';rows=0
    def run(argv):
        with path.open('w') as stream:ini.write(stream)
        before=hashlib.sha256(path.read_bytes()).hexdigest()
        p=subprocess.run([str(work/'ffmpeg_MIM'),'--mim-dry-run']+argv,env=dict(os.environ,SAGETV_FFMPEG_MIM_INI=str(path)),capture_output=True,text=True,timeout=15)
        assert p.returncode==0,(p.returncode,p.stderr)
        assert hashlib.sha256(path.read_bytes()).hexdigest()==before
        return shlex.split(p.stdout.splitlines()[-1])
    for backend in ('nvenc','software'):
        ini.set('hardware','backend',backend)
        for scope in ('legacy','direct'):
            for policy in ('auto','on','off'):
                ini.set('filters','deinterlace',policy)
                for scaled in (False,True):
                    args=['-stdinctrl','-i','fixture.ts','-vcodec','mpeg4','-f','mpegts']
                    if scope=='direct':args+=['-sagetvdirect','-sagetvdeinterlace',policy]
                    else:args+=['-deinterlace']
                    if scaled:args+=['-s','640x360']
                    argv=run(args+['-'])
                    assert '-deinterlace' not in argv and '-sagetvdeinterlace' not in argv
                    assert argv[argv.index('-c:v')+1]==('h264_nvenc' if backend=='nvenc' else 'libx264')
                    if policy=='off':assert '-vf' not in argv
                    else:
                        vf=argv[argv.index('-vf')+1]
                        assert 'yadif' in vf,(scope,backend,policy,argv)
                        assert ('scale=w=640:h=360' in vf)==scaled
                        if scaled:assert '-s' not in argv
                    explicit=run(args+['-vf','hflip','-'])
                    assert explicit[explicit.index('-vf')+1]=='hflip'
                    rows+=2
    # Custom authoritative templates and their opt-out are preserved.
    ini.set('filters','deinterlace','auto');ini.set('filters','software_no_scale','bwdif=deint=interlaced')
    args=['-stdinctrl','-i','fixture.ts','-vcodec','mpeg4','-f','mpegts','-']
    argv=run(args);assert argv[argv.index('-vf')+1]=='bwdif=deint=interlaced';rows+=1
    ini.set('filters','software_no_scale','');assert '-vf' not in run(args);rows+=1
    # The configured owned-decode preference is not an actual hardware decoder
    # for the software backend. Its default True must not suppress filtering.
    ini.set('hardware','direct_hardware_decode','true')
    ini.set('filters','software_no_scale','yadif=deint=interlaced')
    argv=run(['-sagetvdirect','-sagetvdeinterlace','on']+args)
    assert argv[argv.index('-vf')+1]=='yadif=deint=interlaced';rows+=1
    for args in (['-stdinctrl','-i','fixture.ts','-vcodec','copy','-f','mpegts','-'],['-i','fixture.ts','-c:v','libx264','-f','mpegts','-']):
        assert '-vf' not in run(args);rows+=1
print('PASS mapped CPU-frame deinterlace/Off/scale/caller/Copy/native/INI guards:',rows)
