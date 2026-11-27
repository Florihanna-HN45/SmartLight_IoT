#include "mesh_core.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

#define AIRQ 512
typedef struct {uint8_t payload[MESH_FRAME_SIZE],src,next,high;} message_t;
typedef struct {mesh_core_t core;mesh_io_t io;uint8_t pwm,received_cmd;uint16_t seq;uint8_t got_status,confirmed_pwm,confirmed_path;uint16_t confirmed_seq;} radio_t;
static radio_t nodes[MESH_NODES];
static message_t air[AIRQ];static unsigned head,tail;
static uint8_t offline[MESH_NODES];static uint32_t tick_ms;
static uint32_t total_drop,high_sent;

static int send_cb(const uint8_t *p,uint8_t len,uint8_t high,void *user)
{
    radio_t *r=(radio_t *)user;
    int16_t next;
    if (len!=MESH_FRAME_SIZE || !mesh_frame_valid(p,len)) return -1;
    next=p[5];
    assert(next>=0 && next<(int16_t)MESH_NODES);
    if (high) high_sent++;
    if (offline[r->core.id] || offline[next]) {total_drop++;return 0;}
    assert(tail-head<AIRQ);
    message_t *m=&air[tail%AIRQ];memcpy(m->payload,p,len);
    m->src=r->core.id;m->next=(uint8_t)next;m->high=high;tail++;
    return 0;
}
static void command_cb(uint8_t src,uint8_t pwm,uint16_t seq,void *user)
{
    radio_t *r=(radio_t*)user;assert(src==0 && r->core.id!=0);
    r->pwm=pwm;r->received_cmd++;r->seq=seq;
    int rc=mesh_status(&r->core,pwm,3800U,3300U,3290U,2U,seq,tick_ms);
    assert(rc==0);
}
static void status_cb(const mesh_status_t *s,void *user)
{
    radio_t *r=(radio_t*)user;
    assert(r->core.id==0);
    r->got_status=1;r->confirmed_pwm=s->pwm;r->confirmed_seq=s->confirmed_seq;r->confirmed_path=s->path_mask;
    assert(s->path_mask & (1U<<s->src));
    assert(s->battery_mv==3800U);
}
static void setup(void)
{
    memset(nodes,0,sizeof(nodes));memset(offline,0,sizeof(offline));
    head=tail=0;tick_ms=0;total_drop=high_sent=0;
    for (int n=0;n<(int)MESH_NODES;n++) {
        radio_t *r=&nodes[n];mesh_init(&r->core,(uint8_t)n);
        r->io.tx=send_cb;r->io.command=command_cb;r->io.status=status_cb;r->io.user=r;
    }
}
static void run_sim(uint32_t max_time)
{
    for (tick_ms=0;tick_ms<max_time;tick_ms+=10) {
        for (int n=0;n<(int)MESH_NODES;n++) if (!offline[n]) mesh_tick(&nodes[n].core,tick_ms,&nodes[n].io);
        while (tail!=head) {
            message_t m=air[head%AIRQ];head++;
            if (!offline[m.next]) mesh_receive(&nodes[m.next].core,m.payload,MESH_FRAME_SIZE,-64,
                                              tick_ms,&nodes[m.next].io);
        }
        if (nodes[0].got_status) return;
    }
}
static void normal_path(void)
{
    uint16_t seq=0;setup();
    assert(mesh_command(&nodes[0].core,5U,70U,0,&seq)==0);
    run_sim(25000);
    assert(nodes[5].pwm==70U && nodes[5].received_cmd==1);
    assert(nodes[0].got_status && nodes[0].confirmed_pwm==70U && nodes[0].confirmed_seq==seq);
    assert(nodes[1].core.relay_count>=1 && nodes[2].core.relay_count>=1 && nodes[3].core.relay_count>=1 && nodes[4].core.relay_count>=1);
    assert(total_drop==0 && high_sent==0 && nodes[0].confirmed_path==0x3FU);
    printf("PASS normal 0>1>2>3>4>5 and return, seq=%u\n",seq);
}
static void lost_node3(void)
{
    uint16_t seq=0;setup();offline[3]=1;
    assert(mesh_command(&nodes[0].core,5U,70U,0,&seq)==0);
    run_sim(35000);
    assert(nodes[0].got_status && nodes[5].pwm==70U);
    assert(nodes[2].core.bypass_count>=1);
    assert(nodes[4].core.bypass_count>=1);
    assert(total_drop>=6 && high_sent>=2);
    assert(nodes[0].confirmed_seq==seq && nodes[0].confirmed_path==0x37U);
    printf("PASS Node3 off: 2 bypass to 4, 4 bypass to 2, ACK both directions; drops=%lu\n",(unsigned long)total_drop);
}
static void one_hop_fails_other_nodes(void)
{
    for (uint8_t bad=1;bad<=4U;bad++) {
        uint16_t seq=0;setup();offline[bad]=1;
        assert(mesh_command(&nodes[0].core,5U,70U,0,&seq)==0);
        run_sim(35000);
        assert(nodes[0].got_status && nodes[0].confirmed_seq==seq);
        assert((nodes[0].confirmed_path & (1U<<bad))==0U);
        assert(nodes[0].confirmed_path & (1U<<5));
    }
    printf("PASS each single relay failure (Node 1,2,3,4) and reverse status\n");
}
static void crc_and_no_route(void)
{
    uint16_t seq=0;setup();offline[5]=1;
    assert(mesh_command(&nodes[0].core,5U,70U,0,&seq)==0);
    run_sim(30000);
    assert(!nodes[0].got_status);
    assert(nodes[4].core.route_fail>0);
    uint8_t f[MESH_FRAME_SIZE]={0};f[0]=0xA7;f[1]=2;f[2]=1;
    mesh_receive(&nodes[1].core,f,MESH_FRAME_SIZE,-80,tick_ms,&nodes[1].io);
    assert(nodes[1].core.crc_error>=1);
    assert(mesh_next_hop(2,4,0)==3 && mesh_next_hop(2,4,1)==4);
    assert(mesh_next_hop(4,0,0)==3 && mesh_next_hop(4,0,1)==2);
    assert(mesh_next_hop(4,5,1)==-1);
    printf("PASS retry exhaustion/no bypass beyond destination/CRC reject\n");
}
int main(void) {normal_path();lost_node3();one_hop_fails_other_nodes();crc_and_no_route();return 0;}
