import {spawn} from "node:child_process"; import fs from "node:fs";
const [,, url, out] = process.argv;
const p = spawn("/Applications/Google Chrome.app/Contents/MacOS/Google Chrome", ["--headless=new","--remote-debugging-port=9335",`--user-data-dir=${out}/chrome`,"--no-first-run","--autoplay-policy=no-user-gesture-required","--window-size=1100,1000","about:blank"],{stdio:"ignore"});
const sleep = ms => new Promise(r=>setTimeout(r,ms));
try {
  let t; for (let i=0;i<50&&!t;i++){ await sleep(200); try{ t=(await (await fetch("http://127.0.0.1:9335/json")).json()).find(x=>x.type=="page"); }catch{} }
  const ws = new WebSocket(t.webSocketDebuggerUrl); await new Promise(r=>ws.onopen=r);
  let id=0; const w=new Map();
  ws.onmessage=e=>{const m=JSON.parse(e.data); if(m.id){w.get(m.id)(m)} else if(m.method=="Runtime.exceptionThrown") console.log("EXC",m.params.exceptionDetails.text); else if(m.method=="Runtime.consoleAPICalled") console.log("console",m.params.type,m.params.args.map(a=>a.value).join(" "));};
  const c=(method,params={})=>new Promise(r=>{const i=++id; w.set(i,r); ws.send(JSON.stringify({id:i,method,params}))});
  const ev=async x=>(await c("Runtime.evaluate",{expression:x,awaitPromise:true,returnByValue:true})).result.result.value;
  const shot=async n=>fs.writeFileSync(`${out}/${n}.png`,Buffer.from((await c("Page.captureScreenshot")).result.data,"base64"));
  await c("Runtime.enable"); await c("Page.enable"); await c("Page.navigate",{url}); await sleep(1500);
  await ev(`document.getElementById("go").click()`); await sleep(2500);
  console.log("status:",await ev(`document.getElementById("status").textContent`),"| alert:",await ev(`document.getElementById("alert").textContent`),"| cpu:",await ev(`document.getElementById("cpu").textContent`));
  await shot("emu_on");
  for (const [t,k,cd] of [["keyDown","p","KeyP"],["keyUp","p","KeyP"],["keyDown","a","KeyA"]]) { await c("Input.dispatchKeyEvent",{type:t,key:k,code:cd,text:t=="keyDown"?k:undefined}); await sleep(2500); }
  await sleep(600); await shot("emu_key");
  console.log("status:",await ev(`document.getElementById("status").textContent`));
  ws.close();
} finally { p.kill(); }
