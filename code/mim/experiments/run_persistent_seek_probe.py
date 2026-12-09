#!/usr/bin/env python3
"""External qualification only. No server install, Core controls or live input.

Run with an existing stable MPEG-TS fixture, compiled probe and matching ffprobe/
ffmpeg. Outputs are placed under an explicit fresh directory. This compares
same libav/encoder/options, NOT the complete SageTV/client seek latency.
"""
import argparse
import json
import math
import os
from pathlib import Path
import selectors
import statistics
import subprocess
import time


def read_line(process, budget=20):
    with selectors.DefaultSelector() as selector:
        selector.register(process.stdout, selectors.EVENT_READ)
        if not selector.select(budget):
            raise RuntimeError('Probe acknowledgement deadline exceeded')
        line = process.stdout.readline()
    if not line:
        raise RuntimeError('Probe exited before acknowledgement')
    return json.loads(line)


def inspect(path, ffprobe, ffmpeg):
    probe = json.loads(subprocess.check_output([
        ffprobe, '-v', 'error', '-show_streams', '-show_packets',
        '-show_entries', 'stream=index,codec_name,codec_type:packet=stream_index,pts_time,dts_time,flags',
        '-of', 'json', str(path)], timeout=20))
    video = [s for s in probe['streams'] if s['codec_type'] == 'video']
    audio = [s for s in probe['streams'] if s['codec_type'] == 'audio']
    assert len(video) == 1 and video[0]['codec_name'] == 'h264'
    assert len(audio) == 1, 'Selected copied audio required'
    packets = probe['packets']
    first = {}
    for stream in video + audio:
        rows = [p for p in packets if p['stream_index'] == stream['index']]
        assert rows and all(math.isfinite(float(p['pts_time'])) for p in rows)
        times = [float(p['dts_time']) for p in rows]
        assert all(b >= a for a, b in zip(times, times[1:])), 'Nonmonotonic stream DTS'
        first[stream['codec_type']] = float(rows[0]['pts_time'])
        if stream['codec_type'] == 'video':
            assert 'K' in rows[0]['flags'], 'Output must independently decode at new keyframe'
    assert abs(first['video'] - first['audio']) < .15, first
    decoded = subprocess.run([ffmpeg, '-v', 'error', '-xerror', '-i', str(path),
                              '-map', '0:v:0', '-map', '0:a:0', '-f', 'null', '-'],
                             capture_output=True, timeout=30)
    assert decoded.returncode == 0, decoded.stderr.decode(errors='replace')[-1000:]
    frames=json.loads(subprocess.check_output([ffprobe,'-v','error','-select_streams','v',
        '-show_frames','-show_entries','frame=side_data_list','-of','json',str(path)],timeout=20))['frames']
    captions=sum(any(s.get('side_data_type')=='ATSC A53 Part 4 Closed Captions'
                     for s in frame.get('side_data_list',[])) for frame in frames)
    return {'oneVideoOneAudio': True, 'independentDecode': True,
            'decodedFrames':len(frames),'captionOutputFrames':captions,
            'firstAvDifferenceMs': round(1000 * (first['video'] - first['audio']), 3)}


def session(binary, fixture, directory, encoder, targets, ffprobe, ffmpeg):
    directory.mkdir()
    process = subprocess.Popen([str(binary), str(fixture), str(directory), encoder],
                               stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                               stderr=(directory / 'stderr.txt').open('w'), text=True, bufsize=1)
    try:
        started = time.monotonic()
        ready = read_line(process)
        assert ready['event'] == 'ready' and ready['pid'] == process.pid
        rows = []
        for target in targets:
            process.stdin.write(f'seek {target} 30\n'); process.stdin.flush()
            row = read_line(process)
            assert row['event'] == 'epoch' and row['pid'] == ready['pid']
            assert row['encoderOpenCount'] == 1 and row['firstKey']
            assert row['videoPackets'] >= 30 and row['audioPackets'] > 0
            assert target <= row['firstSourceSeconds'] < target + .15, row
            row['outputCheck'] = inspect(directory / f"epoch-{row['epoch']:03d}.ts", ffprobe, ffmpeg)
            rows.append(row)
        process.stdin.write('quit\n'); process.stdin.flush()
        assert process.wait(timeout=5) == 0
        return {'ready': ready, 'rows': rows, 'wallMsIncludingVerification': round((time.monotonic()-started)*1000),
                'measurementBoundary': 'firstPacketMs is encoded-packet mux submission, not client first frame'}
    finally:
        if process.poll() is None:
            process.terminate()
            try: process.wait(timeout=5)
            except subprocess.TimeoutExpired: process.kill(); process.wait(timeout=5)
        process.stdin.close(); process.stdout.close()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--binary', type=Path, required=True)
    parser.add_argument('--fixture', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--encoder', choices=['libx264', 'h264_qsv'], default='libx264')
    parser.add_argument('--ffmpeg', default='ffmpeg'); parser.add_argument('--ffprobe', default='ffprobe')
    args = parser.parse_args()
    if args.output.exists(): raise SystemExit('Fresh explicit output directory required')
    if not args.fixture.is_file() or args.fixture.is_symlink(): raise SystemExit('Regular stable fixture required')
    args.output.mkdir(parents=True)
    result = {'passed': False, 'productionIntegrated': False, 'encoder': args.encoder,
              'scope': 'External file experiment; copied audio, software decode; no client/socket/caption certification'}
    try:
        targets = [0, 12, 24, 7, 18, 3]
        result['persistent'] = session(args.binary.resolve(), args.fixture.resolve(), args.output / 'persistent',
                                       args.encoder, targets, args.ffprobe, args.ffmpeg)
        result['restart'] = [session(args.binary.resolve(), args.fixture.resolve(), args.output / f'restart-{i}',
                                    args.encoder, [target], args.ffprobe, args.ffmpeg)
                             for i, target in enumerate(targets)]
        warm = [r['firstPacketMs'] for r in result['persistent']['rows'][1:]]
        fresh = [r['ready']['openMs'] + r['rows'][0]['firstPacketMs'] for r in result['restart'][1:]]
        result['timings'] = {'warmSeekFirstPacketMs': warm, 'restartOpenAndFirstPacketMs': fresh,
                             'warmMedianMs': statistics.median(warm), 'restartMedianMs': statistics.median(fresh)}
        result['passed'] = True
    finally:
        (args.output / 'REPORT.json').write_text(json.dumps(result, indent=2) + '\n')
    print(json.dumps({'passed': result['passed'], 'encoder': args.encoder, 'timings': result['timings']}))


if __name__ == '__main__': main()
