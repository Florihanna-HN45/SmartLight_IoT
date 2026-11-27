
const demo = new URLSearchParams(location.search).get('demo')==='1'||location.protocol==='file:';
let values=Array.from({length:6},()=>({seen:false,online:false,pwm:0,vbat:0,iled:0,vdda:0,rssi:-127,age:999999,fault:0}));
let previous=null, editing=new Set();
const $=id=>document.getElementById(id);
const modeNames=['ĐÈN ĐUỔI','THỦ CÔNG','BẬT HẾT','ĐANG TẮT','ĐÃ DỪNG'];
const modeDesc=['Bật từng đèn theo chu kỳ 70%','Điều chỉnh các node riêng lẻ','Bật toàn tuyến và duy trì mức sáng','Đang gửi lệnh tắt từng đèn','Đã tắt toàn tuyến'];
function init(){
  if(demo){$('demo-note').hidden=false;$('conn-text').textContent='DEMO';$('conn-dot').classList.add('ok');}
  $('network').innerHTML=Array.from({length:6},(_,n)=>`<div class="hop" id="hop-${n}">N${n}</div>${n<5?'<span class="arrow">›</span>':''}`).join('');
  $('nodes').innerHTML=Array.from({length:6},(_,n)=>`<article class="node" id="node-${n}"><div class="node-head"><div class="node-ident"><div class="bulb" id="lamp-${n}">☼</div><div><div class="node-name">Node ${n}</div><div class="node-type">${n===0?'Điều khiển trung tâm':'Đèn đường · Relay RF'}</div></div></div><div class="status unknown" id="status-${n}">Chưa biết</div></div><div class="brightness"><span>Mức điều chỉnh</span><strong id="pct-label-${n}">70%</strong></div><input class="slider" id="slider-${n}" type="range" min="0" max="100" value="70" aria-label="Độ sáng Node ${n}"><div class="node-actions"><button class="btn small primary" data-apply="${n}">Áp dụng</button><button class="btn small" data-on="${n}">Bật 70%</button><button class="btn small danger" data-off="${n}">Tắt</button></div><div class="measure"><div class="metric"><label>Điện áp pin</label><b id="bat-${n}">—</b></div><div class="metric"><label>Dòng LED</label><b id="led-${n}">—</b></div><div class="metric"><label>Nguồn STM32</label><b id="vdda-${n}">—</b></div><div class="metric"><label>RSSI bản tin</label><b id="rssi-${n}">—</b></div></div><div class="node-foot" id="age-${n}">Chưa nhận dữ liệu</div></article>`).join('');
  document.querySelectorAll('.slider').forEach(e=>e.addEventListener('input',()=>{const id=+e.id.split('-')[1];editing.add(id);$('pct-label-'+id).textContent=e.value+'%';}));
  document.querySelectorAll('[data-apply]').forEach(b=>b.onclick=()=>control(+b.dataset.apply,+$('slider-'+b.dataset.apply).value));
  document.querySelectorAll('[data-on]').forEach(b=>b.onclick=()=>control(+b.dataset.on,70));
  document.querySelectorAll('[data-off]').forEach(b=>b.onclick=()=>control(+b.dataset.off,0));
  document.querySelectorAll('[data-mode]').forEach(b=>b.onclick=()=>setMode(b.dataset.mode));
}
function note(t){$('notice').textContent=t;$('notice').classList.add('show');}
async function request(path,data){
  if(demo){note('DEMO: thao tác không gửi đến thiết bị.');return;}
  const r=await fetch(path,{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:new URLSearchParams(data)});
  const dataJson=await r.json();
  if(!r.ok)throw Error(dataJson.error||('HTTP '+r.status));
  note('Đã gửi tới UART, đang chờ Node 0 xử lý (yêu cầu #'+dataJson.requestId+').');
}
async function control(node,pwm){try{await request('/api/control',{node,pwm});editing.delete(node);}catch(e){note('Không gửi được: '+e.message)}}
async function setMode(mode){try{await request('/api/mode',{mode});}catch(e){note('Không gửi được: '+e.message)}}
function view(s){
  const gw=!!s.gateway;
  $('conn-dot').className='dot'+(gw||demo?' ok':'');
  $('conn-text').textContent=demo?'DEMO · Không có thiết bị':gw?'Node 0 đã kết nối':'Mất kết nối Node 0';
  $('live-count').textContent=s.nodes.filter(n=>n.online).length;
  $('cmd-ok').textContent=s.ok??'—';$('cmd-fail').textContent=s.fail??'—';$('cmd-tx').textContent=s.tx??'—';
  $('mode-name').textContent=modeNames[s.mode]||'KHÔNG RÕ';$('mode-desc').textContent=modeDesc[s.mode]||'';
  s.nodes.forEach((v,i)=>{
    values[i]=v;
    $('status-'+i).className='status '+(v.online?'online':(v.seen?'':'unknown'));
    $('status-'+i).textContent=v.online?'Online':v.seen?'Offline / cũ':'Chưa có dữ liệu';
    $('lamp-'+i).className='bulb'+(v.online&&v.pwm>0?' lit':'');
    $('hop-'+i).className='hop'+(v.online?' live':'');
    if(!editing.has(i)){$('slider-'+i).value=v.pwm;$('pct-label-'+i).textContent=v.pwm+'%';}
    $('bat-'+i).textContent=v.seen?(v.vbat/1000).toFixed(2)+' V':'—';
    $('led-'+i).textContent=v.seen?(v.iled/1000).toFixed(2)+' mA':'—';
    $('vdda-'+i).textContent=v.seen?(v.vdda/1000).toFixed(2)+' V':'—';
    $('rssi-'+i).textContent=v.seen&&v.rssi>-125?v.rssi+' dBm':'—';
    $('age-'+i).textContent=v.seen?'Dữ liệu cuối: '+Math.round(v.age/1000)+' giây trước'+(v.fault?' · CẢNH BÁO '+v.fault:''):'Chưa nhận bản tin STATUS';
  });
  $('updated').textContent='Lần cập nhật Web: '+new Date().toLocaleTimeString('vi-VN');
  if(previous && previous.lastAction?.id!==s.lastAction?.id)editing.clear();
  if(s.lastAction?.state && s.lastAction.state!=='none' && (!previous||s.lastAction.state!==previous.lastAction.state||s.lastAction.id!==previous.lastAction.id)) {
    const names={sent_wait_ack:'Đã gửi, chờ UART ACK',accepted:'Node 0 đã nhận, đang đợi STATUS đích',mode_requested:'Chế độ đã được yêu cầu (đợi trạng thái thực tế)',confirmed:'Đèn đích xác nhận thành công',failed_timeout:'Hết thời gian xác nhận từ đèn đích',rejected_busy:'Node 0 đang bận, lệnh bị từ chối',uart_ack_timeout:'Không có ACK từ Node 0 qua UART'};
    note('Yêu cầu #'+s.lastAction.id+': '+(names[s.lastAction.state]||s.lastAction.state));
  }
  previous=s;
}
let mockTick=0;
function mock(){mockTick++;const bright=(mockTick%6);return {gateway:false,mode:0,tx:mockTick*2,ok:mockTick*2-1,fail:0,lastAction:{id:0,state:'none'},nodes:Array.from({length:6},(_,i)=>({seen:true,online:true,pwm:i===bright?70:0,vbat:3850-i*40,iled:i===bright?17000:0,vdda:3300,rssi:-58-i*4,age:320,fault:0}))};}
async function refresh(){try{view(demo?mock():await (await fetch('/api/state',{cache:'no-store'})).json());}catch(e){$('conn-dot').className='dot';$('conn-text').textContent='Mất kết nối Web / Gateway';}}
init();refresh();setInterval(refresh,1500);
