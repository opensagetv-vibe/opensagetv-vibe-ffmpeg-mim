"""Progressive/woven controls for adaptive deinterlacing; no static-ID assumption.

Native185 validation uses a diagonal white/black edge moving2px per60Hz
original field. The authored spatial slope is y/2, not fitted to the output.
Only the360-line moving scene is scored; field-ID barcode parity instead
measures retention/cadence and can preserve legitimate static fine detail.
"""
import hashlib
import statistics

WIDTH=640
HEIGHT=360
FRAMES=16

def fixture_source():
    return "nullsrc=size=640x360:rate=60,geq=lum='if(lt(X,80+2*N+Y/2),235,16)':cb=128:cr=128"

def measure(raw):
    size=WIDTH*HEIGHT
    if len(raw)!=size*FRAMES:
        raise ValueError('Exactly16 authored640x360 grayscale frames required')
    offsets=[];positions=[]
    for at in range(0,len(raw),size):
        frame=raw[at:at+size];adjusted=[[],[]];edges=[]
        for y in range(40,320):
            scan=frame[y*WIDTH:(y+1)*WIDTH]
            x=next((i for i,v in enumerate(scan) if v<128),None)
            if x is None or not 50<x<580:
                raise ValueError('Wrong/blank moving-edge source')
            adjusted[y%2].append(x-.5*y);edges.append(x)
        offsets.append(statistics.median(adjusted[1])-statistics.median(adjusted[0]))
        positions.append(statistics.median(edges))
    return dict(parityOffsetPx=offsets,
                medianAbsoluteParityOffsetPx=statistics.median(abs(v) for v in offsets),
                uniqueEdgePositions=len(set(positions)),sha256=hashlib.sha256(raw).hexdigest())

def qualifies(observed,*,woven_control=False):
    moving=observed['uniqueEdgePositions']>=4
    delta=observed['medianAbsoluteParityOffsetPx']
    return moving and (delta>=1.75 if woven_control else delta<=.75)
