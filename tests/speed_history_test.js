const assert = require('node:assert/strict'), fs = require('node:fs'), path = require('node:path'), vm = require('node:vm');
const h = vm.runInNewContext(fs.readFileSync(path.join(__dirname,'../ui/common/SpeedHistory.js'),'utf8')+'\n({bytesPerSecond,append,appendRaw,trim,segments,scale})');
assert.equal(h.bytesPerSecond('12,48 МБ/с'),12480000);
assert.equal(h.bytesPerSecond('0.0 КБ/с'),0);
for (const v of ['—','',null,'-1 МБ/с','NaN','42 ms','2 Mbps']) assert.equal(h.bytesPerSecond(v),null);
let samples=[];
for(let i=0;i<100;i++) samples=h.appendRaw(samples,1234567.89,0,i*2000);
assert.equal(samples.length,30);
assert.equal(samples[0].time,140000);
assert.equal(samples.at(-1).down,1234567.89);
assert.equal(samples.at(-1).up,0);
assert.equal(h.segments(samples,'down').length,1);
assert.equal(h.segments(samples,'up').length,1);
assert.equal(h.scale(samples),1234567.89);
let s=[];
for(const t of [0,2000,4500,9800]) s=h.appendRaw(s,1,2,t);
assert.equal(h.segments(s,'down').length,1); // ordinary delayed callbacks
s=h.appendRaw(s,-1,-1,11800);
s=h.appendRaw(s,0,0,13800);
assert.equal(h.segments(s,'down').length,2); // explicit missing measurement
s=h.appendRaw(s,100,200,22000);
assert.equal(h.segments(s,'down').length,3); // genuinely missing data >7s
assert.equal(h.trim(s,83000).length,0);
assert.equal(h.appendRaw(s,0,0,1).length,1); // clock reset
assert.equal(h.appendRaw(s,7,8,22000).length,s.length); // duplicate timestamp
assert.equal(h.scale([]),1000);
console.log('PASS: raw rates, zero, timing jitter, 60s window, real gaps, clock reset, scale');
