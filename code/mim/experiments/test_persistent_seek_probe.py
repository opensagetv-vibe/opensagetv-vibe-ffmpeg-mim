#!/usr/bin/env python3
"""Bounded external probe rejection/lifetime tests, no server controls."""
import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import time
from run_persistent_seek_probe import inspect,read_line


def main():
    parser=argparse.ArgumentParser()
    parser.add_argument('--binary',type=Path,required=True)
    parser.add_argument('--fixture',type=Path,required=True)
    parser.add_argument('--qsv-results',type=Path,required=True)
    parser.add_argument('--report',type=Path,required=True)
    args=parser.parse_args();rows=[]
    with tempfile.TemporaryDirectory(prefix='vibe-seek-negative-') as temporary:
        root=Path(temporary)
        for i,command in enumerate(('seek nan 30\n','seek -1 30\n','seek 1 0\n','seek 1 301\n',
                                     'seek 1 30 extra\n','unknown 1 30\n')):
            output=root/str(i);output.mkdir()
            process=subprocess.run([str(args.binary.resolve()),str(args.fixture.resolve()),str(output),'libx264'],
                                   input=command,capture_output=True,text=True,timeout=15)
            assert process.returncode==2,(command,process.returncode)
            assert not list(output.glob('*.ts'))
            rows.append({'case':command.strip(),'refused':True})
        output=root/'changed';output.mkdir();fixture=root/'mutable.ts';shutil.copyfile(args.fixture,fixture)
        process=subprocess.Popen([str(args.binary.resolve()),str(fixture),str(output),'libx264'],
            stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.DEVNULL,text=True,bufsize=1)
        try:
            assert read_line(process)['event']=='ready'
            with fixture.open('ab') as stream:stream.write(b'changed')
            process.stdin.write('seek 1 30\n');process.stdin.flush()
            assert process.wait(timeout=5)==2
            assert not list(output.glob('*.ts'))
            rows.append({'case':'changed-growing-input','refused':True})
        finally:
            if process.poll() is None:process.terminate();process.wait(timeout=5)
            process.stdin.close();process.stdout.close()
    output_checks=[]
    for path in sorted(args.qsv_results.glob('*/epoch-*.ts')):
        check=inspect(path,'ffprobe','ffmpeg')
        assert check['decodedFrames']>=30 and check['captionOutputFrames']==check['decodedFrames'],check
        output_checks.append(dict(path=str(path.relative_to(args.qsv_results)),**check))
    assert len(output_checks)==12
    result={'passed':True,'negativeCases':rows,'qsvIndependentOutput':output_checks,
            'scope':'per-epoch keyframe/DTS/decode/copied audio/A53 presence, not live socket or caption presentation timing'}
    args.report.parent.mkdir(parents=True,exist_ok=True)
    args.report.write_text(json.dumps(result,indent=2)+'\n')
    print('PASS seven refusals and twelve QSV epoch video/audio/caption decode checks')


if __name__=='__main__':main()
