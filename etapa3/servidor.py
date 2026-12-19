"""Servidor local. Un único propietario de USB del S3 y una cola de órdenes para todos los clientes."""
import sys,asyncio,time,csv,queue,threading,re,os,webbrowser,statistics as st
from pathlib import Path
from collections import deque
root=Path(__file__).resolve().parent
sys.path[:0]=[str(root/'deps'),str(root.parent/'etapa2')]
from aiohttp import web
from experimento import abrir,parse,campos,carpeta
from metricas import filas,resumen
datos=root/'sesiones';datos.mkdir(exist_ok=True)
ordenes=queue.Queue(20)
hist=deque(maxlen=2500)
lock=threading.Lock()
serie=0
nombre=''
puerto_actual=''
activo=False
aviso=''
def puerto():
    global activo,nombre,serie,aviso,puerto_actual
    f=None
    while True:
        try:
            with abrir() as s:
                puerto_actual=s.port
                ultimo=time.monotonic();marca='';nuevo=True
                s.reset_input_buffer()
                while True:
                    if not ordenes.empty():
                        c=ordenes.get()
                        if c in ('perturbacion','retirada'):marca=c
                        else:
                            if c in ('RESET','START'):nuevo=True
                            s.write((c+'\n').encode())
                    linea=s.readline()
                    if linea.strip()==b'ERR':aviso='Configuración rechazada'
                    if linea.strip()==b'OK':aviso=''
                    r=parse(linea)
                    if time.monotonic()-ultimo>3:raise OSError('Sin telemetría')
                    if not r:continue
                    ultimo=time.monotonic()
                    with lock:
                        if nuevo or (hist and (r['ms']<hist[-1]['ms'] or r['modo']!=hist[-1]['modo'])):
                            if f:f.close()
                            nombre=time.strftime('%Y%m%d-%H%M%S')+'-'+str(time.time_ns()%1000000)+'-'+['Manual','P','PI','PID'][int(r['modo'])]
                            f=(datos/(nombre+'.csv')).open('x',newline='',encoding='utf8')
                            w=csv.DictWriter(f,fieldnames=campos+['evento']);w.writeheader()
                            hist.clear();nuevo=False;marca='inicio';base=r['ms']
                        if hist and hist[-1]['ref']!=r['ref']:marca='referencia'
                        r['evento']=marca;marca=''
                        if r['activo'] or not hist or hist[-1]['activo']:w.writerow(r);f.flush()
                        serie+=1;r['n']=serie;r['t']=(r['ms']-base)/1000
                        hist.append(r);activo=True
        except Exception as e:
            activo=False
            if f:f.close()
            print(time.ctime(),e,flush=True)
            while not ordenes.empty():ordenes.get()
            time.sleep(1)
def catalogo():
    return {p.stem:p for p in [*carpeta.glob('escalon*.csv'),*carpeta.glob('fisico*.csv'),*sorted(datos.glob('*.csv'),reverse=True)]}
async def registro(req):
    nombre=req.match_info['id']
    path=catalogo().get(nombre)
    if not path:raise web.HTTPNotFound()
    if req.query.get('csv'):return web.Response(body=await asyncio.to_thread(path.read_bytes),content_type='text/csv',headers={'Content-Disposition':f'attachment; filename="{path.name}"'})
    def calcular():
        a=filas(path)
        a=a[next((i for i,r in enumerate(a) if r['evento']=='inicio'),0):]
        if not a:return {}
        for r in a:r['t']=(r['ms']-a[0]['ms'])/1000
        return {'datos':[r for i,r in enumerate(a) if i%max(1,len(a)//3000)==0 or r['evento'] or i==len(a)-1],'m':resumen(a)}
    return web.json_response(await asyncio.to_thread(calcular))
async def ws(req):
    if req.headers.get('Origin') not in ['http://127.0.0.1:8765','http://localhost:8765']:raise web.HTTPForbidden()
    sock=web.WebSocketResponse(heartbeat=10,max_msg_size=512);await sock.prepare(req)
    async def salida():
        n=0
        while not sock.closed:
            with lock:
                a=list(hist);name=nombre
            ult=[r for r in a[-101:] if r['valido'] and r['activo']]
            dt=[r['ms']-r['edad']+r['rtt'] for r in ult]
            hz=1000*(len(dt)-1)/(dt[-1]-dt[0]) if len(dt)>1 and dt[-1]>dt[0] and a[-1]['edad']<500 and a[-1]['activo'] else 0
            jitter=st.pstdev(y-x for x,y in zip(dt,dt[1:])) if len(dt)>2 else None
            await sock.send_json(dict(ok=activo,puerto=puerto_actual,id=name,hz=hz,jitter=jitter,aviso=aviso,rows=[r for r in a if r['n']>n]))
            if a:n=a[-1]['n']
            await asyncio.sleep(.1)
    task=asyncio.create_task(salida())
    try:
        async for msg in sock:
            c=msg.data
            if activo and isinstance(c,str) and (c in ('START','STOP','RESET','perturbacion','retirada') or re.fullmatch(r'CFG [0-3] -[\d.]+ [\d.]+ [\d.]+ [\d.]+ \d+ [\d.]+ [\d.]+',c)):
                if not ordenes.full():ordenes.put(c)
    finally:task.cancel()
    return sock
if sys.platform=='win32':asyncio.set_event_loop_policy(asyncio.WindowsSelectorEventLoopPolicy())
app=web.Application()
async def lista(req):return web.json_response(list(catalogo()))
async def pagina(req):return web.FileResponse(root/(req.path[1:] or 'index.html'),headers={'Cache-Control':'no-store'})
app.router.add_get('/ws',ws);app.router.add_get('/lista',lista);app.router.add_get('/registro/{id}',registro)
for path in ['/','/app.js','/comparar.js','/estilo.css']:app.router.add_get(path,pagina)
async def arranque(app):
    threading.Thread(target=puerto,daemon=True).start()
    if '--abrir' in sys.argv:threading.Timer(1.5,webbrowser.open,args=('http://127.0.0.1:8765',)).start()
app.on_startup.append(arranque)
web.run_app(app,host='127.0.0.1',port=8765)
