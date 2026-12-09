#!/usr/bin/env python3
"""Use the pixel layout, not a hardware-handle type, for AMF Init()."""
import argparse
from pathlib import Path
from apply_videorateadapt import replace_once

def main():
    p=argparse.ArgumentParser();p.add_argument('ffmpeg_root',type=Path);a=p.parse_args()
    replace_once(a.ffmpeg_root/'libavfilter/vf_amf_common.c',
        '    if (inlink->format == AV_PIX_FMT_AMF_SURFACE) {\n        *in_format = in_sw_format;',
        '    if (inl->hw_frames_ctx) {\n        *in_format = in_sw_format;',
        'AMF D3D11/DXVA2 native surface pixel format')

if __name__=='__main__':main()
