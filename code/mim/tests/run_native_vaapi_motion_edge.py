"""External moving-edge output oracle; requires an idle, explicitly owned GPU.

No installation or playback control. Writes only a newly created output folder.
The woven negative distinguishes real comb removal from static image detail.
"""
import argparse,hashlib,json,statistics,subprocess
from pathlib import Path


def measure(raw):
    size=640*360
    assert len(raw)==16*size, 'Expected16 complete640x360 gray frames'
    offsets=[];positions=[]
    for at in range(0,len(raw),size):
        frame=raw[at:at+size];adjusted=[[],[]];edges=[]
        for y in range(40,320):
            scan=frame[y*640:(y+1)*640]
            x=next((i for i,v in enumerate(scan) if v<128),None)
            assert x is not None and 50<x<580,'Wrong/blank moving-edge fixture'
            adjusted[y%2].append(x-.5*y);edges.append(x)
        offsets.append(statistics.median(adjusted[1])-statistics.median(adjusted[0]))
        positions.append(statistics.median(edges))
    return dict(medianAbsoluteParityOffsetPx=statistics.median(abs(v) for v in offsets),
                uniqueEdgePositions=len(set(positions)),parityOffsetsPx=offsets,
                sha256=hashlib.sha256(raw).hexdigest())


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--ffmpeg',required=True);p.add_argument('--device',required=True)
    p.add_argument('--output',type=Path,required=True);a=p.parse_args()
    assert a.device.startswith('/dev/dri/renderD') and Path(a.device).is_char_device()
    a.output.mkdir(parents=True,exist_ok=False)
    report=dict(passed=False,device=a.device,engineSha256=hashlib.file_digest(open(a.ffmpeg,'rb'),'sha256').hexdigest(),rows=[])
    base=[a.ffmpeg,'-hide_banner','-loglevel','error','-nostdin']
    def run(args):
        job=subprocess.run(base+args,stdout=subprocess.PIPE,stderr=subprocess.PIPE,timeout=60)
        assert job.returncode==0,(job.returncode,job.stderr.decode(errors='replace')[-2000:])
        return job.stdout
    def save():
        (a.output/'result.json').write_text(json.dumps(report,indent=2)+'\n')
    pattern="nullsrc=size=640x360:rate=60,geq=lum='if(lt(X,80+2*N+Y/2),235,16)':cb=128:cr=128"
    interlaced=a.output/'moving-edge-tff.mkv';progressive=a.output/'moving-edge-progressive.mkv'
    for path,filters in ((interlaced,'tinterlace=mode=interleave_top,setfield=tff'),(progressive,'setfield=prog')):
        run(['-f','lavfi','-i',pattern,'-vf',filters,'-frames:v','60','-an','-c:v','mpeg2video','-flags','+ilme+ildct' if path==interlaced else '-ilme-ildct','-q:v','2','-bf','0','-g','15',str(path)])
    hardware=['-vaapi_device',a.device,'-hwaccel','vaapi','-hwaccel_output_format','vaapi','-hwaccel_device',a.device]
    rows=[('progressive-control',[],progressive,'null',None,False),
          ('woven-off-control',[],interlaced,'null',None,True)]
    rows += [('cpu-'+f,[],interlaced,f+'=mode=send_frame:parity=auto:deint=all',None,False) for f in ('yadif','bwdif')]
    rows += [('gpu-'+name,hardware,interlaced,filters,'h264_vaapi',woven) for name,filters,woven in (
        ('auto','deinterlace_vaapi=auto=1',False),('on','deinterlace_vaapi=auto=0',False),('off','null',True))]
    rows += [('gpu-download-'+f,hardware,interlaced,'hwdownload,format=nv12,'+f+'=mode=send_frame:parity=auto:deint=all,format=nv12,hwupload','h264_vaapi',False) for f in ('yadif','bwdif')]
    rows += [('gpu-hevc-auto',hardware,interlaced,'deinterlace_vaapi=auto=1','hevc_vaapi',False)]
    try:
        for name,options,source,filters,codec,woven in rows:
            row=dict(name=name,codec=codec,filter=filters,expectedWoven=woven,passed=False);report['rows'].append(row);save()
            args=options+['-i',str(source),'-map','0:v:0','-vf',filters]
            if codec:
                encoded=a.output/(name+'.ts')
                run(args+['-frames:v','16','-fps_mode','passthrough','-an','-c:v',codec,'-b:v','2000k','-bf','0','-f','mpegts',str(encoded)])
                raw=run(['-xerror','-err_detect','explode','-i',str(encoded),'-vf','format=gray','-frames:v','16','-fps_mode','passthrough','-an','-f','rawvideo','pipe:1'])
            else:
                raw=run(args[:-1]+[filters+',format=gray','-frames:v','16','-fps_mode','passthrough','-an','-f','rawvideo','pipe:1'])
            row.update(measure(raw))
            row['passed']=row['uniqueEdgePositions']>=4 and (row['medianAbsoluteParityOffsetPx']>=1.75 if woven else row['medianAbsoluteParityOffsetPx']<=.75)
            save();print(json.dumps(row),flush=True)
        report['passed']=all(v['passed'] for v in report['rows']);save()
        assert report['passed'],'Inspect original motion-edge result; do not relabel filtered output'
    except BaseException as error:
        report['error']=str(error)[:2200];save();raise
    print('RESULT '+str(a.output/'result.json'))


if __name__=='__main__':main()
