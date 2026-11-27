#include "mesh_core.h"
#include <stdio.h>
#include <string.h>
#include <assert.h>
#define Q 256
struct frame { unsigned char data[MESH_FRAME_SIZE], dest; };
typedef struct {
    mesh_core_t mesh;
    mesh_io_t io;
    uint8_t pwm;
    uint16_t confirm;
    unsigned cmds;
} dev_t;
static dev_t ds[MESH_NODES];
static struct frame air[Q];
static unsigned head, tail, seed, lost, transmissions;
static uint8_t offline[MESH_NODES];
static unsigned nowms, completed, returned;
static unsigned confirmed_pwm;
static unsigned rand32(void) { seed=seed*1664525U+1013904223U; return seed>>8; }
static unsigned drop_pct;
static int send_test(const uint8_t *p,uint8_t size,uint8_t power,void *u)
{
    dev_t *d=(dev_t*)u;
    unsigned dst=p[5];
    (void)power;
    assert(size==MESH_FRAME_SIZE && mesh_frame_valid(p,size));
    assert(dst<MESH_NODES && d->mesh.id<MESH_NODES);
    transmissions++;
    if (offline[d->mesh.id] || offline[dst] || (rand32()%100U)<drop_pct) {lost++;return 0;}
    assert(tail-head<Q);
    struct frame *f=&air[tail%Q];memcpy(f->data,p,MESH_FRAME_SIZE);f->dest=(uint8_t)dst;tail++;
    return 0;
}
static void command_test(uint8_t src,uint8_t pwm,uint16_t seq,void *u)
{
    dev_t *d=(dev_t*)u; assert(src==0);
    d->pwm=pwm;d->confirm=seq;d->cmds++;
    assert(mesh_status(&d->mesh,pwm,3700,17000,3300,2,seq,nowms)==0);
}
static void status_test(const mesh_status_t *s,void *u)
{
    dev_t *d=(dev_t*)u;assert(d->mesh.id==0);
    completed=1;returned=s->confirmed_seq;confirmed_pwm=s->pwm;
}
static void init_test(unsigned initial,unsigned drop)
{
    memset(ds,0,sizeof ds);memset(offline,0,sizeof offline);
    seed=initial;lost=transmissions=nowms=head=tail=completed=returned=0;
    drop_pct=drop;
    for(unsigned i=0;i<MESH_NODES;i++) {
        mesh_init(&ds[i].mesh,(uint8_t)i);
        ds[i].io.tx=send_test;
        ds[i].io.command=command_test;
        ds[i].io.status=status_test;
        ds[i].io.user=&ds[i];
    }
}
static uint32_t run(uint32_t max_ms)
{
    for(nowms=0;nowms<=max_ms;nowms+=10) {
        for(unsigned i=0;i<MESH_NODES;i++) {
            if(!offline[i]) mesh_tick(&ds[i].mesh,nowms,&ds[i].io);
        }
        while(head<tail) {
            struct frame f=air[head%Q];head++;
            if(!offline[f.dest]) mesh_receive(&ds[f.dest].mesh,f.data,MESH_FRAME_SIZE,-70,nowms,&ds[f.dest].io);
        }
        if(completed) return nowms;
    }
    return max_ms+1;
}
int main(void)
{
    unsigned success=0;
    uint16_t seq;
    uint32_t elapsed;
    for(unsigned i=0;i<120;i++) {
        init_test(i*9109U+7U,12);
        assert(mesh_command(&ds[0].mesh,5,70,0,&seq)==0);
        elapsed=run(8000);
        if(completed) {
            assert(elapsed<=8000 && returned==seq && confirmed_pwm==70);
            success++;
        }
    }
    printf("12%% random independent frame loss: %u/120 full round trips confirmed within 8000ms (simulation only)\n",success);
    assert(success>=110);
    for(unsigned bad=1;bad<=4;bad++) {
        init_test(19U,0);offline[bad]=1;
        assert(mesh_command(&ds[0].mesh,5,70,0,&seq)==0);
        elapsed=run(8000);
        assert(completed && elapsed<=8000 && returned==seq);
        printf("Node%u offline: round trip confirmed at %u ms\n",bad,elapsed);
    }
    init_test(29U,0);offline[5]=1;
    assert(mesh_command(&ds[0].mesh,5,70,0,&seq)==0);
    elapsed=run(8000);
    assert(!completed && elapsed>8000);
    assert(ds[4].mesh.route_fail>=1);
    printf("PASS no false completion with Node5 offline\n");
    /* Local cancellation must remove timed-out command, not newer seq. */
    init_test(33U,0);
    assert(mesh_command(&ds[0].mesh,5,70,0,&seq)==0);
    assert(mesh_pending_count(&ds[0].mesh)==1);
    mesh_cancel_command(&ds[0].mesh,5,seq);
    assert(mesh_pending_count(&ds[0].mesh)==0);
    printf("PASS stale local command cancellation\n");
    return 0;
}
