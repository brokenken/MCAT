const fs = require('node:fs'), vm = require('node:vm'), assert = require('node:assert/strict'), path = require('node:path');
const q = vm.runInNewContext(fs.readFileSync(path.join(__dirname,'../ui/ConnectionQuality.js'),'utf8')+'\n({color,description,validDelay})');
for(const v of [-1,undefined,NaN,null,0,50,250,600,2000]){
  assert.equal(q.color(false,v),'#EF4444');
  assert(q.description(false,v).includes('не подтверждено'));
  assert.notEqual(q.color(true,v),'#EF4444');
  assert(!q.description(true,v).includes('не подтверждено'));
}
for(const v of [-1,undefined,NaN,null]){
  assert.equal(q.color(true,v),'#22C55E');
  assert(q.description(true,v).includes('задержка не измерена'));
}
assert.equal(q.color(true,80),'#22C55E');
assert.equal(q.color(true,250),'#F59E0B');
assert.equal(q.color(true,600),'#F05D38');
assert.notEqual(q.color(true,150),q.color(true,80));
assert.notEqual(q.color(true,450),q.color(true,250));
console.log('PASS: confirmed state, missing latency, failed probe, latency gradient');
