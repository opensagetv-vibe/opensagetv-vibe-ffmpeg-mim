/* MIM-SEEK-001: isolated libav experiment, NOT a production playback provider.
 * Compile against the matching distro libav development packages. No Core or
 * bundled FFmpeg replacement. File input, stable dimensions, H264 B0 only.
 * Each seek writes a NEW TS epoch; a live socket/discontinuity is not proved.
 */
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/hwcontext.h>
#include <libavutil/opt.h>
#include <libavutil/time.h>
#include <libswscale/swscale.h>
#include <errno.h>
#include <inttypes.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static void check(int result, const char *operation) {
    if (result < 0) {
        char error[AV_ERROR_MAX_STRING_SIZE];
        av_strerror(result,error,sizeof(error));
        fprintf(stderr,"probe failure: %s: %s\n",operation,error); exit(2);
    }
}
static double elapsed(int64_t start) { return (av_gettime_relative()-start)/1000.0; }
static int64_t timestamp_us(int64_t value, AVRational tb) {
    return av_rescale_q(value,tb,AV_TIME_BASE_Q);
}

int main(int argc,char **argv) {
    if (argc!=4 || (strcmp(argv[3],"libx264") && strcmp(argv[3],"h264_qsv"))) {
        fprintf(stderr,"usage: persistent_seek_probe INPUT EXISTING_OUTPUT_DIR libx264|h264_qsv\n"); return 2;
    }
    av_log_set_level(AV_LOG_ERROR);
    struct stat original,now,directory;
    if (lstat(argv[1],&original) || !S_ISREG(original.st_mode)
            || lstat(argv[2],&directory) || !S_ISDIR(directory.st_mode)) return 2;
    int64_t boot=av_gettime_relative();
    AVFormatContext *input=NULL;
    check(avformat_open_input(&input,argv[1],NULL,NULL),"open input");
    check(avformat_find_stream_info(input,NULL),"probe input");
    int vi=av_find_best_stream(input,AVMEDIA_TYPE_VIDEO,-1,-1,NULL,0);
    check(vi,"video stream");
    int ai=av_find_best_stream(input,AVMEDIA_TYPE_AUDIO,-1,-1,NULL,0);
    AVStream *vs=input->streams[vi];
    AVCodecContext *decoder=avcodec_alloc_context3(avcodec_find_decoder(vs->codecpar->codec_id));
    if (!decoder) return 2;
    check(avcodec_parameters_to_context(decoder,vs->codecpar),"decoder parameters");
    decoder->thread_count=2;
    check(avcodec_open2(decoder,decoder->codec,NULL),"open decoder");
    const AVCodec *codec=avcodec_find_encoder_by_name(argv[3]);
    if (!codec) return 2;
    AVCodecContext *encoder=avcodec_alloc_context3(codec);
    encoder->width=decoder->width; encoder->height=decoder->height;
    AVRational fps=av_guess_frame_rate(input,vs,NULL);
    if (fps.num<=0 || fps.den<=0) return 2;
    encoder->time_base=av_inv_q(fps); encoder->framerate=fps;
    encoder->pix_fmt=strcmp(argv[3],"h264_qsv") ? AV_PIX_FMT_YUV420P : AV_PIX_FMT_NV12;
    encoder->sample_aspect_ratio=vs->sample_aspect_ratio;
    encoder->bit_rate=4000000; encoder->gop_size=60; encoder->max_b_frames=0;
    encoder->thread_count=2;
    AVDictionary *options=NULL;
    AVBufferRef *hardware=NULL;
    if (!strcmp(argv[3],"libx264")) {
        av_dict_set(&options,"preset","ultrafast",0);
        av_dict_set(&options,"tune","zerolatency",0);
        av_dict_set(&options,"forced-idr","1",0);
    } else {
        AVDictionary *device_options=NULL;
        av_dict_set(&device_options,"child_device","/dev/dri/renderD128",0);
        check(av_hwdevice_ctx_create(&hardware,AV_HWDEVICE_TYPE_QSV,NULL,device_options,0),"QSV device");
        av_dict_free(&device_options);
        encoder->hw_device_ctx=av_buffer_ref(hardware);
        av_dict_set(&options,"async_depth","1",0);
        av_dict_set(&options,"look_ahead","0",0);
        av_dict_set(&options,"forced_idr","1",0);
    }
    check(avcodec_open2(encoder,codec,&options),"open encoder");
    if (av_dict_count(options)) { fprintf(stderr,"unconsumed encoder options\n"); return 2; }
    av_dict_free(&options);
    AVFrame *decoded=av_frame_alloc(),*converted=av_frame_alloc();
    converted->format=encoder->pix_fmt; converted->width=encoder->width; converted->height=encoder->height;
    check(av_frame_get_buffer(converted,32),"frame buffer");
    struct SwsContext *scale=NULL;
    AVPacket *packet=av_packet_alloc(),*encoded=av_packet_alloc();
    int64_t clock=0, origin=input->start_time==AV_NOPTS_VALUE ? 0 : input->start_time;
    printf("{\"event\":\"ready\",\"pid\":%ld,\"openMs\":%.3f,\"encoderOpenCount\":1,\"decoderOpenCount\":1,\"encoder\":\"%s\",\"libavcodec\":%u}\n",
           (long)getpid(),elapsed(boot),argv[3],avcodec_version()); fflush(stdout);
    char line[256]; unsigned epoch=0;
    while (fgets(line,sizeof(line),stdin)) {
        if (!strcmp(line,"quit\n")) break;
        double seconds; int frame_limit; char extra;
        if (sscanf(line,"seek %lf %d %c",&seconds,&frame_limit,&extra)!=2
                || !isfinite(seconds) || seconds<0 || seconds>86400*30
                || frame_limit<12 || frame_limit>300) return 2;
        if (lstat(argv[1],&now) || now.st_size!=original.st_size || now.st_mtime!=original.st_mtime) {
            fprintf(stderr,"changed/growing input refused\n"); return 2;
        }
        int64_t start=av_gettime_relative(),target=origin+(int64_t)(seconds*AV_TIME_BASE);
        /* TS binary seeking can land after a video keyframe despite an audio
         * seek point. Explicit bounded preroll, then discard decoded frames
         * by source timestamp. The runner rejects an inaccurate landing. */
        int64_t preroll=target-3000000;
        if (preroll<origin) preroll=origin;
        check(av_seek_frame(input,vi,av_rescale_q(preroll,AV_TIME_BASE_Q,vs->time_base),AVSEEK_FLAG_BACKWARD),"runtime input seek");
        avcodec_flush_buffers(decoder);
        double seek_ms=elapsed(start);
        char path[4096];
        if (snprintf(path,sizeof(path),"%s/epoch-%03u.ts",argv[2],++epoch)>=(int)sizeof(path)) return 2;
        struct stat exists; if (!lstat(path,&exists) || errno!=ENOENT) return 2;
        AVFormatContext *output=NULL;
        check(avformat_alloc_output_context2(&output,NULL,"mpegts",path),"TS context");
        AVStream *ov=avformat_new_stream(output,NULL);
        if (!ov) return 2;
        check(avcodec_parameters_from_context(ov->codecpar,encoder),"output parameters");
        ov->time_base=encoder->time_base;
        AVStream *oa=NULL;
        if (ai>=0) {
            oa=avformat_new_stream(output,NULL); if (!oa) return 2;
            check(avcodec_parameters_copy(oa->codecpar,input->streams[ai]->codecpar),"selected audio copy");
            oa->codecpar->codec_tag=0; oa->time_base=input->streams[ai]->time_base;
        }
        check(avio_open(&output->pb,path,AVIO_FLAG_WRITE),"new epoch output");
        output->max_delay=0;
        AVDictionary *mux=NULL;
        av_dict_set(&mux,"mpegts_flags","+resend_headers+initial_discontinuity",0);
        av_dict_set(&mux,"flush_packets","1",0);
        check(avformat_write_header(output,&mux),"TS header"); av_dict_free(&mux);
        int frames=0,written=0,audio=0,first_key=0,stale=0,caption_frames=0;
        int64_t base=clock,first_source=AV_NOPTS_VALUE;
        double first_ms=-1;
        while (written<frame_limit && av_gettime_relative()-start<15000000) {
            int result=av_read_frame(input,packet);
            if (result==AVERROR_EOF) break;
            check(result,"input packet");
            if (packet->stream_index==ai && oa && packet->pts!=AV_NOPTS_VALUE) {
                int64_t pts=timestamp_us(packet->pts,input->streams[ai]->time_base);
                if (pts>=target && pts<target+10000000) {
                    packet->pts-=av_rescale_q(target,AV_TIME_BASE_Q,input->streams[ai]->time_base);
                    if (packet->dts!=AV_NOPTS_VALUE) packet->dts-=av_rescale_q(target,AV_TIME_BASE_Q,input->streams[ai]->time_base);
                    av_packet_rescale_ts(packet,input->streams[ai]->time_base,oa->time_base);
                    packet->stream_index=oa->index; packet->pos=-1;
                    check(av_interleaved_write_frame(output,packet),"audio mux"); audio++;
                }
            } else if (packet->stream_index==vi) {
                check(avcodec_send_packet(decoder,packet),"decode submit");
                while ((result=avcodec_receive_frame(decoder,decoded))>=0) {
                    if (decoded->best_effort_timestamp==AV_NOPTS_VALUE) return 2;
                    int64_t source=timestamp_us(decoded->best_effort_timestamp,vs->time_base);
                    if (source<target) { av_frame_unref(decoded); continue; }
                    if (decoded->width!=encoder->width || decoded->height!=encoder->height) return 2;
                    if (first_source==AV_NOPTS_VALUE) first_source=source;
                    scale=sws_getCachedContext(scale,decoded->width,decoded->height,decoded->format,
                        encoder->width,encoder->height,encoder->pix_fmt,SWS_BILINEAR,NULL,NULL,NULL);
                    if (!scale) return 2;
                    check(av_frame_make_writable(converted),"writable frame");
                    sws_scale(scale,(const uint8_t *const *)decoded->data,decoded->linesize,0,decoded->height,converted->data,converted->linesize);
                    av_frame_remove_side_data(converted,AV_FRAME_DATA_A53_CC);
                    AVFrameSideData *cc=av_frame_get_side_data(decoded,AV_FRAME_DATA_A53_CC);
                    if (cc) {
                        AVFrameSideData *copy=av_frame_new_side_data(converted,AV_FRAME_DATA_A53_CC,cc->size);
                        if (!copy) return 2;
                        memcpy(copy->data,cc->data,cc->size); caption_frames++;
                    }
                    converted->pts=clock++;
                    converted->pict_type=frames==0 ? AV_PICTURE_TYPE_I : AV_PICTURE_TYPE_NONE;
                    check(avcodec_send_frame(encoder,converted),"persistent encode submit"); frames++;
                    while ((result=avcodec_receive_packet(encoder,encoded))>=0) {
                        if (encoded->pts==AV_NOPTS_VALUE || encoded->dts==AV_NOPTS_VALUE) return 2;
                        if (encoded->pts<base) { stale++; av_packet_unref(encoded); continue; }
                        if (!written && !(encoded->flags&AV_PKT_FLAG_KEY)) { fprintf(stderr,"epoch lacks fresh keyframe\n"); return 2; }
                        if (!written) first_key=1;
                        encoded->pts-=base; encoded->dts-=base;
                        av_packet_rescale_ts(encoded,encoder->time_base,ov->time_base);
                        encoded->stream_index=ov->index; encoded->pos=-1;
                        check(av_interleaved_write_frame(output,encoded),"video mux"); written++;
                        avio_flush(output->pb);
                        if (first_ms<0) first_ms=elapsed(start);
                    }
                    if (result!=AVERROR(EAGAIN)) check(result,"persistent encode output");
                    av_frame_unref(decoded);
                    if (written>=frame_limit) break;
                }
                if (result!=AVERROR(EAGAIN) && written<frame_limit) check(result,"decode output");
            }
            av_packet_unref(packet);
        }
        if (!written) { fprintf(stderr,"no video for requested epoch\n"); return 2; }
        check(av_write_trailer(output),"TS trailer");
        check(avio_closep(&output->pb),"TS close"); avformat_free_context(output);
        printf("{\"event\":\"epoch\",\"pid\":%ld,\"epoch\":%u,\"targetSeconds\":%.3f,\"seekMs\":%.3f,\"firstPacketMs\":%.3f,\"totalMs\":%.3f,\"videoPackets\":%d,\"audioPackets\":%d,\"firstKey\":%s,\"discardedOldPackets\":%d,\"captionInputFrames\":%d,\"firstSourceSeconds\":%.6f,\"encoderOpenCount\":1}\n",
            (long)getpid(),epoch,seconds,seek_ms,first_ms,elapsed(start),written,audio,first_key?"true":"false",stale,caption_frames,(first_source-origin)/(double)AV_TIME_BASE);
        fflush(stdout);
    }
    av_packet_free(&packet); av_packet_free(&encoded);
    av_frame_free(&decoded); av_frame_free(&converted); sws_freeContext(scale);
    avcodec_free_context(&decoder); avcodec_free_context(&encoder);
    av_buffer_unref(&hardware); avformat_close_input(&input);
    return 0;
}
