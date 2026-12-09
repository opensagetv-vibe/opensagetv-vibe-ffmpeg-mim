#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <libavcodec/avcodec.h>
#include "persistent_caption_queue.h"

int main(void){
    PacketCaptions *queue=calloc(1,sizeof(*queue));assert(queue);
    uint8_t data[]={0,0,1,0xb2,'G','A','9','4',3,0xc1,0xff,0xfc,0x94,0x2c,0xff};
    AVPacket packet={0};packet.data=data;packet.size=sizeof(data);packet.pts=100;
    assert(!caption_packet(queue,&packet)&&queue->count==1);
    AVFrame *frame=av_frame_alloc();assert(frame);
    assert(!caption_frame(queue,frame,102)&&queue->count==1&&!av_frame_get_side_data(frame,AV_FRAME_DATA_A53_CC));
    assert(!caption_frame(queue,frame,101)&&queue->count==0);
    AVFrameSideData *side=av_frame_get_side_data(frame,AV_FRAME_DATA_A53_CC);assert(side&&side->size==3&&!memcmp(side->data,data+11,3));
    av_frame_unref(frame);
    packet.pts=200;assert(!caption_packet(queue,&packet));packet.pts=150;assert(!caption_packet(queue,&packet));
    assert(!caption_frame(queue,frame,150)&&queue->count==1&&queue->entries[0].pts==200);av_frame_unref(frame);
    data[9]=0xdf;assert(caption_packet(queue,&packet)<0&&queue->count==1);data[9]=0xc1;
    packet.pts=AV_NOPTS_VALUE;assert(caption_packet(queue,&packet)<0);
    data[14]=0;packet.pts=300;assert(caption_packet(queue,&packet)<0);data[14]=0xff;
    memset(queue,0,sizeof(*queue));
    for(int i=0;i<CAPTION_ENTRIES;i++){packet.pts=i*100;assert(!caption_packet(queue,&packet));}
    packet.pts=CAPTION_ENTRIES*100;assert(caption_packet(queue,&packet)<0&&queue->count==CAPTION_ENTRIES);
    memset(queue,0,sizeof(*queue));packet.pts=1;
    for(int i=0;i<CAPTION_BYTES/3;i++)assert(!caption_packet(queue,&packet));
    assert(caption_packet(queue,&packet)<0&&queue->entries[0].size==CAPTION_BYTES);
    memset(queue,0,sizeof(*queue));av_frame_unref(frame);
    packet.pts=129129;assert(!caption_packet(queue,&packet));
    packet.pts=132132;assert(!caption_packet(queue,&packet));
    AVRational input={1,90000},output={1001,30000};
    frame->pts=42;assert(!caption_filtered_frame(queue,frame,input,output)&&queue->count==2);
    frame->pts=43;assert(!caption_filtered_frame(queue,frame,input,output)&&queue->count==1&&queue->entries[0].pts==132132);
    packet.pts=132133;assert(!caption_packet(queue,&packet));frame->pts=44;
    assert(caption_filtered_frame(queue,frame,input,output)==AVERROR_INVALIDDATA&&queue->count==2);
    av_frame_free(&frame);free(queue);return 0;
}
