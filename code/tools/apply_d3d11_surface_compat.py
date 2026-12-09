#!/usr/bin/env python3
"""Opt-in render-target-only allocation; upstream default is unchanged."""
import argparse
from pathlib import Path
from apply_videorateadapt import replace_once, insert_after

def main():
    p=argparse.ArgumentParser();p.add_argument('ffmpeg_root',type=Path);a=p.parse_args()
    source=a.ffmpeg_root/'libavfilter/vf_scale_d3d11.c'
    insert_after(source,'    int width, height;\n','    int render_target_only;\n','D3D11 explicit surface compatibility state')
    insert_after(source,'        frames_ctx->initial_pool_size += ctx->extra_hw_frames;\n',
        '\n    if (s->render_target_only)\n        frames_ctx->initial_pool_size = 0; /* Single output textures, not decoder arrays. */\n',
        'D3D11 render-target single texture allocation')
    old='    frames_hwctx->BindFlags = D3D11_BIND_RENDER_TARGET |\n        (s->render_target_only ? 0 : D3D11_BIND_VIDEO_ENCODER);'
    new='    frames_hwctx->BindFlags = D3D11_BIND_RENDER_TARGET |\n        (s->render_target_only ? D3D11_BIND_SHADER_RESOURCE : D3D11_BIND_VIDEO_ENCODER);'
    anchor=old if old in source.read_text() else '    frames_hwctx->BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_VIDEO_ENCODER;'
    replace_once(source,anchor,new,'D3D11 render-target compatibility bind')
    insert_after(source,'static const AVOption scale_d3d11_options[] = {\n',
        '    { "render_target_only", "Use render-target-only surfaces for compatible AMF consumers", OFFSET(render_target_only), AV_OPT_TYPE_BOOL, {.i64=0}, 0, 1, .flags=FLAGS },\n',
        'D3D11 explicit compatibility option')
    if 'RECT source_rect = { in->crop_left, in->crop_top,' not in source.read_text():
        insert_after(source,'    ///< Process the frame\n', '''    if (s->render_target_only) {
        /* Decoder textures may be padded (e.g.360 visible rows in368).
         * Never scale the allocation padding into the visible picture. */
        RECT source_rect = { in->crop_left, in->crop_top,
                             in->width - in->crop_right,
                             in->height - in->crop_bottom };
        RECT target_rect = { 0, 0, s->width, s->height };
        videoContext->lpVtbl->VideoProcessorSetStreamSourceRect(
            videoContext, s->processor, 0, TRUE, &source_rect);
        videoContext->lpVtbl->VideoProcessorSetStreamDestRect(
            videoContext, s->processor, 0, TRUE, &target_rect);
        videoContext->lpVtbl->VideoProcessorSetOutputTargetRect(
            videoContext, s->processor, TRUE, &target_rect);
    }

''', 'D3D11 explicit visible source crop, not padded allocation')
    insert_after(source,'        RECT target_rect = { 0, 0, s->width, s->height };\n', '''        D3D11_VIDEO_PROCESSOR_COLOR_SPACE color = { 0 };
        if (in->colorspace != AVCOL_SPC_BT709 &&
            in->colorspace != AVCOL_SPC_SMPTE170M &&
            in->colorspace != AVCOL_SPC_BT470BG &&
            in->colorspace != AVCOL_SPC_UNSPECIFIED) {
            av_log(ctx, AV_LOG_ERROR, "D3D11 compatible scaler needs a supported SDR colour matrix\\n");
            ret = AVERROR(ENOSYS);
            goto fail;
        }
        color.YCbCr_Matrix = in->colorspace == AVCOL_SPC_BT709;
        color.Nominal_Range = in->color_range == AVCOL_RANGE_JPEG ?
            D3D11_VIDEO_PROCESSOR_NOMINAL_RANGE_0_255 :
            D3D11_VIDEO_PROCESSOR_NOMINAL_RANGE_16_235;
        videoContext->lpVtbl->VideoProcessorSetStreamColorSpace(
            videoContext, s->processor, 0, &color);
        videoContext->lpVtbl->VideoProcessorSetOutputColorSpace(
            videoContext, s->processor, &color);
''', 'D3D11 explicit SDR matrix and nominal range preservation')

if __name__=='__main__':main()
