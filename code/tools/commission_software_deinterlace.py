#!/usr/bin/env python3
"""Guarded stock225 runtime update through the real plugin manager.

Stages catalog/download inputs only. The existing general MCP manager owns
installation/state; inspect the saved job after any timeout, never resubmit.
Default MIM-DEINT-001 changes the wrapper only. Explicit MIM-NVENC-002 may
include the paired Java package; Core/engines/INI/tuners stay untouched.
"""
import argparse,hashlib,importlib.util,io,json,shlex,stat,time,uuid,zipfile
from pathlib import Path
import xml.etree.ElementTree as ET

ROOT=Path(__file__).resolve().parents[2]
parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument('--execute',action='store_true')
parser.add_argument('--output',type=Path,required=True)
parser.add_argument('--with-java',action='store_true',help='Include paired plugin JAR through normal manager')
parser.add_argument('--task',default='MIM-DEINT-001',choices=['MIM-DEINT-001','MIM-NVENC-002'])
args=parser.parse_args()
assert not args.output.exists(),'Unique receipt required; inspect old job before retry'
args.output.parent.mkdir(parents=True,exist_ok=True)
web=ROOT.parent.parent / 'projects/opensagetv-vibe-WebClient-Plugin'
if not web.exists():web=ROOT.parent/'web-client-plugin'
spec=importlib.util.spec_from_file_location('commission',web/'scripts/commission-mobile.py')
C=importlib.util.module_from_spec(spec);spec.loader.exec_module(C);cfg=C.configuration('ubuntu_gpu')
assert cfg['address']=='192.168.10.225'
name='sagetvopen-sagetv-server-java11-gpu';plugin='SageTVFFmpegPluginLinux'
runtime='/opt/sagetv/server/plugins/SageTVFFmpegPlugin/runtime/'
report=dict(task=args.task,parent='FFMPEG-NVENC-002' if args.with_java else 'STOCK-009',passed=False,executed=args.execute)
def save():args.output.write_text(json.dumps(report,indent=2)+'\n')
def request(action,**values):return C.request(cfg,'/v1/control',dict(action=action,**values),mcp=True)
def idle():
    value=C.activity(cfg)
    assert value.get('safeToRestart') is True and all(value.get(k)==0 for k in ('recordingCount','uiContextCount','connectedClientCount')),value
    return value
with C.ssh(cfg) as ssh:
    def remote(command):return C.remote(ssh,command)
    def hashes():return remote('docker exec '+name+' sha256sum '+runtime+'ffmpeg.real '+runtime+'ffprobe '+runtime+'ffmpeg.real.ini '+runtime+'ffmpeg.real.ini.default'+('' if args.with_java else ' /opt/sagetv/server/JARs/SageTVFFmpegPlugin.jar'))
    def protected():
        count=remote('docker exec -w /opt/sagetv/server '+name+' sha256sum -c /usr/local/share/sagetv-stock/protected.sha256').count(': OK')
        assert count==20;return count
    try:
        report['activityBefore']=idle();report['stockBefore']=protected();report['unchangedBefore']=hashes()
        report['installedBefore']=request('plugin.inspect',plugin_id=plugin)
        processes=remote('docker exec '+name+' ps -eo comm').splitlines()
        assert not any(p.strip() in ('ffmpeg_MIM','ffmpeg.real','SageTVTranscoder') for p in processes)
        inspect=json.loads(remote('docker inspect '+name))[0]
        mount=next(m['Source'] for m in inspect['Mounts'] if m['Destination']=='/opt/sagetv')
        assert mount=='/srv/sagetv225/appdata','Exact commissioned stock appdata required'
        base=mount+'/server';directory=base+'/SageTVPluginsDev.d';catalog=base+'/SageTVPluginsDev.xml'
        wrapper=(ROOT/'../../workspace/opensagetv-vibe-ffmpeg-mim/output/linux-x64/ffmpeg_MIM').read_bytes()
        expected=hashlib.sha256(wrapper).hexdigest();report['wrapperSha256']=expected
        version='0.1.36.'+time.strftime('%Y%m%d.%H%M%S',time.gmtime());report['version']=version
        with ssh.open_sftp() as files:
            for p in (mount,base,directory):assert stat.S_ISDIR(files.lstat(p).st_mode),'Refuse symlink/indirection'
            assert stat.S_ISREG(files.lstat(catalog).st_mode)
            with files.open(catalog,'rb') as stream:original=stream.read()
            root=ET.fromstring(original,parser=ET.XMLParser(target=ET.TreeBuilder(insert_comments=True)))
            entries=[e for e in root.findall('SageTVPlugin') if e.findtext('Identifier')==plugin];assert len(entries)==1
            entry=entries[0];original_entry=ET.tostring(entry)
            systems=[p for p in entry.findall('Package') if p.findtext('PackageType')=='System']
            packages=[p for p in systems if 'runtime' in p.findtext('Location','').lower()];assert len(packages)==1
            package=packages[0]
            jar_package=None;jar_payload=None
            if args.with_java:
                packages=[p for p in entry.findall('Package') if p.findtext('PackageType')=='JAR'];assert len(packages)==1
                jar_package=packages[0]
                jar=(ROOT.parent/'../workspace/opensagetv-vibe-FFmpeg-Plugin/output/dist/dev/SageTVFFmpegPlugin.jar').read_bytes()
                with zipfile.ZipFile(io.BytesIO(jar)) as z:assert not any(n.startswith('sage/') for n in z.namelist())
                packaged=io.BytesIO()
                with zipfile.ZipFile(packaged,'w',zipfile.ZIP_DEFLATED) as z:z.writestr('SageTVFFmpegPlugin.jar',jar)
                jar_payload=packaged.getvalue();jar_filename='MIM-rate-jar-'+version+'.zip';report['jarSha256']=hashlib.sha256(jar).hexdigest()
                jar_package.find('Location').text='file:///opt/sagetv/server/SageTVPluginsDev.d/'+jar_filename
                jar_package.find('MD5').text=hashlib.md5(jar_payload).hexdigest()
            unchanged=[ET.tostring(p) for p in entry if p.tag in ('Dependency','Package') and p is not package and p is not jar_package]
            archive=io.BytesIO()
            with zipfile.ZipFile(archive,'w',zipfile.ZIP_DEFLATED) as z:
                for item in ('ffmpeg_MIM','ffmpeg.real','ffprobe','ffmpeg.real.ini.default','THIRD_PARTY_NOTICES.md'):
                    if item=='ffmpeg_MIM':data=wrapper
                    elif item in ('ffmpeg.real','ffprobe'):
                        data=(ROOT/'../../workspace/opensagetv-vibe-ffmpeg-mim/output/linux-x64'/item).read_bytes()
                        actual=remote('docker exec '+name+' sha256sum '+runtime+item).split()[0]
                        assert actual==hashlib.sha256(data).hexdigest(),'Engine mismatch'
                    else:
                        installed=base+'/plugins/SageTVFFmpegPlugin/runtime/'+item
                        assert stat.S_ISREG(files.lstat(installed).st_mode)
                        with files.open(installed,'rb') as stream:data=stream.read()
                    info=zipfile.ZipInfo('plugins/SageTVFFmpegPlugin/runtime/'+item,(1980,1,1,0,0,0));info.create_system=3
                    info.external_attr=(stat.S_IFREG|(0o755 if item in ('ffmpeg_MIM','ffmpeg.real','ffprobe') else 0o644))<<16
                    info.compress_type=zipfile.ZIP_DEFLATED;z.writestr(info,data)
            payload=archive.getvalue();filename=args.task+'-runtime-'+version+'.zip'
            entry.find('Version').text=version
            package.find('Location').text='file:///opt/sagetv/server/SageTVPluginsDev.d/'+filename
            package.find('MD5').text=hashlib.md5(payload).hexdigest()
            assert unchanged==[ET.tostring(p) for p in entry if p.tag in ('Dependency','Package') and p is not package and p is not jar_package]
            report['catalogBeforeSha256']=hashlib.sha256(original).hexdigest();report['runtimePackageSha256']=hashlib.sha256(payload).hexdigest()
            if not args.execute:
                report['planOnly']=True;save();print(json.dumps(report,indent=2));raise SystemExit(0)
            idle()
            target=directory+'/'+filename
            try:files.lstat(target);raise RuntimeError('Refuse staged overwrite')
            except FileNotFoundError:pass
            with files.open(target,'wb') as stream:stream.set_pipelined(True);stream.write(payload)
            if jar_payload is not None:
                with files.open(directory+'/'+jar_filename,'wx') as stream:stream.write(jar_payload)
                assert remote('sha256sum '+shlex.quote(directory+'/'+jar_filename)).split()[0]==hashlib.sha256(jar_payload).hexdigest()
            assert remote('sha256sum '+shlex.quote(target)).split()[0]==report['runtimePackageSha256']
            # Retain exactly the replaced manager descriptor as rollback input.
            backup=directory+'/'+args.task+'-'+version+'-previous.xml'
            with files.open(backup,'wx') as stream:stream.write(original_entry)
            temporary=catalog+'.deint-'+uuid.uuid4().hex+'.tmp'
            with files.open(temporary,'wx') as stream:stream.write(ET.tostring(root,encoding='utf-8',xml_declaration=True))
            with files.open(catalog,'rb') as stream:assert stream.read()==original,'Catalog CAS failed'
            files.posix_rename(temporary,catalog)
        report['catalogStaged']=True;save()
        inspected=request('plugin.inspect',plugin_id=plugin,refresh='true');report['catalog']=inspected
        assert inspected['version']==version and inspected['compatible'] is True
        idle();report['installSubmitted']=True;save()
        job=request('plugin.install',plugin_id=plugin,expected_version=version,catalog_checkpoint=inspected['catalogCheckpoint'],confirm='true',activate='true')
        report['job']=job;save();deadline=time.monotonic()+180
        while not job.get('terminal'):
            assert time.monotonic()<deadline,'Poll same job after timeout; do not reinstall'
            time.sleep(1);job=request('plugin.install_status',job_id=job['jobId']);report['job']=job;save()
        assert job['phase'] in ('complete','restart_required'),job
        report['activityBeforeRestart']=idle();protected();assert hashes()==report['unchangedBefore']
        report['restartSubmitted']=True;save();remote('docker restart --time 20 '+name)
        deadline=time.monotonic()+150
        while True:
            try:
                report['activityAfter']=idle();break
            except Exception:
                assert time.monotonic()<deadline,'Readiness pending; no repeated restart';time.sleep(2)
        # MCP can become ready before Core's catalog is initialized. Read-only
        # bounded refresh only; never resubmit a successful staged install.
        deadline=time.monotonic()+90
        while True:
            try:report['installed']=request('plugin.inspect',plugin_id=plugin,refresh='true');break
            except RuntimeError:
                assert time.monotonic()<deadline,'Read-only installed verification pending; do not reinstall'
                time.sleep(2)
        assert report['installed']['installedVersion']==version
        report['stockAfter']=protected();report['unchangedAfter']=hashes();assert report['unchangedBefore']==report['unchangedAfter']
        actual=remote('docker exec '+name+' sha256sum '+runtime+'ffmpeg_MIM').split()[0];assert actual==expected
        report['runtimeVersion']=remote('docker exec '+name+' '+runtime+'ffmpeg_MIM --mim-version').strip()
        expected_version=next(v.split('=',1)[1] for v in (ROOT/'release.properties').read_text().splitlines() if v.startswith('VERSION='))
        assert expected_version in report['runtimeVersion']
        if args.with_java:assert remote('docker exec '+name+' sha256sum /opt/sagetv/server/JARs/SageTVFFmpegPlugin.jar').split()[0]==report['jarSha256']
        report['passed']=True
    finally:save()
print(json.dumps(dict(passed=report['passed'],version=version,receipt=str(args.output))))
