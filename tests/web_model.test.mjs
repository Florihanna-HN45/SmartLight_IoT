import assert from 'node:assert/strict';
import {adaptSnapshot,statusName,canControl,csvLine,MAX_VIEW,getCommandResult} from '../firebase_web/public/model.mjs';
const now=Date.now();
const sample={gateway:true,maxNodes:6,updatedAt:now,ok:99,fail:1,mode:0,nodes:Array.from({length:6},(_,id)=>({id,seen:true,online:true,pwm:70,vbat:3730,iled:12300,vdda:3290,rssi:-70,age:1200,fault:0}))};
const six=adaptSnapshot(sample,now,6);
assert.equal(six.supportsAutoSchedule,false);
const scheduled=adaptSnapshot({...sample,supportsAutoSchedule:true,autoSchedule:true},now,6);
assert.equal(scheduled.supportsAutoSchedule,true);assert.equal(scheduled.autoSchedule,true);
assert.equal(six.live,6);assert.equal(six.successRate,99);assert.equal(six.nodes.length,6);assert.equal(six.nodes[0].pwm,70);
for(const cap of [6,20,50,100]){
 const s=adaptSnapshot(sample,now,cap);assert.equal(s.nodes.length,cap);assert.equal(s.installed,6);assert.equal(s.live,6);
 for(let i=6;i<cap;i++){assert.equal(s.nodes[i].state,'not-installed');assert.equal(canControl(s.nodes[i],s),false)}
}
const goodAdc=adaptSnapshot({...sample,nodes:sample.nodes.map(n=>({...n,fault:2}))},now,6);
assert.equal(goodAdc.faults,0);assert.equal(goodAdc.nodes[0].adcOk,true);
const stale=adaptSnapshot({...sample,updatedAt:now-30000},now,100);
assert.equal(stale.gateway,false);assert.equal(stale.live,0);assert.equal(canControl(stale.nodes[1],stale),false);
const corrupt=adaptSnapshot({...sample,nodes:{0:sample.nodes[0],5:{...sample.nodes[5],fault:1,rssi:-99}},maxNodes:6},now,6);
assert.equal(corrupt.nodes[5].state,'fault');assert.equal(corrupt.nodes[1].state,'unknown');
assert.equal(statusName(corrupt.nodes[5]),'CẢNH BÁO TẢI');
assert.equal(getCommandResult('mode_requested').cls,'warn');assert.equal(getCommandResult('confirmed').cls,'good');
assert.equal(getCommandResult('schedule_enabled').cls,'warn');
assert.equal(csvLine(['abc','a"b']), '"abc","a""b"');
console.log('PASS: web model adapt snapshot 6/20/50/100; stale gateway; missing nodes; fault; ack labels; CSV');
