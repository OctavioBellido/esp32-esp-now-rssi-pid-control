"""Métricas sobre el tiempo del S3. Se separan escalones y perturbaciones."""
import statistics as st,math,csv
def filas(path):
    with open(path,encoding='utf-8-sig') as f:
        return [{k:(v if k=='evento' else float(v) if v else None) for k,v in r.items()} for r in csv.DictReader(f)]
def resumen(rows):
    inicio=next((i for i,r in enumerate(rows) if r.get('evento')=='inicio'),0)
    a=rows[inicio:]
    if not a:return {}
    v=[r for r in a if r['activo'] and r['valido'] and r['error'] is not None]
    if not v:return {}
    # Permanencia continua de 1 s. Un hueco > 160 ms invalida la ventana.
    cortes=[0]+[i for i in range(1,len(a)) if a[i]['ref']!=a[i-1]['ref'] or a[i].get('evento') in ('perturbacion','retirada')]
    ts=[];rec=[];overs=[];sesgo=[];osc=[];s=[] 
    for j,i in enumerate(cortes):
        b=a[i:cortes[j+1] if j+1<len(cortes) else len(a)]
        tramo=[r for r in b if r['activo'] and r['valido'] and r['y'] is not None]
        if not tramo:continue
        t0=b[0]['ms'];ultimo=t0;entra=None;tiempo=None
        for r in tramo:
            if r['ms']-ultimo>160:entra=None
            if abs(r['error'])>r['tol']:entra=None
            elif entra is None:entra=r['ms']
            elif r['ms']-entra>=1000:
                tiempo=(entra-t0)/1000;break
            ultimo=r['ms']
        fin=[r['error'] for r in tramo if r['ms']>=b[-1]['ms']-2000]
        if fin:
            sesgo.append(abs(st.mean(fin)));osc.append(st.pstdev(fin))
        if b[0].get('evento') in ('perturbacion','retirada'):rec.append(tiempo)
        elif i and a[i]['ref']!=a[i-1]['ref']:
            ts.append(tiempo)
            signo=1 if a[i]['ref']>a[i-1]['ref'] else -1
            overs.append(max(0,max(-signo*r['error'] for r in tramo)))
        s.append(tiempo)
    def media(l):
        x=[u for u in l if u!=None]
        return st.mean(x) if x else None
    dt=[(r['ms']-r['edad']+r['rtt'])-(q['ms']-q['edad']+q['rtt']) for q,r in zip(v,v[1:])]
    dur=(a[-1]['ms']-a[0]['ms']+50)/1000
    return dict(mae=st.mean(abs(r['error']) for r in v),rmse=math.sqrt(st.mean(r['error']**2 for r in v)),
        final=media(sesgo),sigma=media(osc),ts=media(ts if ts else s),exitos=sum(t!=None for t in ts),pasos=len(ts),
        sobre=media(overs),rec=media(rec),sat=100*st.mean(r['sat'] for r in v),
        hz=len(v)/dur,rtt=st.median(r['rtt'] for r in v),jitter=st.pstdev(dt) if dt else None,
        banda=100*st.mean(abs(r['error'])<=r['tol'] for r in v),cambios=sum(q['tx']!=r['tx'] for q,r in zip(v,v[1:]))/dur)
if __name__=='__main__':
    from experimento import carpeta
    with open(carpeta.parent/'metricas.csv','w',newline='') as f:
        w=None
        for p in sorted(carpeta.glob('*.csv')):
            if p.stem=='caracterizacion':continue
            x=resumen(filas(p))
            if not x:continue
            if not w:w=csv.writer(f);w.writerow(['nombre',*x])
            w.writerow([p.stem,*x.values()])
            print(p.stem,*[round(v,2) if v!=None else '-' for v in x.values()])