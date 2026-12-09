"""Two explicit isolated real-GPU actors under one idle-guarded qualification."""
import argparse,hashlib,importlib.util,json,subprocess,sys,time
from pathlib import Path
from test_persistent_stream_worker import fixture

parser=argparse.ArgumentParser();parser.add_argument('--binary',type=Path,required=True);parser.add_argument('--output',type=Path,required=True);args=parser.parse_args()
assert not args.output.exists();args.output.mkdir(parents=True)
root=Path(__file__).resolve().parents[3]
sources=[args.output/'independent-gop15.ts',args.output/'independent-gop60.ts']
for source,gop in zip(sources,(15,60)):fixture(source,'/project/output/linux-x64/ffmpeg.real',interlaced=True,gop=gop)
assert hashlib.sha256(sources[0].read_bytes()).digest()!=hashlib.sha256(sources[1].read_bytes()).digest()
spec=importlib.util.spec_from_file_location('commission','/workspace/web-client-plugin/scripts/commission-mobile.py');c=importlib.util.module_from_spec(spec);spec.loader.exec_module(c);cfg=c.configuration()
report={'passed':False,'productionIntegrated':False,'scope':'two concurrent QSV decode/VPP/encode workers, independent uploaded sources, selected AAC and A53'}
actors=[]
try:
 report['activityBefore']=c.activity(cfg);assert report['activityBefore'].get('safeToRestart') is True
 for index,source in enumerate(sources):
  output=args.output/f'actor-{index+1}'
  command=[sys.executable,str(Path(__file__).with_name('run_stock232_stream_worker.py')),'--binary',str(args.binary.resolve()),'--keyframes','--gpu','--fixture-file',str(source),'--targets','0,8,3','--output',str(output)]
  actors.append((subprocess.Popen(command,stdout=(args.output/f'actor-{index+1}-stdout.log').open('wb'),stderr=(args.output/f'actor-{index+1}-stderr.log').open('wb')),output))
 for process,output in actors:assert process.wait(timeout=180)==0,output
 reports=[json.loads((output/'REPORT.json').read_text()) for _,output in actors]
 assert all(value['passed'] and value['ownedWorkersRemaining']==[] and value['stockAfter']==20 for value in reports)
 a,b=[value['selections'][0] for value in reports]
 assert a['sourcePath']!=b['sourcePath'] and a['ready']['pid']!=b['ready']['pid']
 overlap=min(a['workerFinishedWallMs'],b['workerFinishedWallMs'])-max(a['workerReadyWallMs'],b['workerReadyWallMs'])
 assert overlap>100,'Actual hardware worker lifetimes did not overlap'
 report['overlapMs']=overlap
 report['actors']=[{'fixtureSha256':value['fixtureSha256'],'selections':value['selections'],'ownedWorkersRemaining':value['ownedWorkersRemaining']} for value in reports]
 report['activityAfter']=c.activity(cfg);assert report['activityAfter'].get('safeToRestart') is True
 report['passed']=True
finally:
 for process,_ in actors:
  if process.poll() is None:process.terminate();process.wait(timeout=35)
 (args.output/'REPORT.json').write_text(json.dumps(report,indent=2)+'\n')
print(json.dumps({'passed':True,'actualGpuLifetimeOverlapMs':overlap,'independentSources':2}))
