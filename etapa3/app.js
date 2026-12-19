const $=id=>document.getElementById(id), modes=['Manual','P','PI','PID'], green='#00786b',orange='#c65316',blue='#52728e', colors=[orange,green,'#7050aa'];
const fmt=(x,n=1)=>x==null?'—':x.toFixed(n).replace('.',',').replace('-','−');
const campos=['ref','kp','ki','kd','manual','tau','tol'];
const keys=['ref','y','error','tx'],tints=[blue,green,'#203e42',orange];
let sock,online=false,paused=false,windowSec=30,mode=3,session='',last=null,live=[],archive=[],archiveStep=1,shown=[],initialized=false,over=false,experiments=[],pending=false;
$('kpis').innerHTML=keys.map((k,i)=>'<article><div><small>'+['Referencia RSSI','RSSI filtrado','Error','Potencia TX'][i]+'</small><div class="num" style="color:'+tints[i]+'"><span id="v'+k+'">—</span><small>'+(i==2?'dB':'dBm')+'</small></div></div><canvas id="s'+k+'"></canvas></article>').join('');
function selector(id,vals,key,cb){
 $(id).innerHTML=vals.map((v,i)=>'<button type="button" class="'+(i===key?'on':'')+'">'+v+'</button>').join('');
 Array.from($(id).children).forEach((b,i)=>b.onclick=()=>{pick(id,i);cb(i)});
}
function pick(id,i){Array.from($(id).children).forEach((b,j)=>b.classList.toggle('on',i===j))}
selector('modes',modes,3,i=>{mode=i;dirty()});
selector('tiempos',['10 s','30 s','60 s','120 s','Todo'],1,i=>{windowSec=[10,30,60,120,0][i];render()});
function dirty(){$('apply').textContent='Aplicar cambios •'}
campos.forEach(k=>{$(k).required=true;$(k).oninput=dirty});
function send(c){if(online&&sock.readyState===1)sock.send(c)}
$('config').onsubmit=e=>{e.preventDefault();send('CFG '+mode+' '+campos.map(k=>Number($(k).value)).join(' '));pending=true};
function notice(s){$('alert').hidden=!s;$('alert').textContent=s}
for(const [k,c] of Object.entries({start:'START',stop:'STOP',reset:'RESET',mark:'perturbacion',unmark:'retirada'}))$(k).onclick=()=>send(c);
$('pause').onclick=()=>{paused=!paused;$('pause').textContent=paused?'▶ Reanudar vista':'Ⅱ  Pausar vista';if(!paused)render()};
$('raw').onchange=render;
function status(ok,port){
 online=ok;$('link').textContent=ok?port+' · Conectado':'S3 · Sin conexión';$('link').className=ok?'':'off';
 for(let k of ['apply','start','stop','reset','mark','unmark'])$(k).disabled=!ok;
 if(!ok){notice('Sin conexión · se conserva la última gráfica');keys.forEach(k=>$('v'+k).textContent='—');$('state').textContent='Sin telemetría';document.querySelector('em').style.color='#b6bfba';$('info').textContent='Esperando al S3';$('mode').textContent='—'}
}
function connect(){
 status(false);sock=new WebSocket('ws://'+location.host+'/ws');
 sock.onclose=()=>{status(false);setTimeout(connect,1200)};
 sock.onmessage=e=>{
 let a=JSON.parse(e.data);status(a.ok,a.puerto);
 if(a.id!==session){initialized=false;session=a.id;live=[];archive=[];archiveStep=1;last=null;paused=false;$('pause').textContent='Ⅱ  Pausar vista';$('csv').href='/registro/'+session+'?csv=1';
 if(a.rows.length===2500){const id=session;fetch('/registro/'+session).then(x=>x.json()).then(x=>{if(session===id&&x.datos)archive=x.datos.filter(r=>r.t<live[0].t)})}}
 for(let r of a.rows){
 if(last&&r.n<=last.n)continue;
 last=r;live.push(r);
 if(live.length>2500){let old=live.shift();if(old.evento||old.n%archiveStep===0)archive.push(old)}
 if(archive.length>5000){archive=archive.filter((r,i)=>r.evento||i%2===0);archiveStep*=2}
 }
 if(!last||!a.ok)return;
 let r=last;
 if(!initialized||(!pending&&!$('apply').textContent.includes('•')&&campos.some(k=>Math.abs(+$(k).value-r[k])>.0006))||(pending&&mode===r.modo&&campos.every(k=>Math.abs(+$(k).value-r[k])<.0006))){
 campos.forEach(k=>$(k).value=r[k]);pick('modes',mode=r.modo);initialized=true;pending=false;$('apply').textContent='Aplicar cambios'}
 $('mode').textContent=modes[r.modo];$('info').textContent=(r.activo?'En marcha':'Detenido')+' · '+fmt(a.hz)+' Hz · '+fmt(r.t,0)+' s';
 $('start').disabled=!!r.activo;$('stop').disabled=!r.activo;
 $('state').textContent=['Inicializando','Manual','Aumentar señal','Disminuir señal','Estable','Saturación','Sin mediciones','Detenido','Verificando banda'][r.estado];
 document.querySelector('em').style.color=['white','#9b43db','#197ee3','#ebc500','#0eb56a','#fd8315','#ee3026','#c0c7bd','#24aaa6'][r.luz];
 notice(a.aviso||(r.estado===6?'Enlace sin mediciones · regulación congelada':paused?'Vista pausada · el estado físico sigue en directo':''));
 $('diag').textContent='RTT '+fmt(r.valido?r.rtt:null,2)+' ms   ·   Jitter '+fmt(a.jitter,2)+' ms   ·   P '+fmt(r.p,2)+' / I '+fmt(r.i,2)+' / D '+fmt(r.d,2)+' dB   ·   Edad '+fmt(r.edad,0)+' ms   ·   Aceptados '+r.enviados+'   ·   Sin muestra o pendientes '+(r.enviados-r.recibidos)+'   ·   Fallos MAC '+r.fallos+'   ·   Ocupados '+r.ocupados+'   ·   Sin memoria '+r.memoria+'   ·   Descartes '+r.viejos+'   ·   GPIO '+r.pin;
 if(!paused&&!$('control').hidden)render()
 }}
// Lienzos a resolución de pantalla. La reducción del historial solo afecta al dibujo.
function surface(canvas){
 const w=canvas.clientWidth,h=canvas.clientHeight,d=devicePixelRatio||1;
 canvas.width=Math.round(w*d);canvas.height=Math.round(h*d);
 const c=canvas.getContext('2d');c.scale(d,d);return [c,w,h]
}
function line(c,a,x,y,key,col,width=2,dash=[],step=false){
 c.beginPath();c.strokeStyle=col;c.lineWidth=width;c.lineJoin='round';c.setLineDash(dash);
 let prev=null;
 for(const r of a){
 let v=r[key];if(v==null||(key==='raw'&&!r.valido)||(['y','error'].includes(key)&&(!r.activo||r.edad>=500))){prev=null;continue}
 if(!prev)c.moveTo(x(r.t),y(v));else{if(step)c.lineTo(x(r.t),y(prev[key]));c.lineTo(x(r.t),y(v))}prev=r
 }
 c.stroke();c.setLineDash([])
}
function bounds(data){
 let lo=0,hi=-100;for(let r of data){for(let v of [r.ref-r.tol,r.ref+r.tol,r.y,$('raw').checked&&r.valido?r.raw:null])if(v!=null){lo=Math.min(lo,v);hi=Math.max(hi,v)}}
 let mid=(hi+lo)/2,delta=Math.max(4,Math.ceil((hi-lo)/2+1));return [Math.floor(mid)-delta,Math.ceil(mid)+delta]
}
function plot(canvas,sets,start,end,range,tx=false,comparison=false){
 const [c,w,h]=surface(canvas),L=43,R=w-14,T=13,B=h-24,[lo,hi]=range;
 if(B<=T)return;
 const x=t=>L+(t-start)/(end-start)*(R-L),y=v=>B-(v-lo)/(hi-lo)*(B-T);
 c.font='12px Segoe UI';c.fillStyle='#647d78';c.strokeStyle='#e4e9e3';c.lineWidth=1;
 function grid(a,b,d,e){c.beginPath();c.moveTo(a,b);c.lineTo(d,e);c.stroke()}
 const ticks=w<650?4:6;
 for(let j=0;j<=ticks;j++){let t=start+(end-start)*j/ticks,q=x(t);grid(q,T,q,B);c.textAlign=j===ticks?'right':'center';c.fillText(fmt(t,end-start<12||comparison?1:0)+' s',q,B+18)}
 let inc=tx?5:Math.max(1,Math.ceil((hi-lo)/(h>230?6:4)));
 for(let v=Math.ceil(lo/inc)*inc;v<=hi;v+=inc){grid(L,y(v),R,y(v));c.textAlign='right';c.fillText(fmt(v,0),L-8,y(v)+4)}
 c.save();c.beginPath();c.rect(L,T,R-L,B-T+1);c.clip();
 for(let [index,set] of sets.entries()){
 let a=set.a;if(!a.length)continue;
 for(let i=0;i<a.length;i++){
 let r=a[i],xx=x(r.t),dw=Math.max(.5,x(a[i+1]?.t??r.t+.05)-xx);
 if(tx&&r.sat){c.fillStyle='#f6a25848';c.fillRect(xx,T,dw,B-T)}
 if(!tx&&index===0){c.fillStyle='#30a77920';c.fillRect(xx,y(r.ref+r.tol),dw,y(r.ref-r.tol)-y(r.ref+r.tol))}
 if((!index||!comparison)&&r.evento&&['referencia','perturbacion','retirada'].includes(r.evento)){
 c.strokeStyle=r.evento==='referencia'?'#7898aa90':'#c78741';c.setLineDash([3,4]);grid(xx,T,xx,B);c.setLineDash([]);
 if(!tx&&r.evento!=='referencia'){c.fillStyle='#805323';c.textAlign='left';c.fillText(({referencia:'Ref.',perturbacion:'Obstáculo',retirada:'Retirada'})[r.evento],Math.min(R-58,xx+4),T+11)}
 }}
 if(tx){c.strokeStyle='#bf723b';c.setLineDash([4,5]);for(let l of [5,15])grid(L,y(l),R,y(l));c.setLineDash([]);line(c,a,x,y,'tx',orange,2,[],true)}
 else{if(!comparison&&$('raw').checked)line(c,a,x,y,'raw','#89aba57a',1.2);
 line(c,a,x,y,'ref',index===0?blue:set.col,1.7,[6,5],true);line(c,a,x,y,'y',set.col,2.3)}
 }
 c.restore()
}
function render(){
 if(!online||!last||$('control').hidden||paused)return;
 let end=Math.max(last.t,windowSec||1),start=windowSec?end-windowSec:0;
 let data=windowSec?live.filter(r=>r.t>=start):archive.concat(live);
 let sets=[{a:data,col:green}];plot($('rss'),sets,start,end,bounds(data));plot($('power'),sets,start,end,[4,16],true);
 keys.forEach((k,i)=>{
 $('v'+k).textContent=fmt((!last.activo||last.edad>=500)&&['error','y'].includes(k)?null:last[k],k==='tx'?0:1);
 let a=live.slice(-180),[c,w,h]=surface($('s'+k)),v=a.map(r=>r[k]).filter(q=>q!=null),lo=Math.min(...v)-.4,hi=Math.max(...v)+.4;
 line(c,a,t=>w*(t-a[0].t)/Math.max(.1,last.t-a[0].t),v=>h-4-(h-8)*(v-lo)/(hi-lo),k,tints[i],1.6,i===0?[4,3]:[],i===3)
 })
}
connect();