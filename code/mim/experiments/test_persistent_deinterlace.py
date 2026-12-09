"""Independent pixel oracle for experimental CPU bwdif, not GPU certification."""
import argparse,json,subprocess,threading
from pathlib import Path
from test_persistent_stream_worker import fixture,line,listener,receive
from run_persistent_seek_probe import inspect


def pixels(ffmpeg,path,filtered=False,target=3):
    # Keep source timestamps: FFmpeg's ordinary input sanitization can rebase
    # video differently from the container's earlier audio start. The worker
    # seeks on the container clock, not the first video frame's private origin.
    if filtered:
        ffprobe=str(Path(ffmpeg).with_name('ffprobe'))
        start=float(subprocess.check_output([ffprobe,'-v','error','-show_entries','format=start_time','-of','default=nw=1:nk=1',str(path)],timeout=10))
        filters=f'bwdif=mode=send_frame:parity=auto:deint=interlaced,trim=start={start+target},setpts=PTS-STARTPTS'
    else:filters='null'
    return subprocess.check_output([ffmpeg,'-v','error','-copyts','-i',str(path),'-map','0:v:0','-vf',filters,'-frames:v','60','-fps_mode','passthrough','-pix_fmt','yuv420p','-f','rawvideo','pipe:1'],timeout=30)


def main():
    parser=argparse.ArgumentParser();parser.add_argument('--binary',type=Path,required=True);parser.add_argument('--output',type=Path,required=True);parser.add_argument('--keyframes',action='store_true');args=parser.parse_args()
    assert not args.output.exists();args.output.mkdir(parents=True)
    ffmpeg='/project/output/linux-x64/ffmpeg.real';ffprobe='/project/output/linux-x64/ffprobe'
    source=args.output/'interlaced.ts';report={'passed':False,'hardwareDecode':False,'hardwareFilter':False,'productionIntegrated':False}
    try:
        fixture(source,ffmpeg,interlaced=True)
        streams=json.loads(subprocess.check_output([ffprobe,'-v','error','-show_streams','-of','json',str(source)],timeout=10))['streams']
        video=next(stream for stream in streams if stream['codec_type']=='video')
        assert video['field_order'] in ('tt','tb','bb','bt'),video
        report['sourceFieldOrder']=video['field_order'];references={target:pixels(ffmpeg,source,True,target) for target in (0,8,3)}
        frame_size=320*180*3//2;assert all(len(reference)==60*frame_size for reference in references.values())
        report['modes']={}
        for mode in ('auto','off'):
            process=subprocess.Popen([str(args.binary.resolve()),str(source.resolve()),'libx264','1','4000',mode]+(['--keyframes'] if args.keyframes else []),stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=(args.output/(mode+'-stderr.txt')).open('wb'),bufsize=0)
            try:
                ready=line(process);rows=[]
                for request,target in enumerate((0,8,3),1):
                    server=listener();state={};path=args.output/f'{mode}-{request}.ts'
                    reader=threading.Thread(target=receive,args=(server,path,state));reader.start()
                    process.stdin.write(f'seek {request} {target} {server.getsockname()[1]} 60\n'.encode())
                    ack=line(process);reader.join(15);assert not reader.is_alive() and 'error' not in state,state
                    assert ack['failure']==0 and ack['pid']==ready['pid'] and ack['videoEncoderOpenCount']==1,ack
                    check=inspect(path,ffprobe,ffmpeg);assert check['captionOutputFrames']>=55,check
                    actual=pixels(ffmpeg,path);reference=references[target];assert len(actual)==len(reference)
                    # Content, not a logged source clock, verifies every landing.
                    error=sum(abs(actual[i]-reference[i]) for frame in range(60) for i in range(frame*frame_size,frame*frame_size+320*180))/(60*320*180)
                    rows.append({'ack':ack,'decoded':check,'referenceLumaMeanAbsoluteError':round(error,6)})
                report['modes'][mode]={'epochs':rows,'referenceLumaMeanAbsoluteError':max(row['referenceLumaMeanAbsoluteError'] for row in rows)}
                process.stdin.write(b'quit\n');assert process.wait(timeout=3)==0
            finally:
                if process.poll() is None:process.terminate();process.wait(timeout=3)
                process.stdin.close();process.stdout.close()
        auto=report['modes']['auto']['referenceLumaMeanAbsoluteError'];off=report['modes']['off']['referenceLumaMeanAbsoluteError']
        assert auto<5 and off>auto*2,(auto,off)
        assert all(good['referenceLumaMeanAbsoluteError']<bad['referenceLumaMeanAbsoluteError']/2 for good,bad in zip(report['modes']['auto']['epochs'],report['modes']['off']['epochs']))
        report['passed']=True
    finally:(args.output/'REPORT.json').write_text(json.dumps(report,indent=2)+'\n')
    print(json.dumps({'passed':True,'cpuDeinterlacePixelOracle':{'auto':auto,'off':off},'hardwareFilter':False}))


if __name__=='__main__':main()
