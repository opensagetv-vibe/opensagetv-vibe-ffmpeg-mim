"""Exact original GA94 tuples versus independently parsed H264 T35 SEI.

Read-only small authored-fixture oracle. No decoder flags/count-only PASS and
no software video decode in the worker. This tool parses compressed packets.
"""
import argparse,hashlib,json,re,subprocess
from fractions import Fraction
from pathlib import Path

def packets(path):
    data=json.loads(subprocess.check_output(['/project/output/linux-x64/ffprobe','-v','error','-select_streams','v','-show_packets','-show_data','-show_entries','packet=pts_time,data','-of','json',str(path)],timeout=30))
    for row in data['packets']:
        raw=b''.join(bytes.fromhex(line.split(': ',1)[1].split('  ',1)[0].replace(' ','')) for line in row.get('data','').splitlines() if ': ' in line)
        yield Fraction(row['pts_time']),raw

def tuples(data):
    assert len(data)>=3 and data[0]&0x40
    size=(data[0]&31)*3;assert len(data)>=size+3 and data[2+size]==255
    return data[2:2+size]

def mpeg2_caption(data):
    at=data.find(b'\0\0\1\xb2GA94\3')
    return None if at<0 else tuples(data[at+9:])

def h264_caption(data):
    starts=list(re.finditer(b'\x00\x00(?:\x00)?\x01',data));found=[]
    for index,start in enumerate(starts):
        nal=data[start.end():starts[index+1].start() if index+1<len(starts) else len(data)]
        if not nal or nal[0]&31!=6:continue
        raw=re.sub(b'\x00\x00\x03',b'\x00\x00',nal[1:]);offset=0
        while offset<len(raw) and raw[offset]!=128:
            kind=size=0
            while offset<len(raw) and raw[offset]==255:kind+=255;offset+=1
            assert offset<len(raw);kind+=raw[offset];offset+=1
            while offset<len(raw) and raw[offset]==255:size+=255;offset+=1
            assert offset<len(raw);size+=raw[offset];offset+=1
            assert size<=len(raw)-offset;body=raw[offset:offset+size];offset+=size
            if kind==4 and body.startswith(b'\xb5\x00\x31GA94\x03'):found.append(tuples(body[8:]))
    assert len(found)==1,('Expected exactly one registered A53 SEI',len(found))
    return found[0]

def tick(value):
    # Positive source PTS, same nearest rational rescaling as av_rescale_q.
    scaled=value*Fraction(30000,1001);return (scaled.numerator*2+scaled.denominator)//(2*scaled.denominator)

def main():
    parser=argparse.ArgumentParser();parser.add_argument('--source',type=Path,required=True);parser.add_argument('--epochs',type=Path,required=True);parser.add_argument('--result',type=Path,required=True);args=parser.parse_args()
    assert not args.result.exists() and args.source.stat().st_size<16*1024*1024
    receipt=json.loads((args.epochs/'REPORT.json').read_text());assert receipt['passed'] and receipt['gpuRequested']
    origin=Fraction(subprocess.check_output(['/project/output/linux-x64/ffprobe','-v','error','-show_entries','format=start_time','-of','default=nw=1:nk=1',str(args.source)],timeout=10).decode().strip())
    expected={}
    for pts,data in packets(args.source):
        value=mpeg2_caption(data)
        if value is not None:
            key=tick(pts);assert key not in expected;expected[key]=value
    report={'passed':False,'scope':'exact compressed original MPEG2 A53 tuples vs H264 SEI at VPP rational presentation tick','epochs':[]}
    try:
        for selection in receipt['selections']:
            for epoch in selection['epochs']:
                ack=epoch['ack'];first=tick(origin+Fraction(str(ack['firstSourceSeconds'])))
                path=args.epochs/f'audio-{selection["selectedSourceAudio"]}-epoch-{ack["requestId"]}.ts'
                count=0
                for index,(_,data) in enumerate(packets(path)):
                    actual=h264_caption(data);assert actual==expected[first+index],(path,index,first+index)
                    count+=1
                assert count==ack['videoPackets']
                report['epochs'].append({'audio':selection['selectedSourceAudio'],'request':ack['requestId'],'exactCaptionFrames':count,'sha256':hashlib.sha256(path.read_bytes()).hexdigest()})
        report['passed']=True
    finally:args.result.write_text(json.dumps(report,indent=2)+'\n')
    print(json.dumps({'passed':True,'epochs':len(report['epochs']),'exactOriginalCaptionFrames':sum(row['exactCaptionFrames'] for row in report['epochs'])}))

if __name__=='__main__':main()
