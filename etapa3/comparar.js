function tab(compare){
 $('analysis').hidden=!compare;$('control').hidden=compare;
 $('compare').classList.toggle('on',compare);$('live').classList.toggle('on',!compare);
 if(!compare)render();
}
$('live').onclick=()=>tab(false);
const menus=['left','right','extra'];
const etiqueta=s=>s.replace('escalon_','Escalones · ').replace('fisico_','Libro · ');
$('compare').onclick=async()=>{
 tab(true);const lista=await (await fetch('/lista')).json();
 menus.forEach((k,i)=>{
 let old=$(k).value;$(k).replaceChildren(...lista.map(s=>new Option(etiqueta(s),s)));
 $(k).value=lista.includes(old)?old:['escalon_Manual','escalon_PID','escalon_PI'][i];$(k).onchange=loadRecords
 });loadRecords()
};
$('third').onchange=()=>{$('extra').hidden=!$('third').checked;loadRecords()};
$('overlay').onclick=()=>{over=!over;$('overlay').textContent=over?'Separar curvas':'Superponer curvas';drawRecords()};
$('zoom').onclick=()=>{$('zoom').textContent=$('charts').classList.toggle('big')?'Reducir':'Ampliar';drawRecords()};
let ticket=0;
async function loadRecords(){
 let num=++ticket;
 let data=await Promise.all(menus.slice(0,$('third').checked?3:2).map(async(k,j)=>{
 let name=$(k).value,z=await(await fetch('/registro/'+name)).json();
 return {a:z.datos,m:z.m,col:colors[j],name}
 }));
 if(num!==ticket)return;
 experiments=data.filter(d=>d.a?.length);drawRecords()
}
function drawRecords(){
 if(!experiments.length||$('analysis').hidden)return;
 const all=experiments.flatMap(e=>e.a),range=bounds(all),end=Math.max(1,...experiments.map(e=>e.a.at(-1).t));
 $('charts').innerHTML='';
 for(const sets of over?[experiments]:experiments.map(e=>[e])){
 const box=document.createElement('article');box.style.setProperty('--c',sets.at(-1).col);
 box.innerHTML='<div class="row">'+sets.map(e=>'<h2 style="color:'+e.col+'">'+etiqueta(e.name)+'</h2>').join('')+'</div><small>RSSI filtrado · dBm &nbsp; / &nbsp; Referencia discontinua</small><canvas></canvas>';
 $('charts').append(box);plot(box.querySelector('canvas'),sets,0,end,range,false,true)
 }
 const cols=['mae','rmse','ts','sobre','rec','banda'];
 $('results').innerHTML='<table><thead><tr>'+['Ensayo','Kp / Ki / Kd','MAE · dB','RMSE · dB','Estab. · s','Éxitos','Sobreimp. · dB','Recup. · s','En banda'].map(x=>'<th>'+x+'</th>').join('')+'</tr></thead><tbody>'+experiments.map(e=>{
 let r=e.a[0],m=e.m,values=cols.map(k=>fmt(m[k],2)+(k==='banda'&&m[k]!=null?' %':''));values.splice(3,0,m.pasos?m.exitos+'/'+m.pasos:'—');
 let g=r.modo?[r.kp,r.modo>=2?r.ki:0,r.modo===3?r.kd:0].map(x=>fmt(x,3)).join(' / '):'Fija · '+fmt(r.manual,0)+' dBm';
 if(e.a.some(v=>['kp','ki','kd','manual'].some(k=>v[k]!==r[k])))g+=' (inicio)';
 return '<tr><td style="color:'+e.col+'">'+etiqueta(e.name)+'</td><td>'+g+'</td>'+values.map(x=>'<td>'+x+'</td>').join('')+'</tr>'
 }).join('')+'</tbody></table>';
 $('conditions').textContent=experiments.map(e=>etiqueta(e.name)+' · '+fmt(e.a.at(-1).t)+' s · '+[...new Set(e.a.map(r=>r.ref))].join(' / ')+' dBm · ±'+fmt(e.a[0].tol)+' dB · τ '+fmt(e.a[0].tau,2)+' s').join('   |   ')+'. Se exige 1 s en banda. Los tiempos promedian las entradas logradas. — indica que no aplica o no se alcanzó.'+(experiments.some(e=>e.name.startsWith('fisico'))?' El libro se colocó manualmente y la atenuación varió entre ensayos.':'')
}
window.onresize=()=>{render();drawRecords()};