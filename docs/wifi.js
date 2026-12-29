'use strict';
const byId=id=>document.getElementById(id);
const rows=byId('rows'), statusLine=byId('status'), editor=byId('editor');
const encode=s=>new TextEncoder().encode(s);
const hex=s=>Array.from(encode(s),b=>b.toString(16).padStart(2,'0')).join('');
function report(text,ok=false){
  statusLine.textContent=text;
  statusLine.classList.toggle('ok',ok);
}
function validate(list){
  if(!Array.isArray(list)||!list.length||list.length>8) throw Error('Use a list of one to eight networks.');
  const seen=new Set();
  list.forEach((item,i)=>{
    const prefix='Network '+(i+1)+' — ';
    if(!item || typeof item.ssid!=='string'||typeof item.password!=='string')
      throw Error(prefix+'expected an ssid and password.');
    const {ssid,password}=item;
    if(/[\0\r\n]/.test(ssid+password)) throw Error(prefix+'remove line breaks or null characters.');
    if(!ssid||encode(ssid).length>32) throw Error(prefix+'enter a name of 1–32 bytes.');
    if(seen.has(ssid)) throw Error(prefix+'duplicate name. Use one entry per network.');
    seen.add(ssid);
    const n=encode(password).length;
    if(n && (n<8||n>63) && !/^[0-9a-fA-F]{64}$/.test(password))
      throw Error(prefix+'use 8–63 password bytes or a 64-digit hex key.');
  });
  return list;
}
function refresh(){
  [...rows.children].forEach((row,i)=>{
    row.querySelector('small').textContent='NETWORK 0'+(i+1);
    row.querySelector('.remove').hidden=rows.children.length===1;
  });
  byId('add').disabled=rows.children.length>=8;
}
function add(item){
  const row=byId('entry').content.firstElementChild.cloneNode(true);
  const [name,key,open,show]=row.querySelectorAll('input');
  if(item){
    name.value=item.ssid; key.value=item.password;
    open.checked=key.disabled=!key.value;
  }
  open.onchange=()=>{key.disabled=open.checked; if(open.checked) key.value='';};
  show.onchange=()=>{key.type=show.checked?'text':'password';};
  row.querySelector('.remove').onclick=()=>{row.remove();refresh();};
  rows.append(row);
  refresh();
  return name;
}
function reset(){
  rows.replaceChildren(); add(); byId('replace').checked=false; byId('file').value='';
}
byId('add').onclick=()=>{if(rows.children.length<8) add().focus();};
byId('import').onclick=()=>byId('file').click();
byId('file').onchange=async event=>{
  const file=event.target.files[0];
  if(!file) return;
  event.target.value='';
  try{
    if(file.size>32768) throw Error('Choose a small JSON file (up to 32 KB).');
    const list=validate(JSON.parse(await file.text()));
    reset(); rows.replaceChildren(); list.forEach(add);
    report('Imported '+list.length+' locally. Review before saving.',true);
  }catch(e){report(e instanceof SyntaxError?'Invalid JSON. Check the file format.':e.message);}
};

// Only this first-party page handles credentials. Use a separate serial session
// after the installer closes and never request credentials from the board.
async function transfer(port,list,replace){
  await port.open({baudRate:115200,bufferSize:4096});
  let reader,writer,pending='',ended=false;
  const replies=[];
  const sleep=ms=>new Promise(resolve=>setTimeout(resolve,ms));
  try{
    reader=port.readable.getReader();
    writer=port.writable.getWriter();
    const decoder=new TextDecoder();
    async function receive(){
      try{
        for(;;){
          const {value,done}=await reader.read();
          if(done) break;
          const lines=(pending+decoder.decode(value,{stream:true})).split('\n');
          pending=lines.pop().slice(-128);
          for(const line of lines) if(line.startsWith('SCW1 ')&&replies.length<16) replies.push(line.trim());
        }
      }catch{}finally{ended=true;}
    }
    receive();
    async function exchange(command,timeout=3000){
      await writer.write(encode(command+'\n'));
      const until=Date.now()+timeout;
      while(!ended&&!replies.length&&Date.now()<until) await sleep(20);
      return replies.shift();
    }
    let ready=false;
    for(let i=0;i<6&&!ended;i++){
      if(await exchange('SCW1 HELLO',900)==='SCW1 READY'){ready=true;break;}
    }
    if(!ready) throw Error('No SegmentCrew response. Install v0.6.2-beta or later and select its USB port. No passwords sent.');
    if(await exchange('SCW1 BEGIN '+(replace?'R':'M')+list.length)!=='SCW1 OK')
      throw Error('Setup did not start. Reconnect the clock and retry.');
    for(let i=0;i<list.length;i++){
      report('Sending network '+(i+1)+' of '+list.length+' over USB…');
      if(await exchange('SCW1 ADD '+hex(list[i].ssid)+':'+hex(list[i].password))!=='SCW1 OK')
        throw Error('Network '+(i+1)+' was not acknowledged. The list was not saved.');
    }
    const result=await exchange('SCW1 SAVE',5000);
    if(result==='SCW1 FULL') throw Error('More than eight profiles. Nothing changed. Enter a complete list and select Replace to remove unlisted networks.');
    if(result!=='SCW1 SAVED') throw Error('Save not confirmed. Check the clock and reconnect to retry.');
  }finally{
    if(reader){await reader.cancel().catch(()=>{});reader.releaseLock();}
    if(writer) writer.releaseLock();
    await port.close().catch(()=>{});
  }
}
byId('save').onclick=async()=>{
  let list;
  try{
    list=validate([...rows.children].map((row,i)=>{
      const [name,key,open]=row.querySelectorAll('input');
      if(!key.value&&!open.checked) throw Error('Network '+(i+1)+' — enter a password or select Open network.');
      return {ssid:name.value,password:open.checked?'':key.value};
    }));
  }catch(e){report(e.message);return;}
  const replace=byId('replace').checked;
  if(replace&&!confirm('Replace all saved USB and Bluetooth profiles with this list? Unlisted networks will be removed.')) return;
  editor.disabled=byId('save').disabled=true;
  try{
    report('Select the clock’s serial port…');
    const port=await navigator.serial.requestPort();
    report('Checking for SegmentCrew…');
    await transfer(port,list,replace);
    reset();
    report('Saved to the clock. It will restart now. Check for a green Wi-Fi icon and the correct time.',true);
  }catch(e){
    report(e.name==='NotFoundError'?'Port selection cancelled.':e.name==='Error'?e.message:'USB unavailable. Close the installation dialog and any serial monitor, then retry in desktop Chrome or Edge.');
  }finally{editor.disabled=byId('save').disabled=false;}
};
reset();
window.addEventListener('pagehide',reset);
if(navigator.serial) byId('save').disabled=false;
else report('Open in desktop Chrome or Edge with Web Serial enabled to save over USB.');
