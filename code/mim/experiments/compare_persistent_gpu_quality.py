"""Authored320x180 interlaced fixture, decoded luma vs CPU bwdif reference.

Different algorithms need not be pixel-identical. Require a substantial
improvement over disabled filtering, plus independent timestamps/A53/audio.
This is a reproducible fixture oracle, not universal visual certification.
"""
import argparse,json
from pathlib import Path
from test_persistent_deinterlace import pixels
from run_persistent_seek_probe import inspect

parser=argparse.ArgumentParser()
for name in ('source','auto','off','output'):parser.add_argument('--'+name,type=Path,required=True)
args=parser.parse_args();assert not args.output.exists()
ffmpeg='/project/output/linux-x64/ffmpeg.real';ffprobe='/project/output/linux-x64/ffprobe'
reference=pixels(ffmpeg,args.source,True);frame_size=320*180*3//2
assert len(reference)==60*frame_size
report={'passed':False,'hardwareFilterRequested':True,'fixture':'authored320x180 TFF MPEG2, container-time target3s','modes':{}}
try:
 for mode,path in (('auto',args.auto),('off',args.off)):
  actual=pixels(ffmpeg,path);assert len(actual)==len(reference)
  error=sum(abs(actual[i]-reference[i]) for frame in range(60) for i in range(frame*frame_size,frame*frame_size+320*180))/(60*320*180)
  decoded=inspect(path,ffprobe,ffmpeg);assert decoded['captionOutputFrames']==60
  report['modes'][mode]={'referenceLumaMeanAbsoluteError':round(error,6),'decoded':decoded}
 auto=report['modes']['auto']['referenceLumaMeanAbsoluteError'];off=report['modes']['off']['referenceLumaMeanAbsoluteError']
 assert auto<off*.75,(auto,off)
 report['passed']=True
finally:
 args.output.parent.mkdir(parents=True,exist_ok=True);args.output.write_text(json.dumps(report,indent=2)+'\n')
print(json.dumps(report))
