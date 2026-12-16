"""Idle stock232 pinned-worker TCP/AAC/CEA qualification; no installation."""
import argparse,hashlib,importlib.util,json,re,shlex,signal,threading,time
from pathlib import Path
from run_persistent_seek_probe import inspect
from test_persistent_stream_worker import tone

def main():
    def cancelled(signum,frame):raise KeyboardInterrupt('Owned external worker gate cancelled; clean exact scratch')
    signal.signal(signal.SIGTERM,cancelled)
    parser=argparse.ArgumentParser();parser.add_argument('--output',type=Path,required=True)
    parser.add_argument('--binary',type=Path);parser.add_argument('--keyframes',action='store_true');parser.add_argument('--gpu',action='store_true')
    parser.add_argument('--backpressure',action='store_true');parser.add_argument('--natural-eof',action='store_true')
    parser.add_argument('--fixture-file',type=Path);parser.add_argument('--deinterlace',choices=('auto','off'),default='auto')
    parser.add_argument('--targets',choices=('0,12,24,7','0,8,3','12,24'),default='0,12,24,7')
    parser.add_argument('--rounds',type=int,choices=(1,3),default=1)
    parser.add_argument('--frame-limit',type=int,choices=(60,900),default=60);args=parser.parse_args()
    assert not args.output.exists();args.output.mkdir(parents=True)
    assert args.rounds==1 or not(args.backpressure or args.natural_eof)
    root=Path(__file__).resolve().parents[3];binary=(args.binary or (root.parent.parent / 'workspace/opensagetv-vibe-ffmpeg-mim/tmp/active/MIM-SEEK-002/persistent_stream_worker')).resolve()
    assert binary.is_file() and binary.is_relative_to((root.parent.parent / 'workspace/opensagetv-vibe-ffmpeg-mim/tmp/active'))
    if args.fixture_file:
        args.fixture_file=args.fixture_file.resolve()
        assert args.fixture_file.is_file() and args.fixture_file.suffix=='.ts' and args.fixture_file.stat().st_size<64*1024*1024
        assert any(args.fixture_file.is_relative_to((root.parent.parent / 'workspace/opensagetv-vibe-ffmpeg-mim/tmp/active')/task) for task in ('MIM-SEEK-003','MIM-SEEK-004'))
        assert not args.natural_eof,'Canonical90s EOF oracle only'
    spec=importlib.util.spec_from_file_location('commission','/workspace/web-client-plugin/scripts/commission-mobile.py');c=importlib.util.module_from_spec(spec);spec.loader.exec_module(c);cfg=c.configuration();assert cfg['address']=='192.168.10.232'
    report={'passed':False,'productionIntegrated':False,'workerBinarySha256':hashlib.sha256(binary.read_bytes()).hexdigest(),'gpuRequested':args.gpu,'keyframesRequested':args.keyframes,'scope':'pinned9 real loopback TCP and selected AAC; no advertised playback route'}
    with c.ssh(cfg) as ssh:
        report['activityBefore']=c.activity(cfg);assert report['activityBefore'].get('safeToRestart') is True
        container=cfg['unraid_container_name'];q=shlex.quote
        protect='docker exec -w /opt/sagetv/server '+q(container)+' sha256sum -c /usr/local/share/sagetv-stock/protected.sha256'
        report['stockBefore']=c.remote(ssh,protect).count(': OK');assert report['stockBefore']==20
        host=c.remote(ssh,'mktemp -d /tmp/vibe-stream-worker-XXXXXX').strip();assert re.fullmatch('/tmp/vibe-stream-worker-[a-zA-Z0-9]+',host)
        scratch=c.remote(ssh,'docker exec '+q(container)+' mktemp -d /tmp/vibe-stream-worker-XXXXXX').strip();assert re.fullmatch('/tmp/vibe-stream-worker-[a-zA-Z0-9]+',scratch)
        processes=[];owned_pids=set()
        def launch(arguments,small_window=False):
            command=shlex.join(['docker','exec','-i',container,scratch+'/worker']+arguments)
            if small_window:
                channel=ssh.get_transport().open_session(window_size=32768,max_packet_size=16384);channel.settimeout(25);channel.exec_command(command)
                streams=(channel.makefile_stdin('w'),channel.makefile('r'),channel.makefile_stderr('r'))
            else:streams=ssh.exec_command(command,timeout=25)
            processes.append(streams);return streams
        def read_json(output):
            raw=output.readline()
            if not raw:
                matching=next((errors for _,candidate,errors in processes if candidate is output),None)
                diagnostic=matching.read(8192).decode(errors='replace') if matching else ''
                report['unexpectedWorkerExit']=diagnostic
                report['unexpectedWorkerExitCode']=output.channel.recv_exit_status()
                raise RuntimeError('Worker exited before JSON acknowledgement: '+diagnostic[-1500:])
            value=json.loads(raw)
            if value.get('event') in ('ready','sink'):
                pid=value.get('pid');assert isinstance(pid,int) and pid>1
                owned_pids.add(pid)
            return value
        try:
            with ssh.open_sftp() as files:files.put(str(binary),host+'/worker')
            c.remote(ssh,'docker cp '+q(host+'/worker')+' '+q(container+':'+scratch+'/worker'))
            c.remote(ssh,'docker exec '+q(container)+' chmod 700 '+q(scratch+'/worker'))
            source='/var/media/OpenSageTV_Vibe_Tests/VibeCaptionTest-1080i-CEA608-90s-2s.ts'
            if args.fixture_file:
                with ssh.open_sftp() as files:files.put(str(args.fixture_file),host+'/source.ts')
                c.remote(ssh,'docker cp '+q(host+'/source.ts')+' '+q(container+':'+scratch+'/source.ts'))
                source=scratch+'/source.ts';report['fixtureSha256']=hashlib.sha256(args.fixture_file.read_bytes()).hexdigest()
            report['selections']=[]
            if args.natural_eof:
                probes=c.remote(ssh,shlex.join(['docker','exec',container,'find','/opt/sagetv/server/plugins/SageTVFFmpegPlugin/runtime','-maxdepth','1','-name','ffprobe','-type','f'])).splitlines()
                assert len(probes)==1
                tail=json.loads(c.remote(ssh,shlex.join(['docker','exec',container,probes[0],'-v','error','-read_intervals','88%+4','-select_streams','v','-show_frames','-show_format','-show_entries','format=start_time:frame=best_effort_timestamp_time','-of','json',source])))
                origin=float(tail['format']['start_time']);times=[float(frame['best_effort_timestamp_time'])-origin for frame in tail['frames']]
                expected_tail=[pts for pts in times if pts>=89];assert expected_tail
                report['naturalEofOracle']={'sourceFrames':len(expected_tail),'firstSourceSeconds':expected_tail[0],'lastSourceSeconds':expected_tail[-1]}
            for selection in (1,2):
                options=[args.deinterlace]+(['--keyframes'] if args.keyframes else [])+(['--gpu'] if args.gpu else [])
                stdin,stdout,stderr=launch([source,'h264_qsv',str(selection),'4000']+options)
                ready=read_json(stdout);assert ready['event']=='ready' and ready['libavcodec']>>16==63
                assert ready['hardwareDecode']==args.gpu
                ready_wall_ms=round(time.time()*1000)
                rows=[]
                epochs=[(request,target,args.frame_limit) for request,target in enumerate(list(map(int,args.targets.split(',')))*args.rounds,1)]
                if args.backpressure:epochs.extend([(5,0,-1),(6,24,60)])
                if args.natural_eof:epochs.append((7 if args.backpressure else 5,89,0))
                interrupted_sink=None
                for request,target,limit in epochs:
                    if limit<0:
                        blocked_in,blocked_out,blocked_error=launch(['--sink'],small_window=True);blocked=read_json(blocked_out)
                        stdin.write(f'seek {request} {target} {blocked["port"]} 0\n');stdin.flush();time.sleep(.8)
                        interrupted_sink=blocked_out
                        continue
                    sink_in,sink_out,sink_error=launch(['--sink']);sink=read_json(sink_out);assert sink['event']=='sink'
                    path=args.output/f'audio-{selection}-epoch-{request}.ts';state={}
                    def copy_sink():
                        try:
                            with path.open('wb') as out:
                                first=sink_out.read(1);assert first,'No TCP bytes';state['firstByteAt']=time.monotonic();out.write(first);state['bytes']=1
                                while True:
                                    block=sink_out.read(32768)
                                    if not block:break
                                    out.write(block);state['bytes']+=len(block);assert state['bytes']<64*1024*1024
                        except Exception as error:state['error']=repr(error)
                    reader=threading.Thread(target=copy_sink,daemon=True);reader.start();start=time.monotonic()
                    stdin.write(f'seek {request} {target} {sink["port"]} {limit}\n');stdin.flush()
                    if interrupted_sink is not None:
                        interrupted=read_json(stdout);cancel_ms=1000*(time.monotonic()-start)
                        assert interrupted['requestId']==request-1 and interrupted['interrupted'] and not interrupted['eof'] and cancel_ms<1000,interrupted
                        report.setdefault('backpressure',[]).append({'selectedAudio':selection,'cancelMs':round(cancel_ms,3),'ack':interrupted})
                        interrupted_sink.channel.close();interrupted_sink=None
                    ack=read_json(stdout);reader.join(20);assert not reader.is_alive() and 'error' not in state,state
                    assert ack['requestId']==request and ack['pid']==ready['pid'] and ack['videoEncoderOpenCount']==1 and ack['failure']==0,ack
                    assert ack['audioPackets']>0 and ack['captionFrames']>0 and target<=ack['firstSourceSeconds']<target+.15,ack
                    span=(ack['submittedVideoFrames']-1)/ack['sourceFrameRate']
                    assert abs(ack['lastSourceSeconds']-ack['firstSourceSeconds']-span)<.002,('Source/presentation cadence drift',ack)
                    assert sink_out.channel.recv_exit_status()==0,sink_error.read().decode(errors='replace')
                    check=inspect(path,'/project/output/linux-x64/ffprobe','/project/output/linux-x64/ffmpeg.real')
                    assert check['captionOutputFrames']>=(25 if limit==0 else 55),check
                    if limit==0:
                        assert ack['eof'] and ack['videoPackets']==len(expected_tail)==check['decodedFrames']==check['captionOutputFrames'],ack
                        assert abs(ack['lastSourceSeconds']-expected_tail[-1])<.002,ack
                    energies=tone(path,'/project/output/linux-x64/ffmpeg.real');expected=1000 if selection==1 else 440;other=440 if selection==1 else 1000
                    assert energies[expected]>10*energies[other],energies
                    rows.append({'ack':ack,'firstSocketByteObservedMs':round(1000*(state['firstByteAt']-start),3),'decoded':check,'selectedToneHz':expected,'toneEnergies':energies})
                if not args.natural_eof:stdin.write('quit\n');stdin.flush();stdin.channel.shutdown_write()
                errors=stderr.read().decode(errors='replace')
                assert stdout.channel.recv_exit_status()==0,errors[-1000:]
                if args.gpu:
                    counters=re.findall(r'GPU epoch=(\d+) qsv_frames=(\d+) software_frames=(\d+) unmatched_caption_packets=(\d+)',errors)
                    assert len(counters)==len(epochs),errors[-1500:]
                    assert all(int(row[2])==0 for row in counters),'GPU route used software video frames'
                (args.output/f'audio-{selection}-stderr.txt').write_text(errors)
                report['selections'].append({'selectedSourceAudio':selection,'ready':ready,'sourcePath':source,'workerReadyWallMs':ready_wall_ms,'workerFinishedWallMs':round(time.time()*1000),'epochs':rows,'workerDiagnostics':errors if args.gpu else ''})
            report['stockAfter']=c.remote(ssh,protect).count(': OK');assert report['stockAfter']==20;report['passed']=True
        finally:
            for stdin,stdout,stderr in processes:
                try:
                    if not stdout.channel.exit_status_ready():stdin.write('quit\n');stdin.flush();stdin.channel.shutdown_write()
                except Exception:pass
                stdin.close();stdout.close();stderr.close()
            # SSH/docker-exec teardown is not proof that the actual container
            # worker was reaped. Match each observed PID's exact scratch exe,
            # stop only that identity, and prove it gone before retiring scratch.
            discovery='for item in /proc/[0-9]*/exe; do actual=$(readlink "$item") || continue; if [ "$actual" = '+q(scratch+'/worker')+' ]; then id=${item#/proc/}; printf "%s\\n" "${id%/exe}"; fi; done'
            discovery_ok=True
            try:
                for value in c.remote(ssh,'docker exec '+q(container)+' sh -c '+q(discovery)).splitlines():
                    assert value.isdigit() and int(value)>1;owned_pids.add(int(value))
            except Exception as error:discovery_ok=False;report['passed']=False;report['workerDiscoveryError']=repr(error)
            remaining=[]
            for pid in sorted(owned_pids):
                inspect_command=shlex.join(['docker','exec',container,'sh','-c','if [ -e /proc/'+str(pid)+'/exe ]; then readlink /proc/'+str(pid)+'/exe; else printf MISSING; fi'])
                try:observed=c.remote(ssh,inspect_command).strip()
                except Exception as error:
                    discovery_ok=False;report['passed']=False;report.setdefault('workerInspectionErrors',{})[str(pid)]=repr(error);continue
                if observed!=scratch+'/worker':continue
                c.remote(ssh,'docker exec '+q(container)+' kill -TERM '+str(pid))
                deadline=time.monotonic()+3
                while time.monotonic()<deadline:
                    try:observed=c.remote(ssh,inspect_command).strip()
                    except Exception as error:
                        discovery_ok=False;report['passed']=False;report.setdefault('workerInspectionErrors',{})[str(pid)]=repr(error);break
                    if observed!=scratch+'/worker':break
                    time.sleep(.1)
                if observed==scratch+'/worker':remaining.append(pid)
            report['ownedWorkersRemaining']=remaining
            if remaining:report['passed']=False
            # Exact task-created mktemp roots only. Preserve scratch if an open
            # worker still owns it; never delete its executable under its feet.
            for name,command in [('container','docker exec '+q(container)+' rm -rf -- '+q(scratch)),('host','rm -rf -- '+q(host))]:
                if remaining or not discovery_ok:
                    report.setdefault('cleanupErrors',{})[name]='Preserved active/unknown scratch: '+(scratch if name=='container' else host)
                    continue
                try:c.remote(ssh,command)
                except Exception as error:report['passed']=False;report.setdefault('cleanupErrors',{})[name]=repr(error)
            report['activityAfter']=c.activity(cfg)
            (args.output/'REPORT.json').write_text(json.dumps(report,indent=2)+'\n')
    print(json.dumps({'passed':report['passed'],'selections':len(report.get('selections',[])),'stockAfter':report.get('stockAfter')}))

if __name__=='__main__':main()
