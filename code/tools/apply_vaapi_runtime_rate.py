#!/usr/bin/env python3
"""Explicit opt-in VAAPI CBR native submission; ordinary encoder defaults stay off.

Unlike AVCodecContext mutation, VAAPI needs a native rate-control buffer.
Driver acceptance still does not prove that encoded packet rates changed.
"""
import argparse
from pathlib import Path
from apply_videorateadapt import insert_after, replace_once


def main():
    p = argparse.ArgumentParser()
    p.add_argument('ffmpeg_root', type=Path)
    root = p.parse_args().ffmpeg_root
    header = root / 'libavcodec/vaapi_encode.h'
    source = root / 'libavcodec/vaapi_encode.c'
    insert_after(header, '    int             low_power;\n',
                 '    int             sagetv_runtime_rate;\n', 'VAAPI explicit native rate state')
    insert_after(header, '#define VAAPI_ENCODE_COMMON_OPTIONS \\\n',
                 '    { "sagetv_runtime_rate", "Experimental native CBR rate updates", \\\n'
                 '      OFFSET(common.sagetv_runtime_rate), AV_OPT_TYPE_BOOL, \\\n'
                 '      { .i64 = 0 }, 0, 1, FLAGS }, \\\n', 'VAAPI disabled-by-default rate option')
    insert_after(source, '    pic->nb_param_buffers = 0;\n', '''
    /* Explicit qualified opt-in: submit native RC state on the encoding
     * thread. No mode, geometry, VBV size or process changes are allowed. */
    int sagetv_rate_changed = 0;
    if (ctx->sagetv_runtime_rate && avctx->bit_rate != ctx->va_bit_rate) {
        if (ctx->va_rc_mode != VA_RC_CBR || avctx->bit_rate < 1000 ||
            avctx->bit_rate > UINT32_MAX || avctx->rc_max_rate != avctx->bit_rate) {
            av_log(avctx, AV_LOG_ERROR, "SageTV VAAPI native rate requires bounded CBR\\n");
            err = AVERROR(EINVAL);
            goto fail;
        }
        ctx->va_bit_rate = avctx->bit_rate;
        ctx->rc_params.bits_per_second = avctx->bit_rate;
        ctx->rc_params.target_percentage = 100;
        ctx->rc_params.rc_flags.bits.reset = 1;
        sagetv_rate_changed = 1;
    }
''', 'VAAPI owned CBR native parameter mutation')
    replace_once(source,
                 '    if (base_pic->type == FF_HW_PICTURE_TYPE_IDR) {\n        for (i = 0; i < ctx->nb_global_params; i++) {',
                 '    if (base_pic->type == FF_HW_PICTURE_TYPE_IDR || sagetv_rate_changed) {\n        for (i = 0; i < ctx->nb_global_params; i++) {',
                 'VAAPI immediate native rate parameter submission')
    insert_after(source, '    if (ctx->codec->init_picture_params) {\n', '''        if (sagetv_rate_changed) {
            ctx->rc_params.rc_flags.bits.reset = 0;
            av_log(avctx, AV_LOG_INFO, "SageTV VAAPI rate submitted target=%"PRId64"\\n", avctx->bit_rate);
        }
''', 'VAAPI submitted receipt is not output proof')


if __name__ == '__main__':
    main()
