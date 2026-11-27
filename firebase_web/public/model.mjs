/* Pure, testable SCADA state adapter. 6 physically supported; 100 display slots. */
export const ROOT = 'streetlight/v1';
export const MAX_VIEW = 100;
export const DEFAULT_INSTALLED = 6;
export const FRESH_MS = 16000;
export const MODES = {0:'Đèn đuổi',1:'Thủ công',2:'Bật toàn tuyến 70%',3:'Tắt toàn tuyến',4:'Dừng'};

export function clamp(n,min,max){ n=Number(n);return Number.isFinite(n)?Math.max(min,Math.min(max,Math.trunc(n))):min; }
export function normalizedNodes(raw){
  if(Array.isArray(raw))return raw;
  if(raw&&typeof raw==='object'){
    const arr=[];
    for(const [key,value] of Object.entries(raw))if(/^\d+$/.test(key)&&+key<MAX_VIEW)arr[+key]=value;
    return arr;
  }
  return [];
}
export function adaptSnapshot(raw={},now=Date.now(),displayCapacity=6){
  const installed=clamp(raw.maxNodes ?? raw.nodeCount ?? DEFAULT_INSTALLED,1,MAX_VIEW);
  const capacity=clamp(displayCapacity,1,MAX_VIEW);
  const stamp=Number(raw.updatedAt)||0;
  const cloudFresh=stamp>0&&stamp<=now+30000&&(now-stamp)<=FRESH_MS;
  const gateway=Boolean(raw.gateway)&&cloudFresh;
  const source=normalizedNodes(raw.nodes);
  const nodes=Array.from({length:capacity},(_,id)=>{
    const v=source[id];
    const provisioned=id<installed;
    const seen=provisioned&&Boolean(v?.seen);
    const age=Number(v?.age)||0;
    const online=Boolean(provisioned&&gateway&&seen&&v?.online && age<=90000);
    const pwm=clamp(v?.pwm??0,0,100);
    // Firmware V3 flags: bit0=LED current fault; bit1=ADC_OK (healthy).
    // Treating every nonzero bit as a fault would flag healthy devices.
    const flags=clamp(v?.fault??0,0,255);
    const fault=flags & 1;
    const adcOk=Boolean(flags & 2);
    const rssi=Number.isFinite(Number(v?.rssi))?Number(v.rssi):-127;
    const vbat=Number(v?.vbat)||0;
    const vdda=Number(v?.vdda)||0;
    const iled=Number(v?.iled)||0;
    let state=provisioned?'unknown':'not-installed';
    if(provisioned&&seen&&!online)state='offline';
    if(online)state=fault?'fault':(rssi>-125 && rssi<=-90)?'weak':'online';
    return {id,provisioned,seen,online,state,pwm,fault,flags,adcOk,rssi,vbat,vdda,iled,age};
  });
  const live=nodes.filter(n=>n.online).length;
  const faults=nodes.filter(n=>n.online&&n.fault).length;
  const weak=nodes.filter(n=>n.online&&n.state==='weak').length;
  const offline=nodes.filter(n=>n.provisioned&&!n.online).length;
  const ok=Number(raw.ok)||0,fail=Number(raw.fail)||0;
  return {nodes,capacity,installed,gateway,cloudFresh,stamp,mode:Number(raw.mode)||0,radio:Number(raw.radio)||0,
    ok,fail,tx:Number(raw.tx)||0,uptime:Number(raw.uptime)||0,autoSchedule:Boolean(raw.autoSchedule),supportsAutoSchedule:Boolean(raw.supportsAutoSchedule),
    offlineMask:Number(raw.offlineMask)||0,linkDownMask:Number(raw.linkDownMask)||0,
    live,faults,weak,offline,successRate:ok+fail>0?100*ok/(ok+fail):null};
}
export function statusName(n){ return ({online:'BÌNH THƯỜNG',weak:'RF YẾU',fault:'CẢNH BÁO TẢI',offline:'MẤT LIÊN LẠC',unknown:'CHỜ STATUS','not-installed':'CHƯA LẮP'})[n.state]||'KHÔNG RÕ'; }
export function canControl(node,snapshot){return Boolean(snapshot.gateway&&node&&node.provisioned&&node.online);}
export function formatTime(ts){const n=Number(ts);return n?new Date(n).toLocaleString('vi-VN'):'—';}
export function ageText(ms){ms=Number(ms);return ms<1000?'vừa xong':ms<60000?Math.round(ms/1000)+'s':Math.round(ms/60000)+' phút';}
export function csvLine(values){return values.map(v=>'"'+String(v??'').replace(/"/g,'""')+'"').join(',');}
export function getCommandResult(state){
  const s=String(state||'pending');
  if(s==='confirmed')return {label:'ĐÍCH XÁC NHẬN',cls:'good'};
  if(s==='mode_requested')return {label:'NODE 0 NHẬN CHẾ ĐỘ',cls:'warn'};
  if(s==='schedule_enabled')return {label:'ESP32 ĐÃ BẬT LỊCH',cls:'warn'};
  if(s==='pending'||s==='accepted'||s==='sent_wait_ack')return {label:'ĐANG XỬ LÝ',cls:'warn'};
  if(s==='expired')return {label:'LỆNH QUÁ HẠN',cls:'bad'};
  return {label:s.toUpperCase(),cls:'bad'};
}
