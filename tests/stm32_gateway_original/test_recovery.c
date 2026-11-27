#include "mesh_core.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define AIR 1024U
struct wire {uint8_t f[MESH_FRAME_SIZE],receiver;};
typedef struct {
    mesh_core_t m;
    mesh_io_t io;
    uint8_t pwm;
    uint8_t cmds;
    uint16_t last_seq;
} dev_t;
static dev_t dev[MESH_NODES];
static struct wire q[AIR];
static unsigned head,tail;
static uint8_t offline[MESH_NODES];
static uint32_t tms;
static uint16_t confirmed_seq;
static uint8_t confirmed_pwm,confirmed_path;
static unsigned statuses;

static int tx(const uint8_t *f,uint8_t size,uint8_t high,void *user)
{
    dev_t *d=(dev_t*)user;
    uint8_t next=f[5];
    (void)high;
    assert(size==MESH_FRAME_SIZE && mesh_frame_valid(f,size));
    assert(next<MESH_NODES && tail-head<AIR);
    if (offline[d->m.id] || offline[next]) return 0; /* physically lost frame */
    struct wire *w=&q[tail++ % AIR];
    memcpy(w->f,f,size);w->receiver=next;
    return 0;
}
static void command(uint8_t src,uint8_t pwm,uint16_t seq,void *user)
{
    dev_t *d=(dev_t*)user;
    assert(src==0);
    d->cmds++;d->pwm=pwm;d->last_seq=seq;
    assert(mesh_status(&d->m,pwm,3750,2500,3290,2,seq,tms)==0);
}
static void status(const mesh_status_t *s,void *user)
{
    dev_t *d=(dev_t*)user;
    assert(d->m.id==0);
    statuses++;
    confirmed_seq=s->confirmed_seq;
    confirmed_pwm=s->pwm;
    confirmed_path=s->path_mask;
}
static void init(void)
{
    memset(dev,0,sizeof dev);memset(offline,0,sizeof offline);
    head=tail=0;tms=0;statuses=0;confirmed_seq=0;
    for (uint8_t i=0;i<MESH_NODES;i++) {
        dev_t *d=&dev[i];mesh_init(&d->m,i);
        d->io.tx=tx;d->io.command=command;d->io.status=status;d->io.user=d;
    }
}
static void step(void)
{
    for (uint8_t i=0;i<MESH_NODES;i++) if (!offline[i]) mesh_tick(&dev[i].m,tms,&dev[i].io);
    while (head!=tail) {
        struct wire w=q[head++ % AIR];
        if (!offline[w.receiver]) mesh_receive(&dev[w.receiver].m,w.f,MESH_FRAME_SIZE,-63,tms,&dev[w.receiver].io);
    }
    tms+=10U;
}
static void run_until(uint32_t deadline)
{
    while(tms<deadline) step();
}
static void wait_confirm(uint16_t seq,uint32_t window)
{
    uint32_t stop=tms+window;
    while(tms<stop && confirmed_seq!=seq) step();
    assert(confirmed_seq==seq);
}
static void outage_and_rejoin(void)
{
    uint16_t seq;init();offline[3]=1;
    assert(mesh_command(&dev[0].m,5,70,tms,&seq)==0);
    wait_confirm(seq,8000U);
    assert(dev[5].pwm==70U && confirmed_path==0x37U);
    assert((dev[2].m.link_down_mask & (1U<<3))!=0U);
    assert((dev[4].m.link_down_mask & (1U<<3))!=0U);
    run_until(tms+4500U);
    assert(dev[2].m.probe_sent>=1 && dev[4].m.probe_sent>=1);
    assert(dev[2].m.probe_ack==0 && dev[4].m.probe_ack==0);
    /* The bypass is still active while the failed node has no link. */
    offline[3]=0;
    uint32_t start=tms;
    while ((dev[2].m.link_down_mask&(1U<<3) || dev[4].m.link_down_mask&(1U<<3)) && tms-start<9000U) step();
    assert((dev[2].m.link_down_mask&(1U<<3))==0U);
    assert((dev[4].m.link_down_mask&(1U<<3))==0U);
    assert(dev[2].m.probe_ack>=2 && dev[4].m.probe_ack>=2);
    assert(dev[2].m.probe_recovered>=1 && dev[4].m.probe_recovered>=1);
    statuses=0;confirmed_seq=0;
    assert(mesh_command(&dev[0].m,5,0,tms,&seq)==0);
    wait_confirm(seq,8000U);
    assert(confirmed_pwm==0U && confirmed_path==0x3FU && statuses>0);
    printf("PASS offline Node3 -> bypass 2->4 / 4->2, probes every ~2s,\n"
           "     recovered -> original 2->3->4 and 4->3->2\n");
}
static void each_relay_outage_and_return(void)
{
    for (uint8_t bad=1;bad<=4;bad++) {
        uint16_t seq;
        init();offline[bad]=1;
        assert(mesh_command(&dev[0].m,5,70,tms,&seq)==0);
        wait_confirm(seq,8000U);
        assert(confirmed_path==(uint8_t)(0x3FU & (uint8_t)~(1U<<bad)));
        assert((dev[bad-1].m.link_down_mask&(1U<<bad))!=0U);
        assert((dev[bad+1].m.link_down_mask&(1U<<bad))!=0U);
        run_until(tms+4100U);
        assert(dev[bad-1].m.probe_sent>=1U && dev[bad+1].m.probe_sent>=1U);
        offline[bad]=0;
        uint32_t start=tms;
        while (((dev[bad-1].m.link_down_mask|dev[bad+1].m.link_down_mask)&(1U<<bad)) &&
               tms-start<10000U) step();
        assert((dev[bad-1].m.link_down_mask&(1U<<bad))==0U);
        assert((dev[bad+1].m.link_down_mask&(1U<<bad))==0U);
        assert(dev[bad-1].m.probe_recovered>=1 && dev[bad+1].m.probe_recovered>=1);
        confirmed_seq=0;statuses=0;
        assert(mesh_command(&dev[0].m,5,0,tms,&seq)==0);
        wait_confirm(seq,8000U);
        assert(confirmed_path==0x3FU && statuses>0U);
    }
    puts("PASS outage and automatic route rejoin for Node1/2/3/4, both directions");
}
static void missing_destination(void)
{
    uint16_t seq;init();offline[3]=1;
    assert(mesh_command(&dev[0].m,3,70,tms,&seq)==0);
    run_until(8000U);
    assert(dev[3].cmds==0 && statuses==0);
    assert((dev[2].m.link_down_mask&(1U<<3))!=0U);
    assert(dev[2].m.probe_sent>0);
    offline[3]=0;run_until(tms+6000U);
    assert((dev[2].m.link_down_mask&(1U<<3))==0U);
    assert(mesh_command(&dev[0].m,3,70,tms,&seq)==0);
    wait_confirm(seq,8000U);
    assert(dev[3].pwm==70U && confirmed_path==0x0FU);
    puts("PASS missing destination never receives false command; reachable after recovery");
}
int main(void) {outage_and_rejoin();each_relay_outage_and_return();missing_destination();return 0;}
