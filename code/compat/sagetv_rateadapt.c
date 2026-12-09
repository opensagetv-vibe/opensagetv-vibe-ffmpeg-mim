#include "config.h"

#include <errno.h>
#include <inttypes.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "sagetv_rateadapt.h"
#include "libavutil/common.h"
#include "libavutil/log.h"
#include "libavutil/opt.h"

#if defined(_WIN32) && CONFIG_AMF
#include "libavcodec/amfenc.h"
#include "sagetv_amf_rateadapt.h"

typedef struct SageTVAmfRateContext {
    AMFComponent *component;
    int hevc;
} SageTVAmfRateContext;

static const wchar_t *amf_rate_property(SageTVAmfRateContext *ctx, int peak)
{
    if (ctx->hevc)
        return peak ? AMF_VIDEO_ENCODER_HEVC_PEAK_BITRATE : AMF_VIDEO_ENCODER_HEVC_TARGET_BITRATE;
    return peak ? AMF_VIDEO_ENCODER_PEAK_BITRATE : AMF_VIDEO_ENCODER_TARGET_BITRATE;
}

static int amf_rate_get(void *opaque, int peak, int64_t *value)
{
    SageTVAmfRateContext *ctx = opaque;
    AMFVariantStruct result = { 0 };
    AMF_RESULT status = ctx->component->pVtbl->GetProperty(
        ctx->component, amf_rate_property(ctx, peak), &result);
    if (status != AMF_OK || result.type != AMF_VARIANT_INT64)
        return -1;
    *value = result.int64Value;
    return 0;
}

static int amf_rate_set(void *opaque, int peak, int64_t value)
{
    SageTVAmfRateContext *ctx = opaque;
    AMFVariantStruct argument = { 0 };
    argument.type = AMF_VARIANT_INT64;
    argument.int64Value = value;
    return ctx->component->pVtbl->SetProperty(
        ctx->component, amf_rate_property(ctx, peak), argument) == AMF_OK ? 0 : -1;
}
#endif

int sagetv_rate_ctrl = 0;
int sagetv_amf_rate_ctrl = 0;

static atomic_int_fast64_t rate_adjust_total = 0;
#define CMD_BUF_SIZE 512
static char cmd_buf[CMD_BUF_SIZE];
static size_t cmd_len;

static void process_command(const char *line)
{
    const char *name = NULL;
    const char *p;
    char *end = NULL;
    long kbps;

    if (!strncmp(line, "videorateadapt", strlen("videorateadapt")))
        name = "videorateadapt";
    else if (!strncmp(line, "sagetv_videorateadapt", strlen("sagetv_videorateadapt")))
        name = "sagetv_videorateadapt";
    else {
        if (*line)
            av_log(NULL, AV_LOG_DEBUG, "Ignoring unknown SageTV rate-control command '%s'\n", line);
        return;
    }

    p = line + strlen(name);
    while (*p == ' ' || *p == '\t')
        p++;

    errno = 0;
    kbps = strtol(p, &end, 10);
    if (errno || end == p) {
        av_log(NULL, AV_LOG_WARNING, "Invalid SageTV videorateadapt command: %s\n", line);
        return;
    }

    atomic_fetch_add(&rate_adjust_total, (int64_t)kbps * 1000);
    av_log(NULL, AV_LOG_VERBOSE,
           "SageTV videorateadapt %+ld kbps, cumulative=%" PRIdFAST64 " bps\n",
           kbps, atomic_load(&rate_adjust_total));
}

void sagetv_rateadapt_feed(int ch)
{
    if (ch == '\r' || ch == '\n') {
        if (cmd_len) {
            cmd_buf[cmd_len] = 0;
            process_command(cmd_buf);
            cmd_len = 0;
        }
        return;
    }

    if (ch <= 0)
        return;

    if (cmd_len + 1 >= sizeof(cmd_buf)) {
        av_log(NULL, AV_LOG_WARNING,
               "SageTV rate-control command exceeded %d bytes; resetting buffer\n",
               CMD_BUF_SIZE - 1);
        cmd_len = 0;
        return;
    }

    cmd_buf[cmd_len++] = (char)ch;
}

int sagetv_rateadapt_apply(AVCodecContext *enc, int64_t *applied_total)
{
    int64_t target_total;
    int64_t delta;
    int64_t new_rate;
    int amf_updated = 0;

    if (!enc || enc->codec_type != AVMEDIA_TYPE_VIDEO || !applied_total)
        return 0;

    target_total = atomic_load(&rate_adjust_total);
    delta = target_total - *applied_total;
    if (!delta)
        return 0;

    if (enc->bit_rate <= 0) {
        *applied_total = target_total;
        av_log(enc, AV_LOG_WARNING,
               "SageTV videorateadapt ignored because encoder bitrate is not explicitly set\n");
        return 0;
    }

    new_rate = FFMAX(INT64_C(1000), enc->bit_rate + delta);
#if defined(_WIN32) && CONFIG_AMF
    if (sagetv_amf_rate_ctrl && enc->codec && (!strcmp(enc->codec->name, "h264_amf") ||
                       !strcmp(enc->codec->name, "hevc_amf"))) {
        AMFEncoderContext *amf = enc->priv_data;
        SageTVAmfRateContext context = { amf ? amf->encoder : NULL,
                                       !strcmp(enc->codec->name, "hevc_amf") };
        int64_t maximum = enc->rc_max_rate > 0 ?
            FFMAX(INT64_C(1000), enc->rc_max_rate + delta) : new_rate;
        /* The ordinary AVCodecContext update below is insufficient for AMF.
         * Push the dynamic properties on the encoder thread before the frame;
         * fail closed on a partial/ignored operation, never emit an ACK. */
        if (!context.component ||
            sagetv_amf_rate_update(&context, amf_rate_get, amf_rate_set, new_rate, maximum)) {
            av_log(enc, AV_LOG_ERROR, "SageTV AMF bitrate property update failed\n");
            return AVERROR_EXTERNAL;
        }
        amf_updated = 1;
    }
#endif
    av_log(enc, AV_LOG_INFO,
           "SageTV videorateadapt encoder=%s old=%" PRId64
           " delta=%" PRId64 " new=%" PRId64 "\n",
           enc->codec ? enc->codec->name : "?", enc->bit_rate, delta, new_rate);

    enc->bit_rate = new_rate;
    if (enc->rc_max_rate > 0)
        enc->rc_max_rate = FFMAX(INT64_C(1000), enc->rc_max_rate + delta);

    /* Generic AVCodecContext plus encoder private AVOptions. Encoders differ in
     * whether they honor live RC changes; the MIM may restart unsupported ones. */
    av_opt_set_int(enc, "b", new_rate, 0);
    if (enc->priv_data)
        av_opt_set_int(enc->priv_data, "b", new_rate, AV_OPT_SEARCH_CHILDREN);

    *applied_total = target_total;
    if (amf_updated)
        av_log(enc, AV_LOG_INFO, "SageTV AMF rate properties target=%"PRId64" peak=%"PRId64"\n",
               new_rate, enc->rc_max_rate);
    return 0;
}
