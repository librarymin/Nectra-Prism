import fs from 'node:fs';
import assert from 'node:assert/strict';
import {spawnSync} from 'node:child_process';
const html=fs.readFileSync('../Nectra-Prism-Editor-1.0.0-RC1-KO.html','utf8');
// Match the actual embedded engine bytes, not another build.
const start=html.indexOf('AGFzbQ');assert(start>=0);const match=html.slice(start,html.indexOf("'",start));
assert(match);const bytes=Buffer.from(match,'base64');assert(bytes.equals(fs.readFileSync('engine.wasm')));
const core=new WebAssembly.Instance(new WebAssembly.Module(bytes)).exports;
const wav=fs.readFileSync('../Samples/Prism-DAW-60s.wav');
let offset=12;while(wav.toString('ascii',offset,offset+4)!=='data')offset+=8+wav.readUInt32LE(offset+4)+(wav.readUInt32LE(offset+4)%2);
const n=wav.readUInt32LE(offset+4)/2;const x=new Float32Array(n);
for(let i=0;i<n;i++)x[i]=wav.readInt16LE(offset+8+i*2)/32768;
assert(core.setChain(0));core.startDSP(48000,0);assert.equal(core.delay(),127);
const k=new Float32Array(core.memory.buffer,core.knobs(),27);k.set([0,0,1,.60,0,0,0,0,1,0,.92,.5,0,0,0,0,0,.20,0,0,.80,.80,.90,.50,.50,.32,0]);core.voiceMode(0);
const y=new Float32Array(n);const buf=new Float32Array(core.memory.buffer,core.bufferAt(0),4096);
for(let i=0;i<n+127;i+=64){const count=Math.min(64,n+127-i);buf.fill(0);buf.set(x.subarray(i,i+count));core.processDSP(count,1);for(let j=0;j<count;j++)if(i+j>=127)y[i+j-127]=buf[j];}
const input=Buffer.alloc(8+4*n);input.writeUInt32LE(n);Buffer.from(x.buffer).copy(input,8);
const run=spawnSync(process.argv[2],['48000','1'],{input,maxBuffer:4*n+10000});assert.equal(run.status,0);const native=new Float32Array(run.stdout.buffer,run.stdout.byteOffset,n);let peak=0,err=0,energy=0;
for(let i=0;i<n;i++){assert(Number.isFinite(y[i]));peak=Math.max(peak,Math.abs(y[i]-native[i]));err+=(y[i]-native[i])**2;energy+=native[i]**2;}
console.log(`Embedded WASM, 60s Discord render, delay ${core.delay()}, native difference peak ${peak}, residual ${10*Math.log10(err/energy)} dB`);assert(peak<.0002);console.log('PASS');
