#!/usr/bin/env python3
"""Owned Linux QSV budget argv guards; deterministic stand-in, not GPU proof."""
import configparser,hashlib,os,shlex,shutil,subprocess,tempfile
from pathlib import Path
root=Path(__file__).resolve().parents[3]
with tempfile.TemporaryDirectory(prefix='vibe-qsv-budget-') as scratch:
 work=Path(scratch);shutil.copy2(os.environ.get('MIM_PROBE_TEST_BINARY',root/'../../workspace/opensagetv-vibe-ffmpeg-mim/output/linux-x64/ffmpeg_MIM'),work/'ffmpeg_MIM')
 (work/'ffmpeg.real').write_text('#!/bin/sh\nprintf " V..... libx264\\n V..... h264_qsv\\n V..... h264_vaapi\\n V..... h264_nvenc\\n"\n');(work/'ffmpeg.real').chmod(0o755)
 ini=configparser.ConfigParser(interpolation=None);ini.read(root/'ffmpeg.real.ini')
 for section,values in {'general':{'enabled':'true'},'hardware':{'backend':'qsv','preflight_hardware_encode':'false'},'logging':{'file':str(work/'mim.log')},'status':{'directory':str(work/'status')},'stdinctrl':{'runtime_bitrate_control':'true'}}.items():
  for key,value in values.items():ini.set(section,key,value)
 path=work/'test.ini'
 with path.open('w') as stream:ini.write(stream)
 digest=hashlib.sha256(path.read_bytes()).hexdigest()
 def command(flags,codec='mpeg4',backend=None):
  args=[str(work/'ffmpeg_MIM'),'--mim-dry-run',*flags,'-ss','42','-i','fixture.ts','-c:v',codec,'-b:v','550k','-f','mpegts','-']
  if backend:args+=['-sagetvhardwarebackend',backend]
  p=subprocess.run(args,env=dict(os.environ,SAGETV_FFMPEG_MIM_INI=str(path)),capture_output=True,text=True,check=True,timeout=15)
  return shlex.split(p.stdout.strip().splitlines()[-1])
 def value(args,key):return args[args.index(key)+1]
 owned=command(['-sagetvdirect'],backend='qsv')
 assert value(owned,'-bitrate_limit')=='0' and value(owned,'-maxrate')=='550k' and value(owned,'-bufsize')=='1100k',owned
 assert value(owned,'-bf')=='0' and value(owned,'-async_depth')=='1'
 assert '-sagetvdirect' not in owned and value(owned,'-ss')=='42'
 legacy=command(['-stdinctrl'])
 assert '-bitrate_limit' not in legacy and value(legacy,'-maxrate')=='825k',legacy
 for backend in ('nvenc','vaapi'):
  other=command(['-sagetvdirect'],backend=backend)
  assert '-bitrate_limit' not in other and value(other,'-maxrate')=='825k',other
 copy=command(['-sagetvdirect'],'copy');assert '-bitrate_limit' not in copy,copy
 runtime=command(['-sagetvdirect','-stdinctrl','-sagetvruntimebitrate'],backend='qsv')
 assert value(runtime,'-bitrate_limit')=='0' and value(runtime,'-bufsize')=='550k',runtime
 native=command(['-stdinctrl','-sagetvruntimebitrate'],'h264_qsv')
 assert value(native,'-bitrate_limit')=='0' and value(native,'-bufsize')=='550k',native
 assert hashlib.sha256(path.read_bytes()).hexdigest()==digest
print('PASS QSV budget owned/legacy/other-vendor/Copy/native-runtime/seek/private-INI guards')
