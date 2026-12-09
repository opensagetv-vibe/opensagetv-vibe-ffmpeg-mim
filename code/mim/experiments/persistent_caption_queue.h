/* Authored MPEG2 A/53 packet-to-presentation matching. QSV decoding does not
 * export the software MPEG2 decoder's A53 side data. No CPU video decoder is
 * used here: preserve bounded GA94 tuples at their exact demux packet PTS. */
#define CAPTION_ENTRIES 64
#define CAPTION_BYTES 6000
typedef struct {int64_t pts;int size;uint8_t data[CAPTION_BYTES];} PacketCaption;
typedef struct {PacketCaption entries[CAPTION_ENTRIES];int count;} PacketCaptions;
static int caption_packet(PacketCaptions *queue,const AVPacket *packet){
    PacketCaption *entry=NULL;
    for(int i=0;i+11<packet->size;i++){
        const uint8_t *p=packet->data+i;
        if(p[0]||p[1]||p[2]!=1||p[3]!=0xb2||memcmp(p+4,"GA94",4)||p[8]!=3)continue;
        if(!(p[9]&0x40))continue;
        int bytes=(p[9]&31)*3;if(!bytes)continue;
        if(packet->pts==AV_NOPTS_VALUE||i+12+bytes>packet->size||p[11+bytes]!=0xff)return AVERROR_INVALIDDATA;
        if(!entry){
            for(int j=0;j<queue->count;j++)if(queue->entries[j].pts==packet->pts){entry=&queue->entries[j];break;}
            if(!entry){if(queue->count>=CAPTION_ENTRIES)return AVERROR(ENOSPC);entry=&queue->entries[queue->count++];entry->pts=packet->pts;entry->size=0;}
        }
        if(entry->size>CAPTION_BYTES-bytes)return AVERROR(ENOSPC);
        memcpy(entry->data+entry->size,p+11,(size_t)bytes);entry->size+=bytes;i+=11+bytes;
    }
    return 0;
}
static int caption_frame(PacketCaptions *queue,AVFrame *frame,int64_t pts){
    for(int i=0;i<queue->count;i++){
        PacketCaption *entry=&queue->entries[i];
        // Hardware timestamp rescaling can round one90kHz tick, not a frame.
        if(llabs(entry->pts-pts)>1)continue;
        av_frame_remove_side_data(frame,AV_FRAME_DATA_A53_CC);
        AVFrameSideData *side=av_frame_new_side_data(frame,AV_FRAME_DATA_A53_CC,(size_t)entry->size);
        if(!side)return AVERROR(ENOMEM);
        memcpy(side->data,entry->data,(size_t)entry->size);
        memmove(entry,entry+1,(size_t)(queue->count-i-1)*sizeof(*entry));queue->count--;return 0;
    }
    return 0;
}

/* VPP publishes frame-rate ticks, which can quantize the original 90kHz PTS.
 * Match the same deterministic rescaling, never a +/- one-frame tolerance.
 * Ambiguous source timestamps must not silently attach the wrong caption. */
static int caption_filtered_frame(PacketCaptions *queue,AVFrame *frame,AVRational source_time_base,AVRational filtered_time_base){
    int match=-1;
    for(int i=0;i<queue->count;i++){
        if(av_rescale_q(queue->entries[i].pts,source_time_base,filtered_time_base)!=frame->pts)continue;
        if(match>=0)return AVERROR_INVALIDDATA;
        match=i;
    }
    return match<0?0:caption_frame(queue,frame,queue->entries[match].pts);
}
