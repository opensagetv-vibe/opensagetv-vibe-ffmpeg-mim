/* Qualification-only compressed preroll compaction, no on-disk source cache.
 * Keep a bounded packet queue beginning at the latest independently headed
 * MPEG2 keyframe before the target. Decoding remains accurate; this is not
 * -noaccurate_seek and never exposes bytes before deciding the queue policy. */
#define PREROLL_PACKETS 2048
#define PREROLL_BYTES (16u*1024u*1024u)
typedef struct {AVPacket *packets[PREROLL_PACKETS];int count,next;size_t bytes;int compacted;int64_t key_us;} PacketPreroll;
static void preroll_clear(PacketPreroll *queue){
    for(int i=0;i<queue->count;i++)av_packet_free(&queue->packets[i]);
    memset(queue,0,sizeof(*queue));
}
static int mpeg2_sequence_header(const AVPacket *packet){
    for(int i=0;i+3<packet->size;i++)
        if(!packet->data[i]&&!packet->data[i+1]&&packet->data[i+2]==1&&packet->data[i+3]==0xb3)return 1;
    return 0;
}
static void preroll_before_key(PacketPreroll *queue,AVFormatContext *input,int audio_index,int64_t key_us){
    int count=0;size_t bytes=0;
    for(int i=0;i<queue->count;i++){
        AVPacket *packet=queue->packets[i];
        int keep=packet->stream_index==audio_index&&packet->pts!=AV_NOPTS_VALUE&&
            us(packet->pts+packet->duration,input->streams[audio_index]->time_base)>=key_us-200000;
        if(keep){queue->packets[count++]=packet;bytes+=(size_t)packet->size;}
        else av_packet_free(&packet);
    }
    queue->count=count;queue->bytes=bytes;
}
static int preroll_scan(PacketPreroll *queue,AVFormatContext *input,int vi,int audio_index,int64_t target){
    AVPacket *packet=av_packet_alloc();if(!packet)return AVERROR(ENOMEM);
    int result=0;int scanned=0;int64_t deadline=av_gettime_relative()+2000000;
    for(;;){
        if(control()){result=AVERROR_EXIT;break;}
        if(++scanned>32768||av_gettime_relative()>deadline){result=AVERROR(ETIMEDOUT);break;}
        result=av_read_frame(input,packet);if(result<0)break;
        if(packet->stream_index!=vi&&packet->stream_index!=audio_index){av_packet_unref(packet);continue;}
        int video=packet->stream_index==vi;
        int64_t timestamp=packet->pts==AV_NOPTS_VALUE?AV_NOPTS_VALUE:us(packet->pts,input->streams[packet->stream_index]->time_base);
        if(video&&(packet->flags&AV_PKT_FLAG_KEY)&&timestamp!=AV_NOPTS_VALUE&&timestamp<=target&&mpeg2_sequence_header(packet)){
            preroll_before_key(queue,input,audio_index,timestamp);queue->compacted=1;queue->key_us=timestamp;
        }
        if(queue->count>=PREROLL_PACKETS||(size_t)packet->size>PREROLL_BYTES-queue->bytes){result=AVERROR(ENOSPC);break;}
        AVPacket *copy=av_packet_clone(packet);if(!copy){result=AVERROR(ENOMEM);break;}
        queue->packets[queue->count++]=copy;queue->bytes+=(size_t)packet->size;
        int64_t decode_time=packet->dts==AV_NOPTS_VALUE?timestamp:us(packet->dts,input->streams[packet->stream_index]->time_base);
        av_packet_unref(packet);
        if(video&&decode_time!=AV_NOPTS_VALUE&&decode_time>=target){result=0;break;}
    }
    av_packet_free(&packet);
    return result==AVERROR_EOF?0:result;
}
static int preroll_read(PacketPreroll *queue,AVFormatContext *input,AVPacket *packet){
    if(queue->next<queue->count){
        AVPacket *saved=queue->packets[queue->next];queue->packets[queue->next++]=NULL;
        av_packet_move_ref(packet,saved);av_packet_free(&saved);return 0;
    }
    return av_read_frame(input,packet);
}
