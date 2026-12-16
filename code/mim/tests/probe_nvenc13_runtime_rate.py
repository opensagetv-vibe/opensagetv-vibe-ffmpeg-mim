"""Finite, plugin-independent NVENC 13.0 same-process rate probe.

Run inside an isolated GPU test container with an explicit candidate engine.
This never changes SageTV's installed runtime or configuration.
"""
import argparse
import json
import subprocess
import tempfile
import threading
import time
from pathlib import Path


def packet_evidence(probe, media):
    result = subprocess.run(
        [probe, '-v', 'error', '-select_streams', 'v:0', '-show_entries',
         'packet=pts_time,size', '-of', 'csv=p=0', str(media)],
        check=True, capture_output=True, text=True, timeout=20)
    packets = []
    for line in result.stdout.splitlines():
        parts = line.split(',')
        if len(parts) < 2:
            continue
        try:
            pts, size = float(parts[0]), int(parts[1])
        except ValueError:
            continue
        packets.append((pts, size))
    if not packets or any(b[0] <= a[0] for a, b in zip(packets, packets[1:])):
        raise RuntimeError('missing or non-monotonic video PTS')
    return packets


def packet_rate(packets, start, stop):
    octets = sum(size for pts, size in packets if start <= pts < stop)
    return round(octets * 8 / (stop - start) / 1000)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--engine', required=True)
    parser.add_argument('--probe', required=True)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix='vibe-nv13-rate-') as scratch:
        media = Path(scratch) / 'output.ts'
        command = [args.engine, '-hide_banner', '-loglevel', 'verbose',
                   '-sagetvratectrl', '-re', '-f', 'lavfi', '-i',
                   'testsrc2=size=1280x720:rate=60', '-t', '39', '-an',
                   '-c:v', 'h264_nvenc', '-preset', 'p1', '-tune', 'ull',
                   '-rc', 'cbr', '-b:v', '4000k', '-maxrate', '4000k',
                   '-bufsize', '4000k', '-rc-lookahead', '0',
                   '-zerolatency', '1', '-bf', '0', '-g', '120',
                   '-progress', 'pipe:1', '-nostats', '-f', 'mpegts',
                   '-y', str(media)]
        process = subprocess.Popen(command, stdin=subprocess.PIPE,
                                   stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                                   text=True, bufsize=1)
        stderr = []
        progress = {'seconds': 0.0}
        def read_stdout():
            for line in process.stdout:
                if line.startswith('out_time_us='):
                    try:
                        progress['seconds'] = max(progress['seconds'],
                                                  int(line.split('=', 1)[1]) / 1e6)
                    except ValueError:
                        pass
        def read_stderr():
            for line in process.stderr:
                if any(key in line for key in ('VIBE_RATE_CONTROL',
                     'SageTV videorateadapt', 'avg bitrate change:',
                     'max bitrate change:', 'failed to reconfigure')):
                    stderr.append(line.strip())
        threads = [threading.Thread(target=read_stdout, daemon=True),
                   threading.Thread(target=read_stderr, daemon=True)]
        for thread in threads:
            thread.start()
        identity = (process.pid, Path('/proc/%d/stat' % process.pid).read_text().rsplit(')', 1)[1].split()[19])
        changes = []
        try:
            for threshold, delta in ((13, -2000), (26, 2000)):
                deadline = time.monotonic() + 48
                while progress['seconds'] < threshold and process.poll() is None:
                    if time.monotonic() > deadline:
                        raise TimeoutError('encoder did not reach rate-change point')
                    time.sleep(.1)
                if process.poll() is not None:
                    raise RuntimeError('encoder ended before rate change')
                current = (process.pid, Path('/proc/%d/stat' % process.pid).read_text().rsplit(')', 1)[1].split()[19])
                if current != identity:
                    raise RuntimeError('encoder identity changed')
                process.stdin.write('videorateadapt %+d\n' % delta)
                process.stdin.flush()
                changes.append({'atSeconds': round(progress['seconds'], 2),
                                'deltaKbps': delta})
            if process.wait(timeout=48) != 0:
                raise RuntimeError('encoder failed')
        finally:
            if process.poll() is None:
                process.terminate()
                process.wait(timeout=10)
            process.stdin.close()
            for thread in threads:
                thread.join(timeout=2)
        packets = packet_evidence(args.probe, media)
        rates = [packet_rate(packets, a, b)
                 for a, b in ((7, 12), (19, 24), (32, 37))]
        decoded = subprocess.run([args.engine, '-v', 'error', '-i', str(media),
                                  '-map', '0:v:0', '-f', 'null', '-'],
                                 capture_output=True, text=True, timeout=40)
        markers = stderr[-25:]
        passed = (len(changes) == 2 and 2800 <= rates[0] <= 5200 and
                  1300 <= rates[1] <= 2700 and 2800 <= rates[2] <= 5200 and
                  decoded.returncode == 0 and
                  sum('SageTV videorateadapt encoder=h264_nvenc' in x for x in markers) >= 2 and
                  sum('avg bitrate change:' in x for x in markers) >= 2 and
                  sum('max bitrate change:' in x for x in markers) >= 2)
        print(json.dumps({'passed': passed, 'pid': identity[0],
                          'startTicks': identity[1], 'changes': changes,
                          'videoKbps': rates, 'videoPackets': len(packets),
                          'decodeExit': decoded.returncode,
                          'decodeError': decoded.stderr[-400:], 'markers': markers}))
        if not passed:
            raise SystemExit(1)


if __name__ == '__main__':
    main()
