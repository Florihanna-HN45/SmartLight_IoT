#include "mesh_core.h"
#include <string.h>

#define MAGIC 0xA7U
#define VER   0x04U /* V3: all SIX boards required; incompatible with V2. */
/* Wire layout: magic,version,type,origin,dest,next,prev,seqLE2,TTL,flags,
 * pwm,battLE2,currentLE2,vddaLE2,rssi,fault,confirmSeqLE2,pathMask,reserved,crcLE2.
 * Hardware CRC of CC1101 remains on. App CRC covers bytes 0..23. */
#define T_TYPE 2U
#define T_ORIG 3U
#define T_DEST 4U
#define T_NEXT 5U
#define T_PREV 6U
#define T_SEQ  7U
#define T_TTL  9U
#define T_FLAGS 10U
#define T_PWM 11U
#define T_BATT 12U
#define T_ILED 14U
#define T_VDDA 16U
#define T_RSSI 18U
#define T_FAULT 19U
#define T_CONFIRM 20U
#define T_PATH 22U
#define T_META 23U
#define T_CRC 24U

static uint16_t r16(const uint8_t *p) { return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8)); }
static void w16(uint8_t *p, uint16_t v) { p[0]=(uint8_t)v; p[1]=(uint8_t)(v>>8); }
static uint8_t due(uint32_t now,uint32_t when) { return (int32_t)(now-when)>=0; }

uint16_t mesh_crc16(const uint8_t *p, uint8_t n)
{
    uint16_t c=0xFFFFU;
    for (uint8_t i=0;i<n;i++) {
        c^=(uint16_t)p[i]<<8;
        for (uint8_t b=0;b<8U;b++) c=(c&0x8000U) ? (uint16_t)((c<<1)^0x1021U) : (uint16_t)(c<<1);
    }
    return c;
}
static void seal(uint8_t *p) { w16(p+T_CRC,mesh_crc16(p,T_CRC)); }
uint8_t mesh_frame_valid(const uint8_t *p, uint8_t n)
{
    return (uint8_t)(p && n==MESH_FRAME_SIZE && p[0]==MAGIC && p[1]==VER &&
        r16(p+T_CRC)==mesh_crc16(p,T_CRC));
}
int mesh_next_hop(uint8_t me, uint8_t dest, uint8_t bypass)
{
    uint8_t step=bypass?2U:1U;
    if (me>=MESH_NODES || dest>=MESH_NODES || me==dest) return -1;
    if (me<dest) return (uint8_t)(dest-me)>=step ? (int)(me+step) : -1;
    return (uint8_t)(me-dest)>=step ? (int)(me-step) : -1;
}
/* Adaptive routing stays on the regular one-hop path unless that immediate
 * neighbor has EXPLICITLY failed after three link transmissions. We then
 * send two hops (with higher configured PA) but never overshoot destination.
 * Periodic PROBEs can clear the down bit and restore ordinary routing. */
static int choose_hop(const mesh_core_t *m,uint8_t dest,uint8_t *bypass)
{
    int one=mesh_next_hop(m->id,dest,0U);
    int two;
    if (one<0) return -1;
    *bypass=0U;
    if ((m->link_down_mask & (uint8_t)(1U<<(uint8_t)one))==0U) return one;
    two=mesh_next_hop(m->id,dest,1U);
    if (two>=0) { *bypass=1U; return two; }
    /* Destination is the failed neighbor: keep probing by application CMD,
       do not pretend a more distant node can act as the destination. */
    return one;
}
static void mark_down(mesh_core_t *m,uint8_t neighbor,uint32_t now)
{
    uint8_t bit;
    if (neighbor>=MESH_NODES ||
        !(neighbor+1U==m->id || m->id+1U==neighbor)) return;
    bit=(uint8_t)(1U<<neighbor);
    if (!(m->link_down_mask & bit)) {
        m->link_down_mask|=bit;
        m->probe_good[neighbor]=0U;
        m->probe_pending_mask &= (uint8_t)~bit;
        m->probe_last_ms[neighbor]=now-MESH_PROBE_INTERVAL_MS;
    }
}
static void mark_up(mesh_core_t *m,uint8_t neighbor)
{
    uint8_t bit;
    if (neighbor>=MESH_NODES) return;
    bit=(uint8_t)(1U<<neighbor);
    if (m->link_down_mask & bit) m->probe_recovered++;
    m->link_down_mask &= (uint8_t)~bit;
    m->probe_pending_mask &= (uint8_t)~bit;
    m->probe_good[neighbor]=0U;
}
void mesh_init(mesh_core_t *m, uint8_t id)
{
    memset(m,0,sizeof(*m)); m->id=id; m->last_rssi_dbm=-127; m->boot_tag=(uint8_t)(id+37U);
    /* Start seq !=0 so zero means no correlated command yet. */
    m->next_seq=(uint16_t)(id*8191U+1U);
}
uint8_t mesh_has_free_slot(const mesh_core_t *m)
{
    for (uint8_t i=0;i<MESH_TX_SLOTS;i++) if (!m->tx[i].used) return 1U;
    return 0U;
}
uint8_t mesh_pending_count(const mesh_core_t *m)
{
    uint8_t count=0U;
    for (uint8_t i=0;i<MESH_TX_SLOTS;i++) if (m->tx[i].used) count++;
    return count;
}
void mesh_cancel_command(mesh_core_t *m, uint8_t dest, uint16_t seq)
{
    for (uint8_t i=0;i<MESH_TX_SLOTS;i++) {
        mesh_tx_t *t=&m->tx[i];
        if (t->used && t->packet[T_TYPE]==MESH_TYPE_CMD &&
            t->packet[T_ORIG]==m->id && t->packet[T_DEST]==dest &&
            r16(t->packet+T_SEQ)==seq) t->used=0U;
    }
}
static int store(mesh_core_t *m,const uint8_t *p,uint32_t now)
{
    uint8_t by=0U;
    int next=choose_hop(m,p[T_DEST],&by);
    if (next<0) return -2;
    for (uint8_t i=0;i<MESH_TX_SLOTS;i++) if (!m->tx[i].used) {
        mesh_tx_t *t=&m->tx[i];
        memset(t,0,sizeof(*t)); memcpy(t->packet,p,MESH_FRAME_SIZE);
        t->packet[T_NEXT]=(uint8_t)next;
        t->packet[T_PREV]=m->id;
        t->packet[T_PATH]|=(uint8_t)(1U<<m->id);
        t->next=(uint8_t)next;
        t->bypass=by;
        if (by) {t->packet[T_FLAGS]|=MESH_FLAG_BYPASS;m->bypass_count++;}
        t->enqueued_ms=now;
        t->used=1U;
        seal(t->packet);
        return 0;
    }
    m->queue_full++;
    return -3;
}
static void make_data(mesh_core_t *m,uint8_t *p,uint8_t type,uint8_t dst,uint16_t seq)
{
    memset(p,0,MESH_FRAME_SIZE);
    p[0]=MAGIC;p[1]=VER;p[T_TYPE]=type;p[T_ORIG]=m->id;p[T_DEST]=dst;
    p[T_TTL]=MESH_TTL;p[T_PATH]=(uint8_t)(1U<<m->id);p[T_META]=m->boot_tag;
    w16(p+T_SEQ,seq);
}
int mesh_command(mesh_core_t *m,uint8_t dest,uint8_t pct,uint32_t now,uint16_t *seq)
{
    uint8_t p[MESH_FRAME_SIZE]; uint16_t s;
    if (m->id!=0U || dest==0U || dest>=MESH_NODES || pct>100U) return -1;
    if (!mesh_has_free_slot(m)) return -3;
    s=++m->next_seq; make_data(m,p,MESH_TYPE_CMD,dest,s);p[T_PWM]=pct;
    if (store(m,p,now)!=0) return -3;
    if (seq) *seq=s;
    return 0;
}
int mesh_status(mesh_core_t *m,uint8_t pwm,uint16_t batt,uint16_t current,
                uint16_t vdda,uint8_t fault,uint16_t cmd_seq,uint32_t now)
{
    uint8_t p[MESH_FRAME_SIZE];
    if (m->id==0U || m->id>=MESH_NODES || pwm>100U) return -1;
    if (!mesh_has_free_slot(m)) return -3;
    make_data(m,p,MESH_TYPE_STATUS,0U,++m->next_seq);
    p[T_PWM]=pwm;p[T_RSSI]=(uint8_t)m->last_rssi_dbm;
    w16(p+T_BATT,batt);w16(p+T_ILED,current);
    w16(p+T_VDDA,vdda);p[T_FAULT]=fault;w16(p+T_CONFIRM,cmd_seq);
    return store(m,p,now);
}
static int push_ack(mesh_core_t *m,const uint8_t *received,uint32_t now)
{
    uint8_t *p;
    for (uint8_t i=0;i<MESH_ACK_SLOTS;i++) if (!m->ack[i].used) {
        mesh_ack_t *a=&m->ack[i]; memset(a,0,sizeof(*a));p=a->packet;
        make_data(m,p,MESH_TYPE_ACK,received[T_PREV],r16(received+T_SEQ));
        p[T_NEXT]=received[T_PREV];p[T_PREV]=m->id;
        p[T_FLAGS]=received[T_FLAGS];
        /* Echo origin, original type, original destination. */
        p[T_CONFIRM]=received[T_ORIG];p[T_CONFIRM+1]=received[T_TYPE];p[T_PATH]=received[T_DEST];p[T_META]=received[T_META];
        seal(p);a->high=(received[T_FLAGS]&MESH_FLAG_BYPASS)?1U:0U;
        a->due_ms=now+MESH_ACK_DELAY_MS;a->born_ms=now;a->used=1U;
        return 0;
    }
    m->queue_full++;return -1;
}
static int is_duplicate(mesh_core_t *m,const uint8_t *p,uint32_t now)
{
    /* CMD sequence space is shared by Node0 across different lamp targets.
     * Cache by destination for commands, by source for STATUS. Otherwise a
     * delayed CMD to Node4 could be dropped merely because a newer CMD to
     * Node5 passed this relay first. */
    uint8_t kind=(p[T_TYPE]==MESH_TYPE_CMD)?0U:1U;
    uint8_t index=(kind==0U)?p[T_DEST]:p[T_ORIG];
    mesh_seen_t *v=&m->seen[index][kind];
    if (v->valid && v->boot_tag==p[T_META] &&
        (int16_t)(r16(p+T_SEQ)-v->seq)<=0 &&
        (uint32_t)(now-v->time_ms)<MESH_DUP_MS)
        return 1;
    return 0;
}
static void memorize(mesh_core_t *m,const uint8_t *p,uint32_t now)
{
    uint8_t kind=(p[T_TYPE]==MESH_TYPE_CMD)?0U:1U;
    uint8_t index=(kind==0U)?p[T_DEST]:p[T_ORIG];
    mesh_seen_t *v=&m->seen[index][kind];
    v->seq=r16(p+T_SEQ);v->time_ms=now;v->boot_tag=p[T_META];v->valid=1U;
}
void mesh_receive(mesh_core_t *m,const uint8_t *p,uint8_t n,int8_t rssi,
                  uint32_t now,const mesh_io_t *io)
{
    uint8_t type, origin, dst, prev;
    if (!p || n!=MESH_FRAME_SIZE) { m->invalid++; return; }
    if (!mesh_frame_valid(p,n)) { m->crc_error++; return; }
    type=p[T_TYPE]; origin=p[T_ORIG]; dst=p[T_DEST];prev=p[T_PREV];
    if (origin>=MESH_NODES||dst>=MESH_NODES||p[T_NEXT]!=m->id||m->id>=MESH_NODES||
        prev>=MESH_NODES||p[T_TTL]==0U) { m->invalid++;return; }
    m->last_rx_ms=now;m->last_rssi_dbm=rssi;m->received++;
    if (type==MESH_TYPE_ACK) {
        if (dst!=m->id || origin!=prev) {m->invalid++;return;}
        /* Match probe ACK using CRC, sequence, origin, destination, type and
           boot tag. CRC is NOT cryptographic authentication. */
        if (p[T_CONFIRM]==m->id && p[T_CONFIRM+1]==MESH_TYPE_PROBE &&
            p[T_PATH]==origin && origin<MESH_NODES) {
            uint8_t bit=(uint8_t)(1U<<origin);
            if ((m->probe_pending_mask&bit) &&
                m->probe_seq[origin]==r16(p+T_SEQ) && p[T_META]==m->boot_tag) {
                m->probe_pending_mask &= (uint8_t)~bit;
                m->probe_ack++;
                if (m->probe_good[origin]<MESH_RECOVERY_ACKS) m->probe_good[origin]++;
                if (m->probe_good[origin]>=MESH_RECOVERY_ACKS) mark_up(m,origin);
            }
            return;
        }
        for (uint8_t i=0;i<MESH_TX_SLOTS;i++) {
            mesh_tx_t *t=&m->tx[i]; const uint8_t *q=t->packet;
            if (t->used && t->next==origin && r16(q+T_SEQ)==r16(p+T_SEQ) &&
                q[T_ORIG]==p[T_CONFIRM] && q[T_TYPE]==p[T_CONFIRM+1] &&
                q[T_DEST]==p[T_PATH] && q[T_META]==p[T_META]) {
                t->used=0U; m->hop_ack_received++;
                /* A real successful data exchange also heals direct links. */
                mark_up(m,origin);
                return;
            }
        }
        return;
    }
    if (type==MESH_TYPE_PROBE) {
        /* A lightweight direct neighbor heartbeat. No relay or application
           command; the regular ACK frame serves as an explicit PONG. */
        if (dst!=m->id || origin!=prev ||
            !(origin+1U==m->id || m->id+1U==origin)) {m->invalid++;return;}
        m->probe_rx++;
        (void)push_ack(m,p,now);
        return;
    }
    if (type!=MESH_TYPE_CMD && type!=MESH_TYPE_STATUS) {m->invalid++;return;}
    if (origin==m->id || prev==m->id ||
        (type==MESH_TYPE_CMD && (origin!=0U || dst==0U || prev>=m->id || dst<m->id)) ||
        (type==MESH_TYPE_STATUS && (dst!=0U || origin==0U || prev<=m->id || origin<m->id))) {
        m->invalid++;return;
    }
    if (is_duplicate(m,p,now)) {m->duplicate++;(void)push_ack(m,p,now);return;}
    if (dst!=m->id && (p[T_TTL]<=1U || !mesh_has_free_slot(m))) {
        m->queue_full++;return; /* no ACK: sender retries */
    }
    if (dst!=m->id) {
        uint8_t forwarded[MESH_FRAME_SIZE];
        memcpy(forwarded,p,MESH_FRAME_SIZE);forwarded[T_TTL]--;
        if (store(m,forwarded,now)!=0) return;
        m->relay_count++;
    } else if (type==MESH_TYPE_CMD) {
        if (p[T_PWM]>100U) {m->invalid++;return;}
        if (io && io->command) io->command(origin,p[T_PWM],r16(p+T_SEQ),io->user);
    } else if (io && io->status) {
        mesh_status_t status;
        status.src=origin;status.seq=r16(p+T_SEQ);status.confirmed_seq=r16(p+T_CONFIRM);
        status.pwm=p[T_PWM];status.battery_mv=r16(p+T_BATT);
        status.led_ua=r16(p+T_ILED);status.vdda_mv=r16(p+T_VDDA);
        status.fault_flags=p[T_FAULT];status.path_mask=(uint8_t)(p[T_PATH]|(1U<<m->id));
        status.rssi_dbm=(int8_t)p[T_RSSI];
        io->status(&status,io->user);
    }
    memorize(m,p,now);
    (void)push_ack(m,p,now);
}
/* Low-cost deterministic retry jitter reduces simultaneous retransmissions. */
static uint32_t retry_delay(const mesh_core_t *m, const mesh_tx_t *t)
{
    return (uint32_t)MESH_RETRY_MS + (uint32_t)m->id*9U +
           (uint32_t)(r16(t->packet+T_SEQ)%7U)*4U;
}
void mesh_tick(mesh_core_t *m,uint32_t now,const mesh_io_t *io)
{
    if (!io || !io->tx) return;
    /* ACK priority. The sender cannot advance reliably until hop ACK is sent. */
    for (uint8_t i=0;i<MESH_ACK_SLOTS;i++) {
        mesh_ack_t *a=&m->ack[i];
        if (a->used && (uint32_t)(now-a->born_ms)>=MESH_ACK_MAX_AGE_MS) {
            a->used=0U;m->radio_error++;
            /* Upstream will retry; do not keep forwarding queue frozen. */
        }
        if (a->used && due(now,a->due_ms)) {
            int rc=io->tx(a->packet,MESH_FRAME_SIZE,a->high,io->user);
            if (rc==0) {a->used=0U;m->hop_ack_sent++;m->sent++;}
            else {a->due_ms=now+25U;m->radio_error++;}
            return;
        }
    }
    for (uint8_t i=0;i<MESH_ACK_SLOTS;i++) if (m->ack[i].used) return;

    /* Garbage-collect orphaned old packets; important after an 8 s timeout. */
    for (uint8_t i=0;i<MESH_TX_SLOTS;i++) {
        mesh_tx_t *t=&m->tx[i];
        if (t->used && (uint32_t)(now-t->enqueued_ms)>=MESH_TX_MAX_AGE_MS) {
            m->last_failed_next=t->next;
            m->route_fail++;
            t->used=0U;
        }
    }

    /* One packet per App_Run iteration. Prefer CMD and confirmed STATUS over
     * unsolicited STATUS. This avoids slow Node4/5 being blocked by telemetry. */
    for (uint8_t round=0;round<2U;round++) for (uint8_t i=0;i<MESH_TX_SLOTS;i++) {
        mesh_tx_t *t=&m->tx[i];
        if (!t->used) continue;
        const uint8_t *p=t->packet;
        uint8_t background=(uint8_t)(p[T_TYPE]==MESH_TYPE_STATUS && r16(p+T_CONFIRM)==0U);
        if (round!=background) continue;
        if (t->attempts>0U && !due(now,t->last_tx_ms+retry_delay(m,t))) continue;
        if (t->attempts>=MESH_RETRIES) {
            int skip=mesh_next_hop(m->id,t->packet[T_DEST],1U);
            /* Three attempts with no hop ACK -> mark direct neighbor down;
               probes will keep looking for that node while data bypasses it. */
            if (!t->bypass) mark_down(m,t->next,now);
            if (!t->bypass && skip>=0) {
                t->bypass=1U;t->attempts=0U;t->next=(uint8_t)skip;
                t->packet[T_FLAGS]|=MESH_FLAG_BYPASS;
                t->packet[T_NEXT]=(uint8_t)skip;
                seal(t->packet);m->bypass_count++;
            } else {
                m->last_failed_next=t->next;m->route_fail++;t->used=0U;
                continue;
            }
        }
        if (io->tx(t->packet,MESH_FRAME_SIZE,t->bypass,io->user)==0) {
            t->attempts++;t->last_tx_ms=now;m->sent++;
            if (t->attempts>1U || t->bypass) m->retry_count++;
        } else {
            m->radio_error++; /* Busy: don't consume the three RF attempts. */
            t->last_tx_ms=now-retry_delay(m,t)+35U;
            if (t->attempts==0U) t->last_tx_ms=now-retry_delay(m,t)+35U;
        }
        return;
    }
    /* Low-priority periodic PING for every skipped direct neighbor, in BOTH
       directions. A down link receives 1 probe / 2 s; after two consecutive
       PONGs the next data packet follows the original sequential path.
       Do not block data/ACK and do not claim an unreachable node replied. */
    for (uint8_t n=0U;n<MESH_NODES;n++) {
        uint8_t bit=(uint8_t)(1U<<n);
        if (!(m->link_down_mask&bit)) continue;
        if (m->probe_pending_mask&bit) {
            if ((uint32_t)(now-m->probe_last_ms[n])<MESH_PROBE_ACK_TIMEOUT_MS) continue;
            m->probe_pending_mask &= (uint8_t)~bit;
            m->probe_good[n]=0U; /* Lost PONG breaks consecutive success */
        }
        if ((uint32_t)(now-m->probe_last_ms[n])<MESH_PROBE_INTERVAL_MS) continue;
        {
            uint8_t p[MESH_FRAME_SIZE];uint16_t seq=++m->next_seq;
            make_data(m,p,MESH_TYPE_PROBE,n,seq);
            p[T_PREV]=m->id;p[T_NEXT]=n;p[T_TTL]=1U;
            seal(p);
            if (io->tx(p,MESH_FRAME_SIZE,0U,io->user)==0) {
                m->probe_last_ms[n]=now;
                m->probe_seq[n]=seq;
                m->probe_pending_mask|=bit;
                m->probe_sent++;m->sent++;
            } else {
                m->radio_error++;
                /* No new time stamp: try later, behind normal traffic. */
            }
        }
        return; /* max one RF frame per scheduler invocation */
    }
}
