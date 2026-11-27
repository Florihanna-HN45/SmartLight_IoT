#include "mesh_core.h"
#include <stdint.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>
static int dummy_send(const uint8_t *p,uint8_t len,uint8_t high,void *user)
{
    (void)p;(void)len;(void)high;(void)user;return 0;
}
static void make_cmd(uint8_t *p,uint16_t seq,uint8_t dest)
{
    uint16_t crc;
    memset(p,0,MESH_FRAME_SIZE);
    p[0]=0xA7;p[1]=0x04;p[2]=MESH_TYPE_CMD;p[3]=0;p[4]=dest;p[5]=1;p[6]=0;
    p[7]=(uint8_t)seq;p[8]=(uint8_t)(seq>>8);p[9]=10;p[11]=70;p[23]=0xA5;
    crc=mesh_crc16(p,24);p[24]=(uint8_t)crc;p[25]=(uint8_t)(crc>>8);
    assert(mesh_frame_valid(p,MESH_FRAME_SIZE));
}
int main(void)
{
    mesh_core_t core;
    mesh_io_t io={0};
    uint8_t p[MESH_FRAME_SIZE];
    mesh_init(&core,1);io.tx=dummy_send;
    /* New CMD for Node 5 passes earlier than delayed CMD for Node 4. */
    make_cmd(p,100,5);mesh_receive(&core,p,MESH_FRAME_SIZE,-65,100,&io);
    assert(core.relay_count==1);
    make_cmd(p,99,4);mesh_receive(&core,p,MESH_FRAME_SIZE,-65,110,&io);
    assert(core.relay_count==2); /* Neither order suppresses another target. */
    mesh_receive(&core,p,MESH_FRAME_SIZE,-65,120,&io);
    assert(core.relay_count==2 && core.duplicate==1);
    /* An older protocol version must be refused so mixed six-node builds fail fast. */
    make_cmd(p,101,4);p[1]=2;
    uint16_t crc=mesh_crc16(p,24);p[24]=(uint8_t)crc;p[25]=(uint8_t)(crc>>8);
    assert(!mesh_frame_valid(p,MESH_FRAME_SIZE));
    puts("PASS per-destination CMD deduplication and V1 reject");
    /* A permanently unsendable ACK must expire, or all relay work starves. */
    mesh_init(&core,1);
    make_cmd(p,102,5);
    mesh_receive(&core,p,MESH_FRAME_SIZE,-65,1,&io);
    assert(core.ack[0].used && core.tx[0].used);
    /* Aging the ACK is sufficient even if the CPU never sent it. */
    mesh_tick(&core,MESH_ACK_MAX_AGE_MS+2,&io);
    assert(!core.ack[0].used);
    puts("PASS expired ACK cannot freeze forwarding queue");
    return 0;
}
