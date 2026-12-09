/* MIM-SEEK-002 qualification worker; NOT an advertised production route.
 * Pinned libav9, one video decoder/encoder, selected AAC per epoch. Only a
 * stable local file and loopback TCP output. JSON control stdout, TS sockets.
 * Control: seek REQUEST SECONDS LOOPBACK_PORT FRAME_LIMIT(0=until EOF), quit.
 */
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavfilter/avfilter.h>
#include <libavfilter/buffersink.h>
#include <libavfilter/buffersrc.h>
#include <libavutil/audio_fifo.h>
#include <libavutil/channel_layout.h>
#include <libavutil/hwcontext.h>
#include <libavutil/opt.h>
#include <libavutil/time.h>
#include <libswresample/swresample.h>
#include <libswscale/swscale.h>
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <math.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/prctl.h>
#include <unistd.h>

static volatile sig_atomic_t terminating;
static char command[256];static size_t command_size;static int pending,command_error;
static void signal_stop(int value){terminating=value;}
static int control(void){
    if(terminating||pending)return 1;
    struct pollfd p={STDIN_FILENO,POLLIN|POLLHUP,0};
    if(poll(&p,1,0)<=0)return 0;
    while(command_size<sizeof(command)-1){
        char c;ssize_t n=read(STDIN_FILENO,&c,1);
        if(n==0){if(command_size)command_error=1;terminating=1;return 1;}
        if(n<0){if(errno==EAGAIN||errno==EINTR)return 0;terminating=1;return 1;}
        if(c=='\n'){command[command_size]=0;pending=1;return 1;}
        command[command_size++]=c;
    }
    command_error=1;terminating=1;return 1;
}
static void checked(int value,const char *what){
    if(value<0){char error[AV_ERROR_MAX_STRING_SIZE];av_strerror(value,error,sizeof(error));
        fprintf(stderr,"worker %s: %s\n",what,error);exit(2);}
}
static int64_t us(int64_t timestamp,AVRational timebase){return av_rescale_q(timestamp,timebase,AV_TIME_BASE_Q);}
static double ms(int64_t begin){return (av_gettime_relative()-begin)/1000.;}
typedef struct {int fd;uint64_t bytes;int interrupted;} Wire;
static int wire_write(void *opaque,const uint8_t *data,int count){
    Wire *wire=opaque;int sent=0;int64_t deadline=av_gettime_relative()+5000000;
    while(sent<count){
        if(control()){wire->interrupted=1;return AVERROR_EXIT;}
        struct pollfd p={wire->fd,POLLOUT,0};int available=poll(&p,1,25);
        if(available<0&&errno!=EINTR)return AVERROR(errno);
        if(av_gettime_relative()>deadline)return AVERROR(ETIMEDOUT);
        if(available<=0)continue;
        ssize_t n=send(wire->fd,data+sent,(size_t)(count-sent),MSG_NOSIGNAL);
        if(n<0){if(errno==EAGAIN||errno==EINTR)continue;return AVERROR(errno);}
        if(!n)return AVERROR(EPIPE);
        sent+=(int)n;wire->bytes+=(uint64_t)n;
    }
    return count;
}
static int connect_loopback(int port){
    int fd=socket(AF_INET,SOCK_STREAM|SOCK_NONBLOCK,0);if(fd<0)return -1;
    int bounded_send=32768;setsockopt(fd,SOL_SOCKET,SO_SNDBUF,&bounded_send,sizeof(bounded_send));
    struct sockaddr_in address={0};address.sin_family=AF_INET;address.sin_port=htons((uint16_t)port);address.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
    int result=connect(fd,(struct sockaddr*)&address,sizeof(address));
    if(result<0&&errno!=EINPROGRESS){close(fd);return -1;}
    if(result<0){struct pollfd p={fd,POLLOUT,0};int error=0;socklen_t length=sizeof(error);
        if(poll(&p,1,2000)<=0||getsockopt(fd,SOL_SOCKET,SO_ERROR,&error,&length)||error){close(fd);return -1;}}
    return fd;
}
typedef struct {AVCodecContext *decoder,*encoder;SwrContext *resampler;AVAudioFifo *fifo;AVFrame *decoded;AVPacket *packet;int64_t clock;int configured;int emitted;} Audio;
static void audio_open(Audio *audio,AVStream *source){
    memset(audio,0,sizeof(*audio));
    const AVCodec *dec=avcodec_find_decoder(source->codecpar->codec_id),*enc=avcodec_find_encoder(AV_CODEC_ID_AAC);
    if(!dec||!enc)exit(2);
    audio->decoder=avcodec_alloc_context3(dec);checked(avcodec_parameters_to_context(audio->decoder,source->codecpar),"audio parameters");
    audio->decoder->thread_count=1;checked(avcodec_open2(audio->decoder,dec,NULL),"audio decoder");
    audio->encoder=avcodec_alloc_context3(enc);audio->encoder->sample_rate=48000;audio->encoder->sample_fmt=AV_SAMPLE_FMT_FLTP;
    audio->encoder->time_base=(AVRational){1,48000};audio->encoder->bit_rate=128000;av_channel_layout_default(&audio->encoder->ch_layout,2);
    checked(avcodec_open2(audio->encoder,enc,NULL),"AAC encoder");
    audio->fifo=av_audio_fifo_alloc(AV_SAMPLE_FMT_FLTP,2,4096);audio->decoded=av_frame_alloc();audio->packet=av_packet_alloc();
    if(!audio->fifo||!audio->decoded||!audio->packet)exit(2);
}
static int audio_mux(Audio *audio,AVFormatContext *output,AVStream *stream){
    int result;
    while((result=avcodec_receive_packet(audio->encoder,audio->packet))>=0){
        av_packet_rescale_ts(audio->packet,audio->encoder->time_base,stream->time_base);audio->packet->stream_index=stream->index;
        result=av_interleaved_write_frame(output,audio->packet);av_packet_unref(audio->packet);
        if(result<0)return result;
        audio->emitted++;
    }
    return result==AVERROR(EAGAIN)||result==AVERROR_EOF?0:result;
}
static int audio_frames(Audio *audio,AVFormatContext *output,AVStream *stream,int finish){
    while(av_audio_fifo_size(audio->fifo)>=audio->encoder->frame_size||(finish&&av_audio_fifo_size(audio->fifo)>0)){
        AVFrame *frame=av_frame_alloc();if(!frame)return AVERROR(ENOMEM);
        frame->format=audio->encoder->sample_fmt;frame->sample_rate=48000;frame->nb_samples=audio->encoder->frame_size;
        checked(av_channel_layout_copy(&frame->ch_layout,&audio->encoder->ch_layout),"audio layout");checked(av_frame_get_buffer(frame,0),"audio frame");
        int amount=av_audio_fifo_size(audio->fifo);if(amount>frame->nb_samples)amount=frame->nb_samples;
        av_samples_set_silence(frame->data,0,frame->nb_samples,2,frame->format);
        if(av_audio_fifo_read(audio->fifo,(void**)frame->data,amount)!=amount)exit(2);
        frame->pts=audio->clock;audio->clock+=frame->nb_samples;
        int result=avcodec_send_frame(audio->encoder,frame);av_frame_free(&frame);if(result<0)return result;
        if((result=audio_mux(audio,output,stream))<0)return result;
    }
    if(finish){int result=avcodec_send_frame(audio->encoder,NULL);if(result<0)return result;return audio_mux(audio,output,stream);}
    return 0;
}
static int audio_packet(Audio *audio,AVPacket *packet,AVStream *source,int64_t target,AVFormatContext *output,AVStream *stream){
    int result=avcodec_send_packet(audio->decoder,packet);if(result<0)return result;
    while((result=avcodec_receive_frame(audio->decoder,audio->decoded))>=0){
        AVFrame *frame=audio->decoded;
        if(frame->best_effort_timestamp==AV_NOPTS_VALUE)return AVERROR_INVALIDDATA;
        int64_t start=us(frame->best_effort_timestamp,source->time_base);
        int64_t end=start+av_rescale(frame->nb_samples,AV_TIME_BASE,frame->sample_rate);
        if(end<=target){av_frame_unref(frame);continue;}
        if(!audio->configured){
            checked(swr_alloc_set_opts2(&audio->resampler,&audio->encoder->ch_layout,AV_SAMPLE_FMT_FLTP,48000,&frame->ch_layout,frame->format,frame->sample_rate,0,NULL),"audio conversion");
            checked(swr_init(audio->resampler),"audio conversion init");audio->configured=1;
            audio->clock=av_rescale(start>target?start-target:0,48000,AV_TIME_BASE);
        }
        int capacity=swr_get_out_samples(audio->resampler,frame->nb_samples);if(capacity<0||capacity>32768)return AVERROR_INVALIDDATA;
        uint8_t **samples=NULL;int linesize;
        checked(av_samples_alloc_array_and_samples(&samples,&linesize,2,capacity,AV_SAMPLE_FMT_FLTP,0),"audio samples");
        int converted=swr_convert(audio->resampler,samples,capacity,(const uint8_t**)frame->extended_data,frame->nb_samples);
        if(converted<0){av_freep(&samples[0]);av_freep(&samples);return converted;}
        int skip=start<target?(int)av_rescale(target-start,48000,AV_TIME_BASE):0;if(skip>converted)skip=converted;
        uint8_t *trimmed[2]={samples[0]+skip*4,samples[1]+skip*4};int retained=converted-skip;
        if(av_audio_fifo_size(audio->fifo)+retained>32768)return AVERROR_INVALIDDATA;
        checked(av_audio_fifo_realloc(audio->fifo,av_audio_fifo_size(audio->fifo)+retained),"audio queue bound");
        if(av_audio_fifo_write(audio->fifo,(void**)trimmed,retained)!=retained)exit(2);
        av_freep(&samples[0]);av_freep(&samples);av_frame_unref(frame);
        if((result=audio_frames(audio,output,stream,0))<0)return result;
    }
    return result==AVERROR(EAGAIN)?0:result;
}
static void audio_close(Audio *audio){avcodec_free_context(&audio->decoder);avcodec_free_context(&audio->encoder);swr_free(&audio->resampler);av_audio_fifo_free(audio->fifo);av_frame_free(&audio->decoded);av_packet_free(&audio->packet);}
static int unchanged(const char *path,const struct stat *original){struct stat now;return !lstat(path,&now)&&S_ISREG(now.st_mode)&&now.st_dev==original->st_dev&&now.st_ino==original->st_ino&&now.st_size==original->st_size&&now.st_mtim.tv_sec==original->st_mtim.tv_sec&&now.st_mtim.tv_nsec==original->st_mtim.tv_nsec;}

#include "persistent_preroll.h"
#include "persistent_caption_queue.h"

typedef struct {AVFilterGraph *graph;AVFilterContext *source,*sink;AVRational time_base,input_time_base,aspect,frame_rate;int ended,disabled,gpu;} Deinterlace;
static void filter_open(Deinterlace *filter,AVFrame *raw){
    filter->graph=avfilter_graph_alloc();if(!filter->graph)exit(2);filter->graph->nb_threads=2;
    char arguments[256];AVRational aspect=filter->aspect;if(aspect.num<=0||aspect.den<=0)aspect=(AVRational){1,1};
    if(filter->frame_rate.num<=0||filter->frame_rate.den<=0)exit(2);
    snprintf(arguments,sizeof(arguments),"video_size=%dx%d:pix_fmt=%d:time_base=%d/%d:pixel_aspect=%d/%d:frame_rate=%d/%d",raw->width,raw->height,raw->format,filter->input_time_base.num,filter->input_time_base.den,aspect.num,aspect.den,filter->frame_rate.num,filter->frame_rate.den);
    AVFilterContext *deinterlace=NULL;
    if(filter->gpu){
        if(raw->format!=AV_PIX_FMT_QSV||!raw->hw_frames_ctx)exit(2);
        filter->source=avfilter_graph_alloc_filter(filter->graph,avfilter_get_by_name("buffer"),"source");if(!filter->source)exit(2);
        AVBufferSrcParameters *parameters=av_buffersrc_parameters_alloc();if(!parameters)exit(2);
        parameters->hw_frames_ctx=av_buffer_ref(raw->hw_frames_ctx);if(!parameters->hw_frames_ctx)exit(2);
        checked(av_buffersrc_parameters_set(filter->source,parameters),"GPU filter surfaces");av_buffer_unref(&parameters->hw_frames_ctx);av_free(parameters);
        checked(avfilter_init_str(filter->source,arguments),"GPU filter source");
    }else checked(avfilter_graph_create_filter(&filter->source,avfilter_get_by_name("buffer"),"source",arguments,NULL,filter->graph),"filter source");
    checked(avfilter_graph_create_filter(&deinterlace,avfilter_get_by_name(filter->gpu?"vpp_qsv":"bwdif"),"deinterlace",
        filter->gpu?(filter->disabled?"deinterlace=0:rate=frame:format=nv12:async_depth=1":"deinterlace=advanced:rate=frame:format=nv12:async_depth=1"):
                    "mode=send_frame:parity=auto:deint=interlaced",NULL,filter->graph),"deinterlace");
    if(filter->gpu){
        filter->sink=avfilter_graph_alloc_filter(filter->graph,avfilter_get_by_name("buffersink"),"sink");if(!filter->sink)exit(2);
        checked(av_opt_set(filter->sink,"pixel_formats","qsv",AV_OPT_SEARCH_CHILDREN),"GPU output format");
        checked(avfilter_init_str(filter->sink,NULL),"GPU filter sink");
    }else checked(avfilter_graph_create_filter(&filter->sink,avfilter_get_by_name("buffersink"),"sink",NULL,NULL,filter->graph),"filter sink");
    checked(avfilter_link(filter->source,0,deinterlace,0),"source link");checked(avfilter_link(deinterlace,0,filter->sink,0),"sink link");checked(avfilter_graph_config(filter->graph,NULL),"filter configuration");
    filter->time_base=av_buffersink_get_time_base(filter->sink);
    if(av_cmp_q(av_buffersink_get_frame_rate(filter->sink),filter->frame_rate)){
        fprintf(stderr,"Unexpected filtered frame rate\n");exit(2);
    }
}
static int video_next(Deinterlace *filter,AVCodecContext *decoder,AVFrame *raw,AVFrame *frame,int eof){
    if(filter->disabled&&!filter->gpu){int result=avcodec_receive_frame(decoder,frame);if(result>=0)frame->pts=frame->best_effort_timestamp;filter->time_base=filter->input_time_base;return result;}
    for(;;){
        int result=filter->graph?av_buffersink_get_frame(filter->sink,frame):AVERROR(EAGAIN);
        if(result!=AVERROR(EAGAIN))return result;
        result=avcodec_receive_frame(decoder,raw);
        if(result>=0){
            if(raw->best_effort_timestamp==AV_NOPTS_VALUE)return AVERROR_INVALIDDATA;
            if(!filter->graph)filter_open(filter,raw);
            raw->pts=raw->best_effort_timestamp;result=av_buffersrc_add_frame_flags(filter->source,raw,AV_BUFFERSRC_FLAG_KEEP_REF);av_frame_unref(raw);if(result<0)return result;
        }else if(result==AVERROR_EOF&&eof&&filter->graph&&!filter->ended){
            filter->ended=1;result=av_buffersrc_add_frame_flags(filter->source,NULL,0);if(result<0)return result;
        }else return result;
    }
}
static enum AVPixelFormat only_qsv(AVCodecContext *context,const enum AVPixelFormat *formats){
    (void)context;for(;*formats!=AV_PIX_FMT_NONE;formats++)if(*formats==AV_PIX_FMT_QSV)return *formats;return AV_PIX_FMT_NONE;
}

/* External SSH qualification sink only. Bounded loopback/socket/stdout I/O;
 * never installs a listener in the server or accepts an arbitrary bind IP. */
static int sink_mode(void){
    int server=socket(AF_INET,SOCK_STREAM|SOCK_NONBLOCK,0);if(server<0)return 2;
    struct sockaddr_in address={0};address.sin_family=AF_INET;address.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
    if(bind(server,(struct sockaddr*)&address,sizeof(address))||listen(server,1))return 2;
    socklen_t length=sizeof(address);if(getsockname(server,(struct sockaddr*)&address,&length))return 2;
    printf("{\"event\":\"sink\",\"pid\":%ld,\"port\":%u}\n",(long)getpid(),ntohs(address.sin_port));fflush(stdout);
    struct pollfd wait={server,POLLIN,0};if(poll(&wait,1,15000)<=0)return 2;
    int peer=accept(server,NULL,NULL);close(server);if(peer<0)return 2;
    fcntl(STDOUT_FILENO,F_SETFL,fcntl(STDOUT_FILENO,F_GETFL)|O_NONBLOCK);
    uint8_t buffer[32768];int result=0;
    while(!terminating){
        struct pollfd in={peer,POLLIN,0};if(poll(&in,1,100)<=0)continue;
        ssize_t count=read(peer,buffer,sizeof(buffer));if(!count)break;if(count<0){result=2;break;}
        ssize_t offset=0;int64_t deadline=av_gettime_relative()+5000000;
        while(offset<count&&!terminating){
            struct pollfd out={STDOUT_FILENO,POLLOUT,0};if(poll(&out,1,25)<=0){if(av_gettime_relative()>deadline){result=2;terminating=1;}continue;}
            ssize_t written=write(STDOUT_FILENO,buffer+offset,(size_t)(count-offset));
            if(written<0){if(errno==EINTR||errno==EAGAIN)continue;result=2;terminating=1;break;}offset+=written;
        }
    }
    close(peer);return result;
}

int main(int argc,char **argv){
    pid_t owner=getppid();
    if(prctl(PR_SET_PDEATHSIG,SIGTERM)||getppid()!=owner)return 2;
    signal(SIGTERM,signal_stop);signal(SIGINT,signal_stop);signal(SIGPIPE,SIG_IGN);
    if(argc==2&&!strcmp(argv[1],"--sink"))return sink_mode();
    if((argc<5||argc>8)||(strcmp(argv[2],"libx264")&&strcmp(argv[2],"h264_qsv")))return 2;
    if(argc>=6&&strcmp(argv[5],"auto")&&strcmp(argv[5],"off"))return 2;
    int keyframes=0,gpu=0;
    for(int i=6;i<argc;i++){
        if(!strcmp(argv[i],"--keyframes")&&!keyframes)keyframes=1;
        else if(!strcmp(argv[i],"--gpu")&&!gpu)gpu=1;
        else return 2;
    }
    if(gpu&&strcmp(argv[2],"h264_qsv"))return 2;
    char *end;errno=0;long audio_index=strtol(argv[3],&end,10);if(errno||end==argv[3]||*end||audio_index<0||audio_index>127)return 2;
    errno=0;long rate=strtol(argv[4],&end,10);if(errno||end==argv[4]||*end||rate<250||rate>50000)return 2;
    struct stat original;if(lstat(argv[1],&original)||!S_ISREG(original.st_mode))return 2;
    signal(SIGTERM,signal_stop);signal(SIGINT,signal_stop);signal(SIGPIPE,SIG_IGN);fcntl(STDIN_FILENO,F_SETFL,fcntl(STDIN_FILENO,F_GETFL)|O_NONBLOCK);
    av_log_set_level(AV_LOG_ERROR);int64_t boot=av_gettime_relative();AVFormatContext *input=NULL;
    checked(avformat_open_input(&input,argv[1],NULL,NULL),"open source");checked(avformat_find_stream_info(input,NULL),"source info");
    int vi=av_find_best_stream(input,AVMEDIA_TYPE_VIDEO,-1,-1,NULL,0);checked(vi,"video");
    if(audio_index>=(long)input->nb_streams||input->streams[audio_index]->codecpar->codec_type!=AVMEDIA_TYPE_AUDIO)return 2;
    AVStream *video=input->streams[vi],*sound=input->streams[audio_index];
    if(gpu&&video->codecpar->codec_id!=AV_CODEC_ID_MPEG2VIDEO)return 2;
    AVBufferRef *hardware=NULL;
    if(gpu){AVDictionary *device=NULL;av_dict_set(&device,"child_device","/dev/dri/renderD128",0);checked(av_hwdevice_ctx_create(&hardware,AV_HWDEVICE_TYPE_QSV,NULL,device,0),"QSV decoder device");av_dict_free(&device);}
    const AVCodec *decode_codec=gpu?avcodec_find_decoder_by_name("mpeg2_qsv"):avcodec_find_decoder(video->codecpar->codec_id);if(!decode_codec)return 2;
    AVCodecContext *decoder=avcodec_alloc_context3(decode_codec);
    checked(avcodec_parameters_to_context(decoder,video->codecpar),"video parameters");decoder->thread_count=2;decoder->pkt_timebase=video->time_base;
    AVDictionary *decoder_options=NULL;
    if(gpu){decoder->hw_device_ctx=av_buffer_ref(hardware);decoder->get_format=only_qsv;decoder->extra_hw_frames=16;av_dict_set(&decoder_options,"async_depth","1",0);}
    checked(avcodec_open2(decoder,decoder->codec,&decoder_options),"video decoder");if(av_dict_count(decoder_options))return 2;av_dict_free(&decoder_options);
    const AVCodec *codec=avcodec_find_encoder_by_name(argv[2]);if(!codec)return 2;AVCodecContext *encoder=avcodec_alloc_context3(codec);
    AVRational fps=av_guess_frame_rate(input,video,NULL);if(fps.num<=0||fps.den<=0||decoder->width>1920||decoder->height>1080)return 2;
    encoder->width=decoder->width;encoder->height=decoder->height;encoder->framerate=fps;encoder->time_base=av_inv_q(fps);
    encoder->sample_aspect_ratio=video->sample_aspect_ratio;
    encoder->color_range=decoder->color_range;encoder->colorspace=decoder->colorspace;encoder->color_primaries=decoder->color_primaries;encoder->color_trc=decoder->color_trc;
    encoder->pix_fmt=gpu?AV_PIX_FMT_QSV:!strcmp(argv[2],"h264_qsv")?AV_PIX_FMT_NV12:AV_PIX_FMT_YUV420P;encoder->bit_rate=rate*1000;encoder->gop_size=60;encoder->max_b_frames=0;encoder->thread_count=2;
    AVDictionary *options=NULL;
    if(!strcmp(argv[2],"h264_qsv")){if(!hardware){AVDictionary *device=NULL;av_dict_set(&device,"child_device","/dev/dri/renderD128",0);checked(av_hwdevice_ctx_create(&hardware,AV_HWDEVICE_TYPE_QSV,NULL,device,0),"QSV device");av_dict_free(&device);}encoder->hw_device_ctx=av_buffer_ref(hardware);av_dict_set(&options,"async_depth","1",0);av_dict_set(&options,"look_ahead","0",0);av_dict_set(&options,"forced_idr","1",0);}
    else{av_dict_set(&options,"preset","ultrafast",0);av_dict_set(&options,"tune","zerolatency",0);av_dict_set(&options,"forced-idr","1",0);}
    AVFrame *decoded=av_frame_alloc(),*raw=av_frame_alloc(),*converted=av_frame_alloc();AVPacket *packet=av_packet_alloc(),*encoded=av_packet_alloc();struct SwsContext *scale=NULL;
    if(!decoded||!raw||!converted||!packet||!encoded)return 2;
    if(gpu){
        int boot_ready=0;int64_t deadline=av_gettime_relative()+5000000;
        while(!boot_ready&&av_gettime_relative()<deadline&&!control()){
            int result=av_read_frame(input,packet);checked(result,"GPU boot input");
            if(packet->stream_index==vi){
                checked(avcodec_send_packet(decoder,packet),"GPU boot decode");
                result=avcodec_receive_frame(decoder,raw);
                if(result>=0){
                    if(raw->format!=AV_PIX_FMT_QSV||!raw->hw_frames_ctx)return 2;
                    Deinterlace boot_filter={0};boot_filter.gpu=1;boot_filter.disabled=argc>=6&&!strcmp(argv[5],"off");boot_filter.input_time_base=video->time_base;boot_filter.aspect=encoder->sample_aspect_ratio;boot_filter.frame_rate=fps;
                    filter_open(&boot_filter,raw);
                    AVBufferRef *frames=av_buffersink_get_hw_frames_ctx(boot_filter.sink);if(!frames)return 2;
                    encoder->hw_frames_ctx=av_buffer_ref(frames);if(!encoder->hw_frames_ctx)return 2;
                    avfilter_graph_free(&boot_filter.graph);av_frame_unref(raw);boot_ready=1;
                }else if(result!=AVERROR(EAGAIN))checked(result,"GPU boot frame");
            }
            av_packet_unref(packet);
        }
        if(!boot_ready)return 2;
    }else{converted->format=encoder->pix_fmt;converted->width=encoder->width;converted->height=encoder->height;checked(av_frame_get_buffer(converted,32),"video frame");}
    checked(avcodec_open2(encoder,codec,&options),"video encoder");if(av_dict_count(options))return 2;av_dict_free(&options);
    int64_t origin=input->start_time==AV_NOPTS_VALUE?0:input->start_time,clock=0;unsigned long long last_request=0;
    printf("{\"event\":\"ready\",\"pid\":%ld,\"openMs\":%.3f,\"videoEncoderOpenCount\":1,\"libavcodec\":%u,\"audioIndex\":%ld,\"audioCodec\":\"aac\",\"hardwareDecode\":%s,\"hardwareFilter\":%s}\n",(long)getpid(),ms(boot),avcodec_version(),audio_index,gpu?"true":"false",gpu?"true":"false");fflush(stdout);
    while(!terminating){
        while(!control()){struct pollfd p={STDIN_FILENO,POLLIN,0};poll(&p,1,100);}
        if(terminating)break;
        if(!strcmp(command,"quit"))break;
        unsigned long long request;double seconds;int port,limit;char extra,request_text[32];
        if(sscanf(command,"seek %31s %lf %d %d %c",request_text,&seconds,&port,&limit,&extra)!=4){fprintf(stderr,"worker malformed seek command\n");return 2;}
        errno=0;request=strtoull(request_text,&end,10);
        if(errno||end==request_text||*end||strspn(request_text,"0123456789")!=strlen(request_text)||request<=last_request||!isfinite(seconds)||seconds<0||seconds>86400*30||port<1024||port>65535||limit<0||limit>18000||!unchanged(argv[1],&original)){fprintf(stderr,"worker refused seek identity/bounds/source\n");return 2;}
        last_request=request;pending=0;command_size=0;
        int64_t begin=av_gettime_relative(),target=origin+(int64_t)(seconds*AV_TIME_BASE),preroll=target-3000000;if(preroll<origin)preroll=origin;
        checked(av_seek_frame(input,vi,av_rescale_q(preroll,AV_TIME_BASE_Q,video->time_base),AVSEEK_FLAG_BACKWARD),"seek");avcodec_flush_buffers(decoder);
        PacketPreroll queue={0};double scan_ms=0;
        if(keyframes&&video->codecpar->codec_id==AV_CODEC_ID_MPEG2VIDEO){
            int64_t scan_begin=av_gettime_relative();
            int scanned=preroll_scan(&queue,input,vi,(int)audio_index,target);
            scan_ms=ms(scan_begin);
            if(scanned<0){
                preroll_clear(&queue);
                if(control())break;
                // No media epoch exists yet: bounded scan fallback cannot
                // replay bytes already exposed to a client.
                checked(av_seek_frame(input,vi,av_rescale_q(preroll,AV_TIME_BASE_Q,video->time_base),AVSEEK_FLAG_BACKWARD),"bounded preroll fallback");
            }
        }
        Wire wire={connect_loopback(port),0,0};if(wire.fd<0){fprintf(stderr,"worker loopback connection failed errno=%d\n",errno);return 2;}
        AVFormatContext *output=NULL;checked(avformat_alloc_output_context2(&output,NULL,"mpegts",NULL),"mux context");
        uint8_t *buffer=av_malloc(32768);if(!buffer)return 2;output->pb=avio_alloc_context(buffer,32768,1,&wire,NULL,wire_write,NULL);if(!output->pb)return 2;
        output->flags|=AVFMT_FLAG_CUSTOM_IO;output->max_delay=0;
        AVStream *ov=avformat_new_stream(output,NULL),*oa=avformat_new_stream(output,NULL);if(!ov||!oa)return 2;
        checked(avcodec_parameters_from_context(ov->codecpar,encoder),"video stream");ov->time_base=encoder->time_base;
        Audio audio;audio_open(&audio,sound);checked(avcodec_parameters_from_context(oa->codecpar,audio.encoder),"AAC stream");oa->time_base=audio.encoder->time_base;
        AVDictionary *mux=NULL;av_dict_set(&mux,"mpegts_flags","+resend_headers+initial_discontinuity",0);av_dict_set(&mux,"flush_packets","1",0);
        checked(avformat_write_header(output,&mux),"mux header");av_dict_free(&mux);
        int frames=0,written=0,captions=0,stale=0,failure=0,eof=0,preroll_errors=0;int64_t base=clock,first_source=AV_NOPTS_VALUE,last_source=AV_NOPTS_VALUE;double first=-1;
        PacketCaptions *packet_captions=gpu?calloc(1,sizeof(*packet_captions)):NULL;if(gpu&&!packet_captions)return 2;
        int gpu_frames=0,software_frames=0;
        Deinterlace filter={0};filter.gpu=gpu;filter.input_time_base=video->time_base;filter.aspect=encoder->sample_aspect_ratio;filter.frame_rate=fps;filter.disabled=argc>=6&&!strcmp(argv[5],"off");
        while(!control()&&(!limit||written<limit)){
            if(!unchanged(argv[1],&original)){failure=AVERROR_INVALIDDATA;break;}
            int result=preroll_read(&queue,input,packet);
            if(result==AVERROR_EOF){eof=1;av_packet_unref(packet);packet->stream_index=vi;}
            else if(result<0){failure=result;break;}
            if(packet->stream_index==(int)audio_index)failure=audio_packet(&audio,packet,sound,target,output,oa);
            else if(packet->stream_index==vi){
                if(gpu&&!eof){failure=caption_packet(packet_captions,packet);if(failure<0)break;}
                int submitted=avcodec_send_packet(decoder,eof?NULL:packet);
                // A binary TS seek can begin before its next sequence header.
                // Bound this allowance to preroll BEFORE any current frame;
                // corruption after presentation is never silently ignored.
                if(submitted==AVERROR_INVALIDDATA&&!eof&&first_source==AV_NOPTS_VALUE&&preroll_errors++<64){av_packet_unref(packet);continue;}
                if(submitted<0){failure=submitted;break;}
                while((result=video_next(&filter,decoder,raw,decoded,eof))>=0){
                    if(decoded->pts==AV_NOPTS_VALUE){failure=AVERROR_INVALIDDATA;break;}
                    int64_t source=us(decoded->pts,filter.time_base);
                    if(gpu){
                        if(decoded->format!=AV_PIX_FMT_QSV||!decoded->hw_frames_ctx){failure=AVERROR_INVALIDDATA;break;}
                        gpu_frames++;failure=caption_filtered_frame(packet_captions,decoded,video->time_base,filter.time_base);if(failure<0)break;
                    }
                    if(source<target){av_frame_unref(decoded);continue;}
                    if(first_source==AV_NOPTS_VALUE&&source-target>150000){failure=AVERROR_INVALIDDATA;break;}
                    if(decoded->width!=encoder->width||decoded->height!=encoder->height){failure=AVERROR_INVALIDDATA;break;}
                    if(first_source==AV_NOPTS_VALUE)first_source=source;
                    last_source=source;
                    AVFrame *submission=decoded;
                    if(!gpu){
                        software_frames++;scale=sws_getCachedContext(scale,decoded->width,decoded->height,decoded->format,encoder->width,encoder->height,encoder->pix_fmt,SWS_BILINEAR,NULL,NULL,NULL);if(!scale)return 2;
                        checked(av_frame_make_writable(converted),"writable video");sws_scale(scale,(const uint8_t*const*)decoded->data,decoded->linesize,0,decoded->height,converted->data,converted->linesize);
                        av_frame_remove_side_data(converted,AV_FRAME_DATA_A53_CC);AVFrameSideData *cc=av_frame_get_side_data(decoded,AV_FRAME_DATA_A53_CC);
                        if(cc){AVFrameSideData *copy=av_frame_new_side_data(converted,AV_FRAME_DATA_A53_CC,cc->size);if(!copy)return 2;memcpy(copy->data,cc->data,cc->size);}
                        submission=converted;
                    }
                    if(av_frame_get_side_data(submission,AV_FRAME_DATA_A53_CC))captions++;
                    submission->pts=clock++;submission->pict_type=frames++?AV_PICTURE_TYPE_NONE:AV_PICTURE_TYPE_I;checked(avcodec_send_frame(encoder,submission),"video encode");
                    while((result=avcodec_receive_packet(encoder,encoded))>=0){
                        if(encoded->pts<base){stale++;av_packet_unref(encoded);continue;}
                        if(!written&&!(encoded->flags&AV_PKT_FLAG_KEY)){failure=AVERROR_INVALIDDATA;break;}
                        encoded->pts-=base;encoded->dts-=base;av_packet_rescale_ts(encoded,encoder->time_base,ov->time_base);encoded->stream_index=ov->index;
                        int64_t video_offset=av_rescale_q(first_source-target,AV_TIME_BASE_Q,ov->time_base);encoded->pts+=video_offset;encoded->dts+=video_offset;
                        failure=av_interleaved_write_frame(output,encoded);av_packet_unref(encoded);if(failure<0)break;
                        written++;avio_flush(output->pb);if(output->pb->error<0){failure=output->pb->error;break;}if(first<0)first=ms(begin);
                    }
                    av_frame_unref(decoded);if(failure<0||(limit&&written>=limit)||control())break;
                    if(result!=AVERROR(EAGAIN)&&result!=AVERROR_EOF)checked(result,"video receive");
                }
                if(result!=AVERROR(EAGAIN)&&result!=AVERROR_EOF&&failure>=0)failure=result;
            }
            av_packet_unref(packet);if(failure<0||eof)break;
        }
        // Natural source EOF is a real drain, not a seek. Release the hardware
        // afterwards: QSV does not advertise AV_CODEC_CAP_ENCODER_FLUSH, so a
        // drained encoder cannot honestly be called reusable for a new Watch.
        // Active seeks above retain it without sending NULL to the encoder.
        if(eof&&!control()&&failure>=0){
            failure=avcodec_send_frame(encoder,NULL);
            if(failure>=0){int result;
                while((result=avcodec_receive_packet(encoder,encoded))>=0){
                    if(encoded->pts<base){stale++;av_packet_unref(encoded);continue;}
                    encoded->pts-=base;encoded->dts-=base;av_packet_rescale_ts(encoded,encoder->time_base,ov->time_base);encoded->stream_index=ov->index;
                    int64_t video_offset=av_rescale_q(first_source-target,AV_TIME_BASE_Q,ov->time_base);encoded->pts+=video_offset;encoded->dts+=video_offset;
                    failure=av_interleaved_write_frame(output,encoded);av_packet_unref(encoded);if(failure<0)break;written++;
                }
                if(result!=AVERROR_EOF&&result!=AVERROR(EAGAIN)&&failure>=0)failure=result;
            }
        }
        if(!written&&failure>=0)failure=AVERROR_INVALIDDATA;
        if(!control()&&failure>=0){failure=audio_frames(&audio,output,oa,1);if(failure>=0)failure=av_write_trailer(output);avio_flush(output->pb);}
        printf("{\"event\":\"epoch_end\",\"requestId\":%llu,\"pid\":%ld,\"firstPacketMs\":%.3f,\"firstSourceSeconds\":%.6f,\"lastSourceSeconds\":%.6f,\"sourceFrameRate\":%.9f,\"submittedVideoFrames\":%d,\"videoPackets\":%d,\"audioPackets\":%d,\"captionFrames\":%d,\"discardedOldPackets\":%d,\"bytes\":%" PRIu64 ",\"interrupted\":%s,\"eof\":%s,\"failure\":%d,\"videoEncoderOpenCount\":1,\"keyframePreroll\":%s,\"prerollKeySeconds\":%.6f,\"compressedScanMs\":%.3f}\n",request,(long)getpid(),first,first_source==AV_NOPTS_VALUE?-1:(first_source-origin)/(double)AV_TIME_BASE,last_source==AV_NOPTS_VALUE?-1:(last_source-origin)/(double)AV_TIME_BASE,av_q2d(fps),frames,written,audio.emitted,captions,stale,wire.bytes,wire.interrupted||pending||terminating?"true":"false",eof?"true":"false",failure,queue.compacted?"true":"false",queue.compacted?(queue.key_us-origin)/(double)AV_TIME_BASE:-1,scan_ms);fflush(stdout);
        if(gpu)fprintf(stderr,"GPU epoch=%llu qsv_frames=%d software_frames=%d unmatched_caption_packets=%d\n",request,gpu_frames,software_frames,packet_captions->count);
        close(wire.fd);audio_close(&audio);free(packet_captions);preroll_clear(&queue);avfilter_graph_free(&filter.graph);av_freep(&output->pb->buffer);avio_context_free(&output->pb);avformat_free_context(output);
        if(eof)break;
    }
    av_packet_free(&packet);av_packet_free(&encoded);av_frame_free(&decoded);av_frame_free(&raw);av_frame_free(&converted);sws_freeContext(scale);avcodec_free_context(&decoder);avcodec_free_context(&encoder);av_buffer_unref(&hardware);avformat_close_input(&input);
    if(terminating)fprintf(stderr,"worker stop signal_or_stdin_eof=%d command_error=%d\n",(int)terminating,command_error);
    return command_error?2:0;
}
