"""Owned Linux225 external growing/load worker; invoked through trusted SSH.

No service restart, live INI, tuner or Core mutation. Its mktemp directory is
archived/retired by the controller. Results are encoder proof, not client proof.
"""
import argparse
import configparser
import json
import os
from pathlib import Path
import re
import shlex
import subprocess
import threading
import time

p = argparse.ArgumentParser()
p.add_argument('--case', choices=('growing', 'load'), required=True)
p.add_argument('--run-nv172-wsl', action='store_true', help='Exact returned RTX2060/WSL MIM-WIN-004 growing-rate proof only')
a = p.parse_args()
BASE = ['docker', 'exec', '-i', 'sagetvopen-sagetv-server-java11-gpu']
if a.run_nv172_wsl:
    assert a.case == 'growing' and os.environ.get('WSL_DISTRO_NAME') == 'SageTV-GPU'
    assert 'microsoft' in Path('/proc/sys/kernel/osrelease').read_text().lower()
    BASE = ['docker', 'exec', '-i', 'sagetv226-wsl']
RT = '/opt/sagetv/server/plugins/SageTVFFmpegPlugin/runtime/'
ENGINE = RT + 'ffmpeg.real'


def command(args, timeout=25, data=None):
    return subprocess.run(BASE + args, input=data, capture_output=True,
                          check=True, timeout=timeout).stdout.decode()


scratch = command(['mktemp', '-d', '/tmp/vibe-nvenc003-XXXXXXXX']).strip()
assert re.fullmatch(r'/tmp/vibe-nvenc003-[A-Za-z0-9]{8}', scratch)
r = {'task': 'MIM-WIN-004' if a.run_nv172_wsl else 'MIM-NVENC-003', 'case': a.case, 'passed': False,
     'scratch': scratch, 'clientPlayback': False, 'samples': []}
jobs = []


def write(path, data):
    assert path.startswith(scratch + '/')
    command(['sh', '-c', 'cat > ' + shlex.quote(path)], data=data.encode())


def identity(pid, executable=ENGINE):
    raw = command(['sh', '-c', 'readlink /proc/%d/exe; cat /proc/%d/stat' % (pid, pid)])
    lines = raw.splitlines()
    assert lines[0] == executable
    return {'pid': pid, 'startTicks': lines[1].rsplit(')', 1)[1].split()[19]}


def real_child(wrapper_pid):
    rows = command(['ps', '-eo', 'pid,ppid,comm']).splitlines()
    matches = [int(v.split()[0]) for v in rows if len(v.split()) == 3
               and v.split()[1:] == [str(wrapper_pid), 'ffmpeg.real']]
    assert len(matches) == 1, 'Require exact owned encoder child'
    return identity(matches[0])


class Job:
    def __init__(self, label, args, wrapper=False):
        self.label = label
        self.wrapper = wrapper
        self.directory = scratch + '/' + label
        command(['mkdir', self.directory])
        self.clock = 0.
        self.pid = None
        self.owner = None
        self.changes = []
        self.errors = []
        self.markers = []
        self.began = time.monotonic()
        self.first_progress_ms = None
        self.lock = threading.Lock()
        self.argv = args
        self.process = subprocess.Popen(BASE + ['sh', '-c',
            'printf "OWNED_PID=%s\\n" "$$"; exec ' + shlex.join(args)],
            stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        self.readers = [threading.Thread(target=self.read_progress, daemon=True),
                        threading.Thread(target=self.read_errors, daemon=True)]
        for t in self.readers:
            t.start()
        jobs.append(self)

    def read_progress(self):
        for raw in self.process.stdout:
            line = raw.decode(errors='replace').strip()
            with self.lock:
                if line.startswith('OWNED_PID='):
                    self.pid = int(line.split('=')[1])
                elif line.startswith('out_time_us=') and line.split('=')[1].isdigit():
                    self.clock = max(self.clock, int(line.split('=')[1]) / 1e6)
                    if self.clock>0 and self.first_progress_ms is None:
                        self.first_progress_ms=round((time.monotonic()-self.began)*1000)

    def read_errors(self):
        for raw in self.process.stderr:
            with self.lock:
                line=raw.decode(errors='replace').strip()
                self.errors.append(line)
                self.errors = self.errors[-300:]
                if any(v in line for v in ('VIBE_RATE_CONTROL','SageTV videorateadapt','avg bitrate change:','max bitrate change:','failed to reconfigure')):
                    self.markers.append(line)
                    self.markers=self.markers[-100:]

    def checkpoint(self):
        owner = real_child(self.pid) if self.wrapper else identity(self.pid)
        if self.owner is None:
            self.owner = owner
        assert owner == self.owner, 'Encoder process identity changed'
        return owner

    def rate(self, target, delta):
        owner = self.checkpoint()
        self.process.stdin.write(('videorateadapt %+d\n' % delta).encode())
        self.process.stdin.flush()
        self.changes.append({'atSeconds': self.clock, 'targetKbps': target,
                             'identity': owner})

    def stop(self):
        if self.process.poll() is None and self.pid:
            if self.wrapper:
                self.process.stdin.write(b'STOP\n')
                self.process.stdin.flush()
            else:
                owner = self.checkpoint()
                command(['kill', '-TERM', str(owner['pid'])])
            try:
                self.process.wait(timeout=12)
            except subprocess.TimeoutExpired:
                raise RuntimeError('Owned process did not stop; preserve ' + self.directory)
        self.process.stdin.close()
        for t in self.readers:
            t.join(timeout=2)


def media_arguments(directory):
    return ['-t', '60', '-an', '-c:v', 'h264_nvenc', '-preset', 'p1',
            '-b:v', '6000k', '-maxrate', '6000k', '-bufsize', '6000k',
            '-rc', 'cbr', '-rc-lookahead', '0', '-zerolatency', '1',
            '-bf', '0', '-g', '120', '-forced_idr', '1', '-progress', 'pipe:1',
            '-f', 'hls', '-hls_time', '2', '-hls_list_size', '0',
            '-hls_segment_filename', directory + '/part-%03d.ts',
            directory + '/stream.m3u8']


def metrics(job):
    playlist = job.directory + '/stream.m3u8'
    data = json.loads(command([RT+'ffprobe', '-v', 'error', '-select_streams', 'v:0',
        '-show_entries', 'packet=pts_time,dts_time,size', '-of', 'json', playlist]))['packets']
    pts = [float(v['pts_time']) for v in data]
    dts = [float(v['dts_time']) for v in data]
    rates = []
    for start, end in ((8, 18), (28, 38), (48, 58)):
        packets = [v for v, t in zip(data, pts) if start <= t-pts[0] < end]
        assert 598 <= len(packets) <= 602, 'Missing 60fps measurement window'
        rates.append(round(sum(int(v['size']) for v in packets)*8/10000, 3))
    assert all(0 < b-c < .04 for b, c in zip(dts[1:], dts))
    assert all(0 < b-c < .04 for b, c in zip(pts[1:], pts))
    decoded = subprocess.run(BASE+[ENGINE, '-v', 'error', '-nostdin', '-i', playlist,
        '-map', '0:v:0', '-f', 'null', '-'], capture_output=True, timeout=30)
    assert decoded.returncode == 0 and not decoded.stderr.strip(), decoded.stderr[-1000:]
    return {'videoKbps': rates, 'packets': len(data), 'durationSeconds': round(pts[-1]-pts[0]+1/60, 3),
            'maxDtsGapMs': round(max(b-c for b, c in zip(dts[1:], dts))*1000, 3),
            'maxPtsGapMs': round(max(b-c for b, c in zip(pts[1:], pts))*1000, 3),
            'decodePass': True, 'identity': job.owner, 'changes': job.changes,
            'argv': job.argv, 'firstProgressMs':job.first_progress_ms,
            'nativeMarkers':job.markers,'stderrTail': job.errors[-30:]}


try:
    if a.run_nv172_wsl:
        r['gpuUuid'] = command(['nvidia-smi', '--query-gpu=uuid', '--format=csv,noheader']).strip()
        assert r['gpuUuid'] == 'GPU-4aa88507-59d0-deeb-28f8-c4553f692ae1'
    r['gpu'] = command(['nvidia-smi', '--query-gpu=name,driver_version,memory.total', '--format=csv,noheader']).strip()
    start = time.monotonic()
    if a.case == 'growing':
        # Read-only copy of the canonical source; ordinary FFmpeg writes a new
        # temporary growing input, never a recording/library file.
        source = '/var/media/OpenSageTV_Vibe_Tests/VibeSeekTest-1080i-MPEG2-AC3-CC.ts'
        target = scratch + '/growing.ts'
        writer = Job('writer', [ENGINE, '-hide_banner', '-loglevel', 'warning', '-nostdin',
            '-re', '-i', source, '-t', '72', '-map', '0:v:0', '-map', '0:a:0',
            '-c', 'copy', '-progress', 'pipe:1', '-f', 'mpegts', target])
        deadline = time.monotonic()+15
        while writer.clock < 4:
            assert writer.process.poll() is None and time.monotonic()<deadline
            time.sleep(.1)
        text = command(['cat', RT+'ffmpeg.real.ini'])
        ini = configparser.ConfigParser(interpolation=None, strict=False)
        ini.read_string(text)
        for section, pairs in {'general': {'enabled':'true'}, 'hardware': {'backend':'nvenc'},
            'stdinctrl': {'enabled':'true','runtime_bitrate_control':'true','videorateadapt_mode':'forward'},
            'logging': {'file':scratch+'/mim.log'}, 'status': {'directory':scratch+'/status'}}.items():
            if not ini.has_section(section):ini.add_section(section)
            for key, value in pairs.items():ini.set(section,key,value)
        import io
        buffer=io.StringIO();ini.write(buffer);write(scratch+'/test.ini',buffer.getvalue())
        directory = scratch+'/growing'
        job=Job('growing',['env','SAGETV_FFMPEG_MIM_INI='+scratch+'/test.ini',RT+'ffmpeg_MIM',
            '-hide_banner','-sagetvdirect','-sagetvruntimebitrate','-activefile','-stdinctrl',
            '-re','-i',target,'-vf','scale=1280:720,fps=60']+media_arguments(directory),wrapper=True)
        encoded=[job]
        r['writerIdentity']=None
        r['initialInputBytes']=int(command(['stat','-c','%s',target]))
    else:
        encoded=[]
        for index in range(4):
            directory=scratch+'/load'+str(index)
            encoded.append(Job('load'+str(index),[ENGINE,'-hide_banner','-loglevel','verbose',
                '-sagetvratectrl','-re','-f','lavfi','-i','testsrc2=size=1280x720:rate=60']+
                media_arguments(directory)))
        r['concurrentEncoders']=4
    deadline=time.monotonic()+115
    while any(v.process.poll() is None for v in encoded):
        for index, job in enumerate(encoded):
            # A wrapper may still drain its final status after its exact child
            # exits naturally at -t60. Require identity throughout production,
            # not a nonexistent encoder after the terminal progress receipt.
            if 0<job.clock<59.95 and job.process.poll() is None:
                try:job.checkpoint()
                except (AssertionError,subprocess.CalledProcessError):
                    # The final progress read and /proc query are independent.
                    # Accept disappearance only with terminal media progress
                    # and the owned wrapper's successful natural exit.
                    if job.clock>=59 and job.process.wait(timeout=5)==0:continue
                    raise
                # Distinct targets prove there is no shared rate-command owner.
                low=2000 if a.case=='growing' else 1500+index*500
                if not job.changes and job.clock>=20:job.rate(low,low-6000)
                elif len(job.changes)==1 and job.clock>=40:job.rate(6000,6000-low)
        sample={'wallSeconds':round(time.monotonic()-start,2),'clocks':[v.clock for v in encoded],
            'gpu':command(['nvidia-smi','--query-gpu=utilization.gpu,utilization.encoder,utilization.decoder,memory.used',
                           '--format=csv,noheader,nounits']).strip()}
        owners=[v.owner['pid'] for v in encoded if v.owner and v.process.poll() is None and v.clock<58.5]
        if owners:sample['processCpuAndRss']=command(['ps','-o','pid,pcpu,rss','-p',','.join(map(str,owners))]).strip()
        if a.case=='growing':
            sample['inputBytes']=int(command(['stat','-c','%s',target]))
            if writer.process.poll() is None:r['writerIdentity']=writer.checkpoint()
        r['samples'].append(sample)
        assert time.monotonic()<deadline,'Finite external encoding budget exceeded'
        time.sleep(.5)
    r['outputs']=[]
    for index, job in enumerate(encoded):
        assert job.process.returncode==0 and len(job.changes)==2
        result=metrics(job);r['outputs'].append(result)
        low=2000 if a.case=='growing' else 1500+index*500
        for actual, expected in zip(result['videoKbps'],(6000,low,6000)):
            assert expected*.70<actual<expected*1.30,(actual,expected)
        assert result['durationSeconds']>=59.9
    if a.case=='growing':
        r['inputGrowthBytes']=r['samples'][-1]['inputBytes']-r['initialInputBytes']
        assert r['inputGrowthBytes']>1000000
        assert any('VIBE_RATE_CONTROL revision=1 encoder=h264_nvenc' in line for line in encoded[0].markers)
        r['mimStatus']=json.loads(command(['env','SAGETV_FFMPEG_MIM_INI='+scratch+'/test.ini',RT+'ffmpeg_MIM','--mim-status']))
        assert r['mimStatus']['lastTranscodeJob']['activeFile'] is True
    r['passed']=True
except Exception as exc:
    r['failure']=type(exc).__name__+': '+str(exc)[:1200]
finally:
    r['cleanupErrors']=[]
    for job in reversed(jobs):
        try:job.stop()
        except Exception as exc:r['cleanupErrors'].append(str(exc));r['passed']=False
    r['elapsedSeconds']=round(time.monotonic()-start,2) if 'start' in globals() else None
    print(json.dumps(r),flush=True)
