import {ROOT,MAX_VIEW,DEFAULT_INSTALLED,MODES,clamp,adaptSnapshot,statusName,canControl,formatTime,csvLine,getCommandResult} from './model.mjs';
const $=id=>document.getElementById(id);
const qs=s=>document.querySelector(s);
const all=s=>Array.from(document.querySelectorAll(s));
const demoParam=new URLSearchParams(location.search).get('demo');
const demo=demoParam!==null;
const demoInstalled=(demoParam==='100'||demoParam==='50'||demoParam==='20')?Number(demoParam):6;
let capacity=clamp(demo&&demoInstalled>6?demoInstalled:(localStorage.getItem('ll_scada_capacity')||'6'),1,MAX_VIEW);
if(![6,20,50,100].includes(capacity))capacity=6;
let state=adaptSnapshot({},Date.now(),capacity);
let currentRaw={};let selection=0,tablePage=0,routePage=0,rowsPage=20,filter='all',search='';
let auth=null,db=null,fb=null,unsubscribe=[],commandRows={},resultRows={};
let trends=[],events=[],lastSignals=new Map(),lastSampleStamp=0;
let lastAction='Chưa gửi lệnh',lastError='',busy=false,activeTab='table';
const STORAGE_LOCK='ll-login-v4';
const lock=()=>{try{return JSON.parse(localStorage.getItem(STORAGE_LOCK)||'{"count":0,"until":0}')}catch{return {count:0,until:0}}};
const setLock=o=>localStorage.setItem(STORAGE_LOCK,JSON.stringify(o));
const text=(id,value)=>{const el=$(id);if(el)el.textContent=String(value)};
function setBanner(message,kind='good'){const el=$('status-strip');el.textContent=message;el.className='banner'+(kind==='bad'?' error':'');}
function make(tag,attrs={},content=''){
  const el=document.createElement(tag);
  for(const [key,val] of Object.entries(attrs)){if(key==='class')el.className=val;else if(key==='title')el.title=val;else if(key==='disabled')el.disabled=Boolean(val);else if(key.startsWith('data-'))el.setAttribute(key,val);else el[key]=val;}
  if(content!==undefined&&content!==null)el.textContent=String(content);
  return el;
}
function appendCell(tr,v){tr.appendChild(make('td',{},v));}
function unitCurrent(ua){return Number.isFinite(Number(ua))?(Number(ua)/1000).toFixed(2)+' mA':'—'}
function unitVoltage(mv){return Number.isFinite(Number(mv))?(Number(mv)/1000).toFixed(2)+' V':'—'}
function updateCapacity(n){
  capacity=clamp(n,1,MAX_VIEW);if(![6,20,50,100].includes(capacity))capacity=6;
  localStorage.setItem('ll_scada_capacity',String(capacity));
  $('capacity').value=String(capacity);
  all('[data-cap]').forEach(b=>b.classList.toggle('on',Number(b.dataset.cap)===capacity));
  tablePage=0;routePage=0;renderAll();
}
function displayTimestamp(){return state.stamp?new Date(state.stamp).toLocaleTimeString('vi-VN'):'—'}
function renderStats(){
  text('stat-total',state.capacity);text('stat-online',state.live);text('stat-fault',state.faults);
  text('stat-weak',state.weak);text('stat-offline',state.offline);text('stat-rate',state.successRate==null?'—':state.successRate.toFixed(1)+'%');
  text('cmd-tx',state.tx.toLocaleString('vi-VN'));text('cmd-ok',state.ok.toLocaleString('vi-VN'));text('cmd-fail',state.fail.toLocaleString('vi-VN'));
  text('route-info','NODE 0 (MASTER) · UART 115200 · RF CC1101');
  text('route-count',`${state.live}/${state.installed} TRỰC TUYẾN · dữ liệu ${displayTimestamp()}`);
  text('mode-top','Chế độ: '+(state.autoSchedule?'TỰ ĐỘNG THEO LỊCH':(MODES[state.mode]||'Không rõ')));
  text('schedule-ready',state.supportsAutoSchedule?(state.autoSchedule?'ESP32 đã bật lịch tự động. Các mốc GMT+7 sẽ kích hoạt tuần tự các node.':'Gateway hỗ trợ AUTO nhưng đang tắt; có thể bật bằng nút bên phải.'):'Gateway chưa báo hỗ trợ AUTO. Cần nạp Gateway V4 và Publish Rules trước khi bật.');
  const live=$('live-pill');live.className='micro-pill '+(state.gateway?'live':'offline');live.textContent=state.gateway?'● Gateway trực tuyến':'● Gateway mất kết nối';
  text('physical-limit',`Đang nhận ${state.installed} node trong telemetry. Gói RF/UART hiện tại đã kiểm chứng cho 6 node; chọn 20–100 không tự mở rộng phần cứng.`);
}
function renderTopology(){
  const pages=Math.max(1,Math.ceil(state.nodes.length/10));routePage=clamp(routePage,0,pages-1);
  text('route-page',`${routePage+1}/${pages}`);$('route-prev').disabled=routePage===0;$('route-next').disabled=routePage===pages-1;
  const container=$('topology');container.replaceChildren();
  for(const n of state.nodes.slice(routePage*10,routePage*10+10)){
    const el=make('button',{class:`station-card ${n.state}${n.id===0?' master':''}${selection===n.id?' selected':''}`,title:`Node ${n.id}: ${statusName(n)}`},null);
    const h=make('div',{class:'st-h'},null);h.append(make('span',{},`#${n.id}`),make('span',{},n.state==='online'?'OK':n.state==='weak'?'RF':n.state==='fault'?'FAULT':n.state==='not-installed'?'—':'OFF'));
    el.append(h,make('div',{class:'st-pwm'},n.provisioned?`☼ PWM ${n.pwm}%`:'Chưa lắp'),make('div',{class:'st-current'},n.seen?unitCurrent(n.iled):'Chưa có STATUS'),make('div',{class:'st-status'},n.seen&&n.provisioned?`${n.rssi} dBm`:'—'));
    el.addEventListener('click',()=>selectNode(n.id));container.append(el);
  }
}
function shownRows(){
  return state.nodes.filter(n=>{
    if(filter==='online'&&!n.online)return false;
    if(filter==='alarm'&&!['fault','weak','offline'].includes(n.state))return false;
    if(search&&!String(n.id).includes(search.replace(/[^\d]/g,'')))return false;
    return true;
  });
}
function renderTable(){
  const list=shownRows();const pages=Math.max(1,Math.ceil(list.length/rowsPage));tablePage=clamp(tablePage,0,pages-1);
  const body=$('table-body');body.replaceChildren();
  const rows=list.slice(tablePage*rowsPage,tablePage*rowsPage+rowsPage);
  for(const n of rows){
    const tr=make('tr',{class:selection===n.id?'row-selected':''},null);
    appendCell(tr,`#${n.id} · Trạm ${String(n.id+1).padStart(2,'0')}`);
    const status=make('td',{},null);status.append(make('span',{class:'status-chip '+n.state},statusName(n)));tr.append(status);
    const pwm=make('td',{},null);const track=make('span',{class:'bartrack'},null);const progress=make('span',{},null);progress.style.width=n.pwm+'%';track.append(progress);pwm.append(track,make('b',{},`${n.pwm}%`));tr.append(pwm);
    appendCell(tr,n.seen?unitCurrent(n.iled):'—');appendCell(tr,n.seen?unitVoltage(n.vbat):'—');
    appendCell(tr,n.seen?`${n.rssi} dBm`:'—');appendCell(tr,n.provisioned?(n.online?'ĐÃ NHẬN':'CHỜ / MẤT'):'CHƯA LẮP');
    tr.addEventListener('click',()=>selectNode(n.id));body.append(tr);
  }
  if(!rows.length){const tr=make('tr',{},null);const td=make('td',{colSpan:7},'Không có node phù hợp.');tr.append(td);body.append(tr)}
  text('rows-info',`${list.length?tablePage*rowsPage+1:0}–${Math.min(list.length,(tablePage+1)*rowsPage)} / ${list.length} node`);
  text('page-number',`${tablePage+1} / ${pages}`);$('page-prev').disabled=tablePage===0;$('page-next').disabled=tablePage>=pages-1;
}
function renderInspector(){
  const node=state.nodes[selection]||state.nodes[0];if(!node)return;
  text('chosen-node',`Node ${node.id}`);text('chosen-pwm',node.provisioned?node.pwm+'%':'Chưa lắp');text('chosen-current',node.seen?unitCurrent(node.iled):'—');text('chosen-rssi',node.seen?node.rssi+' dBm':'—');
  const health=$('chosen-health');health.className='alert-summary '+(node.online&&node.fault===0?'good':'');health.textContent=statusName(node)+(node.provisioned?' · '+(node.online?'Có STATUS mới':'Chưa được xác nhận trực tuyến'):' · Chưa có phần cứng');
  const sel=$('target-node');if(sel.options.length!==state.nodes.length){sel.replaceChildren();for(const n of state.nodes)sel.add(make('option',{value:String(n.id)},`Node ${n.id}${n.provisioned?'':' (chưa lắp)'}`))}sel.value=String(node.id);
  $('send-node').disabled=!demo&&!canControl(node,state)||busy; all('[data-mode]').forEach(b=>b.disabled=(!demo&&(!state.gateway||(b.dataset.mode==='AUTO'&&!state.supportsAutoSchedule)))||busy);
  $('refresh-node').disabled=busy;
  text('command-hint',demo?'DEMO: thao tác chỉ hiển thị, không gửi Firebase.':(!node.provisioned?'Node chưa lắp. Cần mở rộng RF/UART/Rules trước khi điều khiển.':!node.online?'Node không có STATUS trực tuyến; không gửi lệnh để tránh xác nhận sai.':lastAction));
}
function renderAlarms(){
  const list=[];if(!state.gateway)list.push({kind:'bad',msg:'Gateway chưa có dữ liệu mới. Kiểm tra Wi-Fi, Firebase và UART Node 0.'});
  for(const n of state.nodes.filter(n=>n.provisioned)){
    if(n.fault&&n.online)list.push({kind:'bad',msg:`Node ${n.id}: cờ lỗi 0x${n.fault.toString(16)}. Cần kiểm tra dòng LED và phần cứng.`});
    else if(!n.online)list.push({kind:'bad',msg:`Node ${n.id}: mất liên lạc / STATUS quá hạn.`});
    else if(n.state==='weak')list.push({kind:'warn',msg:`Node ${n.id}: RSSI ${n.rssi} dBm, cần kiểm tra anten/khoảng cách.`});
  }
  const target=$('alerts');target.replaceChildren();for(const a of list.slice(0,8))target.append(make('div',{class:'alert '+a.kind},a.msg));
  if(!list.length)target.append(make('div',{class:'alert'},'Không có cảnh báo đang hoạt động trong snapshot mới nhất.'));
  if(list.length>8)target.append(make('div',{class:'alert'},`Còn ${list.length-8} cảnh báo khác.`));
}
function renderChartOptions(){const sel=$('chart-node');if(sel.options.length!==state.nodes.length){const saved=sel.value;sel.replaceChildren();for(const n of state.nodes)sel.add(make('option',{value:String(n.id)},`Node ${n.id}`));sel.value=saved&&Number(saved)<state.nodes.length?saved:String(selection)}}
function renderAll(){state=adaptSnapshot(currentRaw,Date.now(),capacity);if(selection>=capacity)selection=0;
  renderStats();renderTopology();renderTable();renderInspector();renderAlarms();renderChartOptions();if(activeTab==='chart')drawTrend();}
function selectNode(id){selection=clamp(id,0,state.capacity-1);renderTable();renderTopology();renderInspector();$('chart-node').value=String(selection)}
function recordEvents(){
  for(const n of state.nodes.filter(v=>v.provisioned)){
    const old=lastSignals.get(n.id);const k=n.state;
    if(old!==undefined&&old!==k){const msg=`Node ${n.id}: ${old} → ${k}`;events.unshift({t:Date.now(),msg,kind:k==='online'?'good':'bad'});if(events.length>100)events.pop()}
    lastSignals.set(n.id,k);
  }
}
function recordTrend(){
  const stamp=Number(currentRaw.updatedAt)||0;if(!stamp||stamp===lastSampleStamp||!state.gateway)return;
  lastSampleStamp=stamp;
  trends.push({t:stamp,nodes:state.nodes.filter(n=>n.provisioned).map(n=>({...n}))});if(trends.length>240)trends.shift();
}
function updateRaw(data){currentRaw=(data&&typeof data==='object')?data:{};renderAll();recordEvents();recordTrend();if(activeTab==='audit')renderAudit();}
function drawTrend(){
  const canvas=$('trend-canvas');if(!canvas||canvas.hidden)return;
  const {width}=canvas.getBoundingClientRect();const w=Math.max(320,width),h=300,dpr=Math.min(devicePixelRatio||1,2);
  canvas.width=Math.round(w*dpr);canvas.height=Math.round(h*dpr);
  const ctx=canvas.getContext('2d');ctx.scale(dpr,dpr);ctx.clearRect(0,0,w,h);ctx.fillStyle=getComputedStyle(document.body).getPropertyValue('--panel')||'#fff';ctx.fillRect(0,0,w,h);
  const id=clamp($('chart-node').value,0,MAX_VIEW),field=$('chart-field').value;
  const pts=trends.map(s=>({t:s.t,y:s.nodes[id]?.seen?Number(s.nodes[id][field]):NaN})).filter(p=>Number.isFinite(p.y));
  if(pts.length<2){ctx.fillStyle='#819aaf';ctx.font='13px sans-serif';ctx.fillText('Chưa đủ dữ liệu trong phiên để vẽ biểu đồ (cần 2 mẫu).',20,150);return}
  const margin={l:72,r:20,t:20,b:38};const xs=pts.map(p=>p.t),ys=pts.map(p=>p.y);
  let minY=Math.min(...ys),maxY=Math.max(...ys);const pad=Math.max(1,(maxY-minY)*.15);minY-=pad;maxY+=pad;
  const X=t=>margin.l+(t-xs[0])/Math.max(1,xs.at(-1)-xs[0])*(w-margin.l-margin.r);
  const Y=y=>h-margin.b-(y-minY)/(maxY-minY)*(h-margin.t-margin.b);
  ctx.lineWidth=1;ctx.strokeStyle='#d8e5f0';ctx.fillStyle='#8094a8';ctx.font='11px sans-serif';
  for(let i=0;i<=4;i++){const val=minY+(maxY-minY)*i/4;const y=Y(val);ctx.beginPath();ctx.moveTo(margin.l,y);ctx.lineTo(w-margin.r,y);ctx.stroke();ctx.fillText(val.toFixed(1),8,y+3)}
  ctx.strokeStyle='#178cd6';ctx.lineWidth=2.5;ctx.beginPath();pts.forEach((p,i)=>i?ctx.lineTo(X(p.t),Y(p.y)):ctx.moveTo(X(p.t),Y(p.y)));ctx.stroke();
  ctx.fillStyle='#7b96aa';ctx.fillText(new Date(xs[0]).toLocaleTimeString('vi-VN'),margin.l,h-12);ctx.textAlign='right';ctx.fillText(new Date(xs.at(-1)).toLocaleTimeString('vi-VN'),w-margin.r,h-12);ctx.textAlign='left';
}
function renderAudit(){
  const keys=Object.keys(commandRows).sort().reverse().slice(0,50),body=$('audit-body');body.replaceChildren();
  for(const key of keys){const c=commandRows[key]||{},r=resultRows[key]||{},status=getCommandResult(r.state);const tr=make('tr',{},null);
    appendCell(tr,formatTime(c.createdAt));appendCell(tr,c.type==='node'?`Node ${c.node} → ${c.pwm}%`:`Chế độ ${c.mode||'—'}`);appendCell(tr,String(c.requestedBy||'').slice(0,8)+'…');
    const td=make('td',{},null);td.append(make('span',{class:'status-chip '+(status.cls==='good'?'online':status.cls==='bad'?'fault':'weak')},status.label));tr.append(td);body.append(tr)}
  if(!keys.length){const tr=make('tr',{},null);const td=make('td',{colSpan:4},'Chưa có lệnh trong Firebase hoặc chưa đủ quyền đọc.');tr.append(td);body.append(tr)}
  const el=$('events');el.replaceChildren();for(const event of events.slice(0,60))el.append(make('div',{class:'event '+event.kind},formatTime(event.t)+' · '+event.msg));
  if(!events.length)el.append(make('div',{class:'event'},'Chưa có thay đổi trạng thái trong phiên trình duyệt này.'));
}
function csvDownload(name,rows){const content='\ufeff'+rows.map(csvLine).join('\r\n');const blob=new Blob([content],{type:'text/csv;charset=utf-8'}),url=URL.createObjectURL(blob);const a=document.createElement('a');a.href=url;a.download=name;a.click();setTimeout(()=>URL.revokeObjectURL(url),2000)}
function exportSnapshot(){csvDownload('smartstreet_snapshot_'+Date.now()+'.csv', [['node','trang_thai','pwm_pct','current_uA','battery_mV','vdda_mV','rssi_dBm','seen','online','updatedAt'],...state.nodes.map(n=>[n.id,statusName(n),n.pwm,n.iled,n.vbat,n.vdda,n.rssi,n.seen,n.online,state.stamp])])}
function exportTrends(){csvDownload('smartstreet_session_'+Date.now()+'.csv',[['time','node','pwm_pct','current_uA','battery_mV','rssi_dBm'],...trends.flatMap(s=>s.nodes.map(n=>[formatTime(s.t),n.id,n.pwm,n.iled,n.vbat,n.rssi]))])}
function exportAudit(){csvDownload('smartstreet_commands_'+Date.now()+'.csv',[['pushId','type','node','pwm','mode','createdAt','result','requestId'],...Object.keys(commandRows).sort().reverse().slice(0,50).map(key=>{const c=commandRows[key]||{},r=resultRows[key]||{};return [key,c.type,c.node,c.pwm,c.mode,c.createdAt,r.state||'pending',r.requestId]})])}
async function sendCommand(payload){
  if(demo){lastAction='DEMO: không gửi lệnh Firebase.';setBanner(lastAction);renderInspector();return}
  if(!auth?.currentUser){setBanner('Chưa đăng nhập Admin.','bad');return}
  if(!state.gateway){setBanner('Gateway chưa trực tuyến, không gửi lệnh để tránh tồn đọng.','bad');return}
  if(busy)return;busy=true;renderInspector();
  try{
    const cmdRef=fb.push(fb.ref(db,ROOT+'/commands'));
    await fb.set(cmdRef,{...payload,requestedBy:auth.currentUser.uid,createdAt:fb.serverTimestamp()});
    lastAction=`Đã gửi lên Firebase (${cmdRef.key}). Đang chờ Node 0 và phản hồi thực từ node đích.`;
    setBanner(lastAction);renderInspector();
  }catch(e){lastError=e?.code||e?.message||'Lỗi không rõ';setBanner('Không gửi được lệnh: '+lastError,'bad')}
  finally{busy=false;renderInspector()}
}
function bindUI(){
  $('capacity').value=String(capacity);all('[data-cap]').forEach(b=>b.addEventListener('click',()=>updateCapacity(Number(b.dataset.cap))));
  $('capacity').addEventListener('change',e=>updateCapacity(Number(e.target.value)));
  $('page-size').addEventListener('change',e=>{rowsPage=clamp(e.target.value,10,50);tablePage=0;renderTable()});
  $('search').addEventListener('input',e=>{search=e.target.value.trim();tablePage=0;renderTable()});
  all('[data-filter]').forEach(b=>b.addEventListener('click',()=>{filter=b.dataset.filter;tablePage=0;all('[data-filter]').forEach(x=>x.classList.toggle('active',x===b));renderTable()}));
  $('page-prev').onclick=()=>{tablePage--;renderTable()};$('page-next').onclick=()=>{tablePage++;renderTable()};
  $('route-prev').onclick=()=>{routePage--;renderTopology()};$('route-next').onclick=()=>{routePage++;renderTopology()};
  $('target-node').onchange=e=>selectNode(Number(e.target.value));
  $('pwm-slider').oninput=e=>{text('pwm-label',e.target.value+'%');all('[data-pwm]').forEach(b=>b.classList.toggle('selected',Number(b.dataset.pwm)===Number(e.target.value)))};
  all('[data-pwm]').forEach(b=>b.onclick=()=>{$('pwm-slider').value=b.dataset.pwm;$('pwm-slider').dispatchEvent(new Event('input'))});
  $('send-node').onclick=()=>{const n=state.nodes[selection];if(!canControl(n,state)&&!demo){setBanner('Node không trực tuyến hoặc chưa lắp; không gửi lệnh.','bad');return}sendCommand({type:'node',node:selection,pwm:Number($('pwm-slider').value)})};
  all('[data-mode]').forEach(b=>b.onclick=()=>sendCommand({type:'mode',mode:b.dataset.mode}));
  $('refresh-node').onclick=async()=>{if(demo){updateDemo();return}if(!fb||!db)return;try{const s=await fb.get(fb.ref(db,ROOT+'/telemetry'));updateRaw(s.val()||{});setBanner('Đã cập nhật snapshot từ Firebase.')}catch(e){setBanner('Không đọc được dữ liệu: '+(e.code||e.message),'bad')}};
  $('export-csv').onclick=exportSnapshot;$('chart-csv').onclick=exportTrends;$('audit-csv').onclick=exportAudit;
  all('[data-tab]').forEach(b=>b.onclick=()=>{activeTab=b.dataset.tab;all('[data-tab]').forEach(x=>x.classList.toggle('active',x===b));all('.tab-content').forEach(x=>x.hidden=x.id!==activeTab+'-view');if(activeTab==='chart')drawTrend();if(activeTab==='audit')renderAudit()});
  $('chart-node').onchange=drawTrend;$('chart-field').onchange=drawTrend;window.addEventListener('resize',()=>{if(activeTab==='chart')drawTrend()});
  $('theme-btn').onclick=()=>{document.body.classList.toggle('dark');if(activeTab==='chart')drawTrend()};
  $('logout-btn').onclick=async()=>{if(!demo&&auth){await fb.signOut(auth);setBanner('Đã đăng xuất Firebase.')}};
  $('login-form').onsubmit=handleLogin;$('forgot-btn').onclick=handleForgot;
  setInterval(()=>{text('clock',new Date().toLocaleTimeString('vi-VN',{hour12:false}));refreshLockInfo();if(!demo&&currentRaw?.updatedAt&&Date.now()-currentRaw.updatedAt>16000){renderAll()}},1000);
}
function refreshLockInfo(){const v=lock(),remaining=Math.max(0,Math.ceil((Number(v.until)-Date.now())/1000));$('login-btn').disabled=remaining>0;$('login-btn').textContent=remaining>0?`Thử lại sau ${remaining}s`:'Đăng nhập';if(remaining>0)text('login-message',`Đã nhập sai 5 lần. Đăng nhập lại sau ${remaining} giây.`)}
async function handleLogin(e){e.preventDefault();const v=lock();if(Date.now()<Number(v.until)){refreshLockInfo();return}
  const email=$('login-email').value.trim(),password=$('login-password').value;const btn=$('login-btn');btn.disabled=true;
  try{await fb.signInWithEmailAndPassword(auth,email,password);setLock({count:0,until:0});text('login-message','Đăng nhập thành công.');}
  catch(error){const code=error?.code||'unknown';const invalid=['auth/invalid-credential','auth/wrong-password','auth/user-not-found','auth/invalid-email'].includes(code);
    let count=invalid?(Number(v.count||0)+1):Number(v.count||0);if(invalid&&count>=5){setLock({count:0,until:Date.now()+60000});refreshLockInfo()}else{setLock({count,until:0});text('login-message',invalid?`Email hoặc mật khẩu chưa đúng. Còn ${5-count} lần trước khi tạm khóa 60 giây.`:`Lỗi đăng nhập: ${code}`)}
  }finally{if(!lock().until||Date.now()>=lock().until)btn.disabled=false}
}
async function handleForgot(){const email=$('login-email').value.trim();if(!email||!/^\S+@\S+\.\S+$/.test(email)){text('login-message','Hãy nhập email Admin hợp lệ trước.');return}const btn=$('forgot-btn');btn.disabled=true;
  try{await fb.sendPasswordResetEmail(auth,email);text('login-message','Đã yêu cầu gửi email khôi phục. Kiểm tra Hộp thư đến và Spam.')}catch(e){text('login-message',`Không gửi được yêu cầu khôi phục: ${e?.code||e?.message}`)}finally{btn.disabled=false}
}
function attachRealtime(){unsubscribe.forEach(fn=>{try{fn()}catch{}});unsubscribe=[];
  unsubscribe.push(fb.onValue(fb.ref(db,ROOT+'/telemetry'),s=>{updateRaw(s.val()||{});setBanner(state.gateway?`Đang kết nối thật · Nhận dữ liệu lúc ${displayTimestamp()}`:'Gateway hoặc dữ liệu Cloud đã cũ. Kiểm tra mạng và nguồn đèn.',state.gateway?'good':'bad')},error=>setBanner('Không có quyền đọc telemetry: '+(error.code||error.message),'bad')));
  const cmdQuery=fb.query(fb.ref(db,ROOT+'/commands'),fb.orderByKey(),fb.limitToLast(50));
  const resultQuery=fb.query(fb.ref(db,ROOT+'/results'),fb.orderByKey(),fb.limitToLast(50));
  unsubscribe.push(fb.onValue(cmdQuery,s=>{commandRows=s.val()||{};if(activeTab==='audit')renderAudit()},e=>setBanner('Không đọc được commands: '+(e.code||e.message),'bad')));
  unsubscribe.push(fb.onValue(resultQuery,s=>{resultRows=s.val()||{};if(activeTab==='audit')renderAudit();const latest=Object.keys(resultRows).sort().at(-1);if(latest){const r=resultRows[latest];if(r?.state==='confirmed')lastAction=`Có kết quả confirmed cho lệnh ${latest.slice(0,8)}…`;renderInspector()}},e=>setBanner('Không đọc được results: '+(e.code||e.message),'bad')));
}
async function initFirebase(){try{
    const [appModule,authModule,dbModule,config]=await Promise.all([
      import('https://www.gstatic.com/firebasejs/13.4.0/firebase-app.js'),
      import('https://www.gstatic.com/firebasejs/13.4.0/firebase-auth.js'),
      import('https://www.gstatic.com/firebasejs/13.4.0/firebase-database.js'),
      import('./firebase-config.js')]);
    if(!config.firebaseConfig||String(config.firebaseConfig.apiKey).includes('YOUR_'))throw Error('Chưa tạo firebase-config.js từ file cấu hình thực của dự án.');
    const app=appModule.initializeApp(config.firebaseConfig);auth=authModule.getAuth(app);db=dbModule.getDatabase(app);fb={...authModule,...dbModule};
    fb.onAuthStateChanged(auth,user=>{
      const logged=Boolean(user);$('login-overlay').classList.toggle('hidden',logged);text('user-badge',user?`🔒 ${user.email||'Admin'}`:'🔒 Chưa đăng nhập');
      if(logged){setLock({count:0,until:0});attachRealtime()}else{unsubscribe.forEach(f=>{try{f()}catch{}});unsubscribe=[];currentRaw={};updateRaw({});setBanner('Bạn cần đăng nhập bằng tài khoản Admin.','bad')}
    });
  }catch(error){text('login-message','Không khởi tạo được Firebase: '+error.message);setBanner('Lỗi cấu hình Firebase: '+error.message,'bad')}
}
function updateDemo(){
  const t=Date.now(),data={updatedAt:t,gateway:true,maxNodes:demoInstalled,mode:0,radio:1,supportsAutoSchedule:true,autoSchedule:false,ok:542,fail:7,tx:549,offlineMask:0,linkDownMask:0,nodes:[]};
  for(let i=0;i<demoInstalled;i++)data.nodes.push({id:i,seen:true,online:true,pwm:i%7===2?70:50,vbat:3710+(i%8)*26,iled:i%14===3?0:12100+(i%8)*130,vdda:3290,rssi:-58-(i%8)*5,age:800,fault:i%14===3?1:0});
  if(Math.floor(t/11000)%2===0 && demoInstalled>5)data.nodes[5].rssi=-96;
  updateRaw(data);setBanner('DEMO: dữ liệu mô phỏng. Không gửi lệnh tới Firebase hoặc các node STM32.');
}
function init(){bindUI();renderAll();refreshLockInfo();
  if(demo){$('login-overlay').classList.add('hidden');$('demo-banner').hidden=false;text('user-badge',`DEMO ${demoInstalled} node · Không đăng nhập`);$('logout-btn').disabled=true;updateDemo();setInterval(updateDemo,3500);return}
  initFirebase();
}
init();
