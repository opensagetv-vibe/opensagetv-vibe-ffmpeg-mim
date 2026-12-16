#!/usr/bin/env python3
"""Completed Direct Copy A/V seek checks with real synthetic media; no server/GPU."""
import configparser, json, os, shutil, subprocess, sys, tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0,str(ROOT));import workspace
paths=workspace.ensure()
BUILT = ROOT / '../../workspace/opensagetv-vibe-ffmpeg-mim/output/linux-x64'


def run(argv, **kwargs):
    return subprocess.run([str(a) for a in argv], check=True, text=True,
                          capture_output=True, timeout=40, **kwargs)


with tempfile.TemporaryDirectory(prefix='mim-completed-copy-',dir=paths['tmp']) as temporary:
    work = Path(temporary)
    wrapper = work / 'ffmpeg_MIM'
    shutil.copy2(os.environ.get('MIM_PROBE_TEST_BINARY', BUILT / 'ffmpeg_MIM'), wrapper)
    engine, probe = (BUILT / 'ffmpeg.real').resolve(), (BUILT / 'ffprobe').resolve()
    source = work / 'source.ts'
    run([engine, '-hide_banner', '-v', 'error', '-f', 'lavfi', '-i',
         'testsrc2=size=320x180:rate=30:duration=8', '-f', 'lavfi', '-i',
         'sine=frequency=440:sample_rate=48000:duration=8', '-map', '0:v:0',
         '-map', '1:a:0', '-c:v', 'libx264', '-threads', '1', '-g', '30',
         '-keyint_min', '30', '-sc_threshold', '0', '-bf', '0', '-c:a', 'mp2',
         '-b:a', '128k', '-f', 'mpegts', source])
    ini = configparser.ConfigParser(interpolation=None)
    ini.read(ROOT / 'ffmpeg.real.ini')
    for section in ('general', 'paths', 'hardware', 'stdinctrl', 'logging', 'status'):
        if not ini.has_section(section): ini.add_section(section)
    ini['general'].update(enabled='true')
    ini['paths'].update(linux_x64_ffmpeg=str(engine), linux_x64_ffprobe=str(probe))
    ini['hardware'].update(backend='software')
    ini['stdinctrl'].update(enabled='false', runtime_bitrate_control='false')
    ini['logging'].update(file=str(work / 'wrapper.log'))
    ini['status'].update(directory=str(work / 'status'))
    config = work / 'test.ini'
    with config.open('w') as stream: ini.write(stream)
    environment = dict(os.environ, SAGETV_FFMPEG_MIM_INI=str(config))

    def packets(path):
        return json.loads(run([probe, '-v', 'error', '-show_packets',
                               '-show_data_hash', 'sha256', '-of', 'json', path]).stdout)['packets']

    originals = packets(source)
    source_hashes = {kind: {p['data_hash'] for p in originals if p['codec_type'] == kind}
                     for kind in ('video', 'audio')}
    rows = []
    for seek in ('1.1', '3.1'):
        for transport in ('mpegts', 'hls'):
            target = work / (transport + '-' + seek)
            target.mkdir()
            args = [wrapper, '-nostdin', '-sagetvdirect', '-ss', seek, '-i', source,
                    '-map', '0:v:0', '-map', '0:a:0', '-c:v', 'copy', '-c:a', 'copy']
            if transport == 'hls':
                args += ['-f', 'segment', '-segment_time', '1', '-segment_format', 'mpegts',
                         '-segment_format_options', 'mpegts_flags=+resend_headers+initial_discontinuity',
                         '-segment_list_type', 'm3u8', '-segment_list', target / 'stream.m3u8',
                         target / 'part-%03d.ts']
                media = target / 'stream.m3u8'
            else:
                media = target / 'stream.ts'
                args += ['-f', 'mpegts', media]
            run(args, env=environment)
            result = packets(media)
            video = [p for p in result if p['codec_type'] == 'video']
            audio = [p for p in result if p['codec_type'] == 'audio']
            assert video and audio and 'K' in video[0]['flags']
            offset = float(audio[0]['pts_time']) - float(video[0]['pts_time'])
            assert -.002 <= offset <= .05, (transport, seek, offset)
            for kind, stream in (('video', video), ('audio', audio)):
                assert all(p['data_hash'] in source_hashes[kind] for p in stream), kind
            run([engine, '-hide_banner', '-v', 'error', '-err_detect', 'explode',
                 '-i', media, '-f', 'null', '-'])
            rows.append(dict(seek=seek, transport=transport, videoPackets=len(video),
                             audioPackets=len(audio), audioOffsetSeconds=offset))
    assert (work / 'wrapper.log').read_text().count('Direct Copy seek: aligned audio') >= 4
    print(json.dumps(dict(passed=True, hardware=False, rows=rows)))
