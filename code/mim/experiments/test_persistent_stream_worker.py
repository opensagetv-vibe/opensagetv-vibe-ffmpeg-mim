"""Pinned-worker real TCP/AAC/CEA/cancellation tests. Not production acceptance."""
import argparse,array,cmath,importlib.util,json,math,os,selectors,shutil,signal,socket,subprocess,sys,threading,time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
from run_persistent_seek_probe import inspect

def line(process,timeout=20):
    deadline=time.monotonic()+timeout;data=b''
    while b'\n' not in data:
        with selectors.DefaultSelector() as select:
            select.register(process.stdout,selectors.EVENT_READ)
            assert select.select(max(0,deadline-time.monotonic())),'Control acknowledgement timeout'
        char=os.read(process.stdout.fileno(),1);assert char,'Worker exited before acknowledgement'
        data+=char
    return json.loads(data)

def listener():
    server=socket.socket();server.bind(('127.0.0.1',0));server.listen(1);server.settimeout(5);return server

def receive(server,path,state):
    try:
        with server.accept()[0] as connection,path.open('wb') as output:
            connection.settimeout(15)
            while True:
                block=connection.recv(32768)
                if not block:break
                if 'firstByteAt' not in state:state['firstByteAt']=time.monotonic()
                state['bytes']=state.get('bytes',0)+len(block);assert state['bytes']<64*1024*1024
                output.write(block)
    except Exception as error:state['error']=repr(error)
    finally:server.close()

def tone(path,ffmpeg):
    raw=subprocess.check_output([ffmpeg,'-v','error','-i',str(path),'-map','0:a:0','-ac','1','-ar','48000','-t','1','-f','f32le','pipe:1'],timeout=20)
    samples=array.array('f');samples.frombytes(raw);values=samples[2048:18432]
    energies={frequency:abs(sum(sample*cmath.exp(-2j*math.pi*frequency*i/48000) for i,sample in enumerate(values))) for frequency in (440,1000)}
    return energies

def fixture(path,ffmpeg,interlaced=False,gop=15):
    spec=importlib.util.spec_from_file_location('a53','/workspace/android-client/scripts/generate_a53_seek_fixture.py')
    generator=importlib.util.module_from_spec(spec);spec.loader.exec_module(generator)
    base=path.with_suffix('.m2v');captioned=path.with_suffix('.captioned.m2v')
    motion=['-vf','tinterlace=mode=interleave_top,setfield=tff','-flags','+ildct+ilme'] if interlaced else []
    subprocess.run([ffmpeg,'-v','error','-f','lavfi','-i','testsrc2=size=320x180:rate='+('60000/1001' if interlaced else '30000/1001'),'-t','30',*motion,'-c:v','mpeg2video','-g',str(gop),'-bf','2','-b:v','2M','-f','mpeg2video',str(base)],check=True,timeout=60)
    generator.inject_captions_mpeg2(base,captioned,30,.5,'608','PTS')
    subprocess.run([ffmpeg,'-v','error','-fflags','+genpts','-r','30000/1001','-i',str(captioned),'-f','lavfi','-i','sine=frequency=1000:sample_rate=48000','-f','lavfi','-i','sine=frequency=440:sample_rate=48000','-t','30','-map','0:v','-map','1:a','-map','2:a','-c:v','copy','-c:a','ac3','-ar','48000','-ac','2','-b:a','128k','-f','mpegts',str(path)],check=True,timeout=60)

def run(binary,source,out,selected,ffprobe,ffmpeg,worker_options=()):
    process=subprocess.Popen([str(binary),str(source),'libx264',str(selected),'4000',*worker_options],stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=(out/'stderr.txt').open('wb'),bufsize=0)
    try:
        ready=line(process);assert ready['libavcodec']>>16==63 and ready['audioCodec']=='aac'
        rows=[]
        for request,target in enumerate((0,8,3),1):
            server=listener();state={};path=out/f'epoch-{request}.ts'
            receiver=threading.Thread(target=receive,args=(server,path,state));receiver.start();start=time.monotonic()
            process.stdin.write(f'seek {request} {target} {server.getsockname()[1]} 60\n'.encode())
            ack=line(process);receiver.join(20);assert not receiver.is_alive() and 'error' not in state,state
            assert ack['requestId']==request and ack['pid']==ready['pid'] and ack['videoEncoderOpenCount']==1
            assert ack['failure']==0 and ack['videoPackets']>=60 and ack['audioPackets']>0 and ack['captionFrames']>0,ack
            assert target<=ack['firstSourceSeconds']<target+.15,ack
            check=inspect(path,ffprobe,ffmpeg);assert check['captionOutputFrames']>=55,check
            streams=json.loads(subprocess.check_output([ffprobe,'-v','error','-show_streams','-of','json',str(path)],timeout=15))['streams']
            assert [s['codec_name'] for s in streams if s['codec_type']=='audio']==['aac']
            energies=tone(path,ffmpeg);expected=1000 if selected==1 else 440;other=440 if selected==1 else 1000
            assert energies[expected]>10*energies[other],energies
            rows.append({'ack':ack,'firstSocketByteMs':round(1000*(state['firstByteAt']-start),3),'decoded':check,'selectedTone':expected,'energies':energies})
        # Backpressure: no reader drains the old socket. A new seek must retire
        # it promptly and independently decode on a new socket, same encoder.
        blocked=listener();blocked.setsockopt(socket.SOL_SOCKET,socket.SO_RCVBUF,1024)
        process.stdin.write(f'seek 4 0 {blocked.getsockname()[1]} 0\n'.encode());old=blocked.accept()[0];time.sleep(.8)
        next_server=listener();state={};path=out/'after-blocked.ts';receiver=threading.Thread(target=receive,args=(next_server,path,state));receiver.start()
        start=time.monotonic();process.stdin.write(f'seek 5 12 {next_server.getsockname()[1]} 60\n'.encode())
        interrupted=line(process,3);cancel_ms=1000*(time.monotonic()-start)
        assert interrupted['requestId']==4 and interrupted['interrupted'] and not interrupted['eof'] and cancel_ms<1000,interrupted
        old.close();blocked.close();fresh=line(process);receiver.join(20)
        assert fresh['requestId']==5 and fresh['failure']==0 and fresh['pid']==ready['pid'] and 'error' not in state,fresh
        check=inspect(path,ffprobe,ffmpeg);assert check['captionOutputFrames']>=55
        process.stdin.write(b'quit\n');assert process.wait(timeout=3)==0
        return {'ready':ready,'epochs':rows,'blockedCancelMs':round(cancel_ms,3),'blockedEpoch':interrupted,'recoveredEpoch':fresh,'recoveredDecode':check}
    finally:
        if process.poll() is None:process.terminate();process.wait(timeout=5)
        process.stdin.close();process.stdout.close()

def negatives(binary,source,out):
    rows=[]
    for options in (('auto','--gpu'),('auto','--keyframes','--keyframes'),('auto','--gpu','--gpu'),('unknown','--keyframes'),('auto','--unreviewed')):
        process=subprocess.run([str(binary),str(source),'libx264','1','4000',*options],input=b'',capture_output=True,timeout=10)
        assert process.returncode==2 and not process.stdout,(options,process.returncode)
        rows.append({'case':'unsupported/duplicate flags '+str(options),'refusedBeforeOutput':True})
    for request in ('seek 0 1 12345 30\n','seek -1 1 12345 30\n','seek 18446744073709551616 1 12345 30\n','seek 1 nan 12345 30\n','seek 1 -1 12345 30\n','seek 1 1 1 30\n','seek 1 1 12345 -1\n','seek 1 1 12345 30 extra\n','unknown\n','x'*260+'\n','seek 1 1 12345'):
        process=subprocess.run([str(binary),str(source),'libx264','1','4000'],input=request.encode(),capture_output=True,timeout=10)
        assert process.returncode==2,(request,process.returncode)
        rows.append({'case':request.strip()[:70],'refused':True})
    mutable=out/'changed.ts';shutil.copyfile(source,mutable)
    process=subprocess.Popen([str(binary),str(mutable),'libx264','1','4000'],stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.DEVNULL,bufsize=0)
    try:
        line(process)
        with mutable.open('ab') as file:file.write(b'changed')
        process.stdin.write(b'seek 1 1 12345 30\n');assert process.wait(timeout=3)==2
        rows.append({'case':'source changed after open','refused':True})
    finally:
        if process.poll() is None:process.terminate();process.wait(timeout=3)
        process.stdin.close();process.stdout.close()
    for ending in ('parent_eof','terminate'):
        process=subprocess.Popen([str(binary),str(source),'libx264','1','4000'],stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.DEVNULL,bufsize=0)
        try:
            line(process);blocked=listener();blocked.setsockopt(socket.SOL_SOCKET,socket.SO_RCVBUF,1024)
            process.stdin.write(f'seek 1 0 {blocked.getsockname()[1]} 0\n'.encode());peer=blocked.accept()[0];time.sleep(.8)
            start=time.monotonic()
            if ending=='parent_eof':process.stdin.close()
            else:process.terminate()
            assert process.wait(timeout=2)==0;elapsed=1000*(time.monotonic()-start);assert elapsed<1000,elapsed
            peer.close();blocked.close();rows.append({'case':ending+' under backpressure','shutdownMs':round(elapsed,3)})
        finally:
            if process.poll() is None:process.kill();process.wait(timeout=3)
            if not process.stdin.closed:process.stdin.close()
            process.stdout.close()
    return rows

def natural_eof(binary,source,out,ffprobe,ffmpeg,worker_options=()):
    process=subprocess.Popen([str(binary),str(source),'libx264','1','4000',*worker_options],stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=(out/'eof-stderr.txt').open('wb'),bufsize=0)
    try:
        ready=line(process);server=listener();state={};path=out/'natural-eof.ts'
        receiver=threading.Thread(target=receive,args=(server,path,state));receiver.start()
        process.stdin.write(f'seek 1 29 {server.getsockname()[1]} 0\n'.encode())
        ack=line(process);receiver.join(10);assert not receiver.is_alive() and 'error' not in state,state
        assert ack['eof'] and ack['failure']==0 and ack['videoPackets']>=28,ack
        assert process.wait(timeout=3)==0
        decoded=inspect(path,ffprobe,ffmpeg);assert decoded['decodedFrames']==ack['videoPackets'] and decoded['captionOutputFrames']>=28,decoded
        return {'ready':ready,'ack':ack,'decoded':decoded,'realDrainAndHardwareRelease':True}
    finally:
        if process.poll() is None:process.terminate();process.wait(timeout=3)
        process.stdin.close();process.stdout.close()

def parent_loss(binary,source):
    launcher=subprocess.Popen([sys.executable,'-c','import subprocess,sys; p=subprocess.Popen(sys.argv[1:]); p.wait()',str(binary),str(source),'libx264','1','4000'],stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.DEVNULL,bufsize=0)
    worker=None
    try:
        worker=line(launcher)['pid'];start=time.monotonic();launcher.kill();launcher.wait(timeout=2)
        while True:
            status=Path(f'/proc/{worker}/stat')
            if not status.exists() or status.read_text().split()[2]=='Z':break
            assert time.monotonic()-start<2,'Parent death retained the worker/GPU owner'
            time.sleep(.02)
        return {'ownerDeathShutdownMs':round(1000*(time.monotonic()-start),3),'workerRetired':True}
    finally:
        if launcher.poll() is None:launcher.kill();launcher.wait(timeout=2)
        if worker and Path(f'/proc/{worker}/exe').exists() and Path(f'/proc/{worker}/exe').resolve()==binary.resolve():os.kill(worker,signal.SIGTERM)
        launcher.stdin.close();launcher.stdout.close()

def main():
    parser=argparse.ArgumentParser();parser.add_argument('--binary',type=Path,required=True);parser.add_argument('--output',type=Path,required=True)
    parser.add_argument('--keyframes',action='store_true');parser.add_argument('--interlaced',action='store_true');parser.add_argument('--gop',type=int,choices=(15,60,120),default=15)
    parser.add_argument('--ffmpeg',default='/project/output/linux-x64/ffmpeg.real');parser.add_argument('--ffprobe',default='/project/output/linux-x64/ffprobe');args=parser.parse_args()
    assert not args.output.exists();args.output.mkdir(parents=True);source=args.output/'selected-caption.ts';report={'passed':False,'productionIntegrated':False}
    try:
        worker_options=('auto','--keyframes') if args.keyframes else ()
        report['keyframePolicy']=args.keyframes;report['interlacedFixture']=args.interlaced;report['gop']=args.gop
        fixture(source,args.ffmpeg,args.interlaced,args.gop);report['selections']=[]
        for selected in (1,2):
            out=args.output/f'audio-{selected}';out.mkdir();report['selections'].append(run(args.binary.resolve(),source.resolve(),out,selected,args.ffprobe,args.ffmpeg,worker_options))
        report['negativeCases']=negatives(args.binary.resolve(),source.resolve(),args.output)
        second=args.output/'independent-source.ts';shutil.copyfile(source,second)
        with ThreadPoolExecutor(max_workers=2) as pool:
            futures=[]
            for selected,independent in ((1,source),(2,second)):
                out=args.output/f'concurrent-{selected}';out.mkdir();futures.append(pool.submit(run,args.binary.resolve(),independent.resolve(),out,selected,args.ffprobe,args.ffmpeg,worker_options))
            report['concurrentIndependentSources']=[future.result() for future in futures]
        assert report['concurrentIndependentSources'][0]['ready']['pid']!=report['concurrentIndependentSources'][1]['ready']['pid']
        report['naturalEof']=natural_eof(args.binary.resolve(),source.resolve(),args.output,args.ffprobe,args.ffmpeg,worker_options)
        report['parentLoss']=parent_loss(args.binary.resolve(),source.resolve())
        report['passed']=True
    finally:(args.output/'REPORT.json').write_text(json.dumps(report,indent=2)+'\n')
    print(json.dumps({'passed':True,'selectedAudioStreams':2,'independentEpochs':8,'boundedBackpressureCancellation':True,'pinnedLibavcodecMajor':63}))

if __name__=='__main__':main()
