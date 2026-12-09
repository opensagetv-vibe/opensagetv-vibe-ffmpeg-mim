"""Pinned-source patch guards; synthetic source, not physical GPU evidence."""
import subprocess,sys,tempfile,unittest
from pathlib import Path
ROOT=Path(__file__).resolve().parents[3]

class NativeFilterPatchTests(unittest.TestCase):
    def apply_twice(self,script,relative,source):
        with tempfile.TemporaryDirectory(prefix='vibe-native-filter-') as scratch:
            root=Path(scratch);path=root/relative;path.parent.mkdir(parents=True);path.write_text(source)
            command=[sys.executable,str(ROOT/'code/tools'/script),str(root)]
            subprocess.run(command,check=True,capture_output=True);first=path.read_bytes()
            subprocess.run(command,check=True,capture_output=True);self.assertEqual(path.read_bytes(),first)
            return first.decode()
    def test_amf_uses_surface_pixel_layout_not_handle_type(self):
        result=self.apply_twice('apply_amf_surface_format.py','libavfilter/vf_amf_common.c',
            '    if (inlink->format == AV_PIX_FMT_AMF_SURFACE) {\n        *in_format = in_sw_format;\n    } else {\n        *in_format = inlink->format;\n    }\n')
        self.assertIn('if (inl->hw_frames_ctx)',result)
        self.assertIn('*in_format = in_sw_format;',result)
        self.assertIn('} else {\n        *in_format = inlink->format;',result)
    def test_d3d11_single_render_targets_are_explicit_only(self):
        result=self.apply_twice('apply_d3d11_surface_compat.py','libavfilter/vf_scale_d3d11.c',
            '    int width, height;\n        frames_ctx->initial_pool_size += ctx->extra_hw_frames;\n    frames_hwctx->BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_VIDEO_ENCODER;\nstatic const AVOption scale_d3d11_options[] = {\n    ///< Process the frame\n')
        self.assertIn('if (s->render_target_only)\n        frames_ctx->initial_pool_size = 0;',result)
        self.assertIn('(s->render_target_only ? D3D11_BIND_SHADER_RESOURCE : D3D11_BIND_VIDEO_ENCODER)',result)
        self.assertIn('AV_OPT_TYPE_BOOL, {.i64=0}',result)
        self.assertIn('in->height - in->crop_bottom',result)
        self.assertIn('VideoProcessorSetStreamSourceRect',result)
        self.assertEqual(result.count('RECT source_rect ='),1)
        self.assertIn('VideoProcessorSetStreamColorSpace',result)
        self.assertIn('in->colorspace == AVCOL_SPC_BT709',result)
        self.assertIn('D3D11_VIDEO_PROCESSOR_NOMINAL_RANGE_0_255',result)
    def test_vaapi_native_rate_is_opt_in_cbr_in_canonical_builder(self):
        with tempfile.TemporaryDirectory(prefix='vibe-vaapi-native-') as scratch:
            root=Path(scratch);directory=root/'libavcodec';directory.mkdir()
            (directory/'vaapi_encode.h').write_text('    int             low_power;\n#define VAAPI_ENCODE_COMMON_OPTIONS \\\n')
            (directory/'vaapi_encode.c').write_text('    pic->nb_param_buffers = 0;\n    if (base_pic->type == FF_HW_PICTURE_TYPE_IDR) {\n        for (i = 0; i < ctx->nb_global_params; i++) {\n    if (ctx->codec->init_picture_params) {\n')
            command=[sys.executable,str(ROOT/'code/tools/apply_vaapi_runtime_rate.py'),str(root)]
            subprocess.run(command,check=True,capture_output=True)
            first={p.name:p.read_bytes() for p in directory.iterdir()}
            subprocess.run(command,check=True,capture_output=True)
            self.assertEqual(first,{p.name:p.read_bytes() for p in directory.iterdir()})
            header=(directory/'vaapi_encode.h').read_text();source=(directory/'vaapi_encode.c').read_text()
            self.assertIn('{ .i64 = 0 }, 0, 1, FLAGS',header)
            self.assertIn('ctx->va_rc_mode != VA_RC_CBR',source)
            self.assertIn('avctx->rc_max_rate != avctx->bit_rate',source)
            self.assertIn('ctx->rc_params.rc_flags.bits.reset = 1;',source)
            self.assertIn('apply_vaapi_runtime_rate.py',(ROOT/'code/docker/build_target_unified.sh').read_text())

if __name__=='__main__':unittest.main()
