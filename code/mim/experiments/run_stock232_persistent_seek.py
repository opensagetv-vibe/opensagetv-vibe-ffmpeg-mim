#!/usr/bin/env python3
"""Run only the external QSV experiment on idle stock232; never install it.

Uses existing commissioned SSH trust/credentials and stock MCP activity guard.
No tuner, server restart, SageTV setting, engine or plugin changes. The generated
results/TS files are downloaded before exact task-owned scratch is removed.
"""
import argparse
import importlib.util
import json
from pathlib import Path
import re
import shlex
import subprocess
import tarfile
import statistics


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output',type=Path,required=True)
    parser.add_argument('--bundle-libraries',action='store_true',help='Private scratch-only distro libraries, never system installation')
    parser.add_argument('--inspect-producer-log',action='store_true',help='Read-only bounded existing MIM log')
    args=parser.parse_args()
    if args.output.exists(): raise SystemExit('Fresh explicit local result directory required')
    root=Path(__file__).resolve().parents[3]
    spec=importlib.util.spec_from_file_location('commission','/workspace/web-client-plugin/scripts/commission-mobile.py')
    c=importlib.util.module_from_spec(spec);spec.loader.exec_module(c)
    cfg=c.configuration();assert cfg['address']=='192.168.10.232'
    args.output.mkdir(parents=True)
    report={'passed':False,'productionIntegrated':False}
    with c.ssh(cfg) as client:
        if args.inspect_producer_log:
            container=shlex.quote(cfg['unraid_container_name'])
            log=c.remote(client,'docker exec '+container+' tail -n 350 /opt/sagetv/server/plugins/SageTVFFmpegPlugin/runtime/ffmpeg.real.log')
            (args.output/'producer-log.txt').write_text(log)
            print('Read-only producer log retained; no playback mutation')
            return
        activity=c.activity(cfg);report['activityBefore']=activity
        assert activity.get('safeToRestart') is True,'Independent idle guard required'
        container=shlex.quote(cfg['unraid_container_name'])
        report['container']=json.loads(c.remote(client,'docker inspect '+container))[0]['NetworkSettings']['Networks']
        host=c.remote(client,'mktemp -d /tmp/vibe-persistent-seek-XXXXXX').strip()
        assert re.fullmatch('/tmp/vibe-persistent-seek-[a-zA-Z0-9]+',host)
        scratch=c.remote(client,'docker exec '+container+' mktemp -d /tmp/vibe-persistent-seek-XXXXXX').strip()
        assert re.fullmatch('/tmp/vibe-persistent-seek-[a-zA-Z0-9]+',scratch)
        q=shlex.quote
        sftp=client.open_sftp()
        def download(remote_path,local):
            local.mkdir(exist_ok=True)
            for entry in sftp.listdir_attr(remote_path):
                import stat
                if entry.filename in ('lib','libraries.tar.gz','probe','runner.py'):continue
                source=remote_path+'/'+entry.filename;target=local/entry.filename
                if stat.S_ISDIR(entry.st_mode): download(source,target)
                elif stat.S_ISREG(entry.st_mode): sftp.get(source,str(target))
                else: raise RuntimeError('Unexpected scratch symlink/nonregular entry')
        try:
            binary=(root.parent.parent / 'workspace/opensagetv-vibe-ffmpeg-mim/tmp/active/MIM-SEEK-001/persistent_seek_probe')
            runner=Path(__file__).with_name('run_persistent_seek_probe.py')
            for source,name in ((binary,'probe'),(runner,'runner.py')):
                sftp.put(str(source),host+'/'+name)
                c.remote(client,'docker cp '+q(host+'/'+name)+' '+q(cfg['unraid_container_name']+':'+scratch+'/'+name))
            c.remote(client,'docker exec '+container+' chmod 700 '+q(scratch+'/probe'))
            environment=[]
            if args.bundle_libraries:
                # Distribution libav is an experimental dependency only. Use a
                # child-specific search path, never ldconfig or server files.
                bundle=args.output/'libraries.tar.gz'
                dependencies=subprocess.check_output(['ldd',str(binary)],text=True)
                with tarfile.open(bundle,'w:gz') as archive:
                    for line in dependencies.splitlines():
                        match=re.match(r'\s*(\S+) => (/\S+)',line)
                        if not match:continue
                        name,filename=match.groups()
                        if name in ('libc.so.6','libm.so.6','libpthread.so.0','libdl.so.2','librt.so.1'):continue
                        archive.add(Path(filename).resolve(),arcname='lib/'+name,recursive=False)
                sftp.put(str(bundle),host+'/libraries.tar.gz')
                c.remote(client,'docker cp '+q(host+'/libraries.tar.gz')+' '+q(cfg['unraid_container_name']+':'+scratch+'/libraries.tar.gz'))
                c.remote(client,'docker exec '+container+' tar -xzf '+q(scratch+'/libraries.tar.gz')+' -C '+q(scratch))
                environment=['-e','LD_LIBRARY_PATH='+scratch+'/lib']
                report['privateLibraries']=True
            report['libraries']=c.remote(client,shlex.join(['docker','exec']+environment+[cfg['unraid_container_name'],'ldd',scratch+'/probe']))
            assert 'not found' not in report['libraries'],'Matching runtime libraries unavailable'
            # Existing canonical completed fixture only; no new capture/tuner.
            def session(label,targets):
                destination=scratch+'/'+label
                c.remote(client,'docker exec '+container+' mkdir '+q(destination))
                command=['docker','exec','-i']+environment+[cfg['unraid_container_name'],scratch+'/probe',
                    '/var/media/OpenSageTV_Vibe_Tests/VibeCaptionTest-1080i-CEA608-90s-2s.ts',destination,'h264_qsv']
                stdin,stdout,stderr=client.exec_command(shlex.join(command),timeout=30)
                try:
                    ready=json.loads(stdout.readline());assert ready['event']=='ready'
                    rows=[]
                    for target in targets:
                        stdin.write(f'seek {target} 30\n');stdin.flush()
                        row=json.loads(stdout.readline())
                        rows.append(row)
                        assert row['pid']==ready['pid'] and row['encoderOpenCount']==1
                        assert row['firstKey'] and row['videoPackets']>=30 and row['audioPackets']>0
                        assert target<=row['firstSourceSeconds']<target+.15,row
                    stdin.write('quit\n');stdin.flush();stdin.channel.shutdown_write()
                    errors=stderr.read().decode();code=stdout.channel.recv_exit_status()
                    assert code==0,(code,errors[-2000:])
                    return {'ready':ready,'rows':rows,'stderr':errors}
                finally:
                    stdin.close();stdout.close();stderr.close()
            targets=[0,12,24,7,18,3]
            report['persistent']=session('persistent',targets)
            report['restart']=[session('restart-'+str(i),[target]) for i,target in enumerate(targets)]
            warm=[row['firstPacketMs'] for row in report['persistent']['rows'][1:]]
            fresh=[s['ready']['openMs']+s['rows'][0]['firstPacketMs'] for s in report['restart'][1:]]
            report['timings']={'warmSeekFirstPacketMs':warm,'restartOpenAndFirstPacketMs':fresh,
                               'warmMedianMs':statistics.median(warm),'restartMedianMs':statistics.median(fresh)}
            report['exitCode']=0;report['passed']=True
        finally:
            try:
                # Recover failures too, before deleting only this exact scratch.
                c.remote(client,'docker cp '+q(cfg['unraid_container_name']+':'+scratch+'/.')+' '+q(host+'/'))
                download(host,args.output)
                if report['passed']:
                    import run_persistent_seek_probe as probe
                    checks=[]
                    for path in sorted(args.output.glob('*/epoch-*.ts')):
                        checks.append(dict(path=str(path.relative_to(args.output)),**probe.inspect(path,'ffprobe','ffmpeg')))
                    assert len(checks)==12,'All six persistent and six restart outputs required'
                    report['independentOutputChecks']=checks
            except Exception as failure:
                report['passed']=False
                report['verificationFailure']=type(failure).__name__+': '+str(failure)[:1000]
                raise
            finally:
                # Independently attempt both exact cleanups even after a failed
                # assertion/download. Never create another scratch copy.
                for label,command in (
                    ('container','docker exec '+container+' rm -rf -- '+q(scratch)),
                    ('host','rm -rf -- '+q(host))):
                    try:c.remote(client,command)
                    except Exception as failure:
                        report['passed']=False
                        report.setdefault('cleanupErrors',{})[label]=type(failure).__name__
                sftp.close()
                try:report['activityAfter']=c.activity(cfg)
                except Exception as failure:report['activityAfter']='UNKNOWN: '+type(failure).__name__
                (args.output/'REMOTE.json').write_text(json.dumps(report,indent=2)+'\n')
    print(json.dumps({'passed':report['passed'],'exitCode':report.get('exitCode'),'output':str(args.output)}))
    if not report['passed']: raise SystemExit('External probe failed; retained exact result')


if __name__=='__main__':main()
