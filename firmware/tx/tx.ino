#include "local.h"
#include <WiFi.h>
#include <esp_wifi.h>
#include <esp_now.h>
#include <esp_timer.h>
#include <atomic>

constexpr uint8_t canal = 6;
constexpr uint32_t marca = 0x50494432;
struct __attribute__((packed)) Paquete {
  uint32_t magic, serie, seq;
  int8_t rssi; // 0 en la consulta, RSSI de ida en el eco
};
struct Evento { Paquete p; int64_t us; };
QueueHandle_t cola;
int8_t limite;
std::atomic<bool> ocupado{false};
std::atomic<uint32_t> recibidos{0}, desbordes{0}, saltos{0}, memoria{0}, otros{0};
#if CONFIG_IDF_TARGET_ESP32S3
const char *rol = "S3-TX";
const uint8_t par[] = {RX_MAC};
#elif CONFIG_IDF_TARGET_ESP32
const char *rol = "32S-RX";
const uint8_t par[] = {TX_MAC};
#else
#error Placa desconocida
#endif

std::atomic<uint32_t> acuses{0}, fallos{0};
void enviado(const esp_now_send_info_t *, esp_now_send_status_t estado) {
  if (estado == ESP_NOW_SEND_SUCCESS) ++acuses;
  else ++fallos;
  ocupado=false;
}
esp_err_t enviar(Paquete &p) {
  if(ocupado.exchange(true)) { ++saltos; return ESP_ERR_INVALID_STATE; }
  esp_err_t err=esp_now_send(par,(uint8_t*)&p,sizeof(p));
  if(err) {
    ocupado=false;
    if(err==ESP_ERR_ESPNOW_NO_MEM) ++memoria;
    else ++otros;
  }
  return err;
}

void recibe(const esp_now_recv_info_t *info, const uint8_t *datos, int n) {
  Evento e;
  e.us = esp_timer_get_time();
  if (n != sizeof(Paquete) || memcmp(info->src_addr,par,6)) return;
  memcpy(&e.p,datos,n);
  if (e.p.magic != marca) return;
#if CONFIG_IDF_TARGET_ESP32
  if (e.p.rssi != 0 || !info->rx_ctrl) return;
  e.p.rssi = info->rx_ctrl->rssi;
#endif
  if (e.p.rssi < 0) {
    ++recibidos;
    if(!xQueueSend(cola,&e,0)) ++desbordes;
  }
}

bool potencia(int dbm) {
  return esp_wifi_set_max_tx_power(4*dbm)==ESP_OK &&
         esp_wifi_get_max_tx_power(&limite)==ESP_OK;
}

#include <Preferences.h>
Preferences nv;
int pinLed=48, modo=3, manual=11, tx=11, color=-1;
float ref=-51,kp=.58,ki=1.2,kd=.035,tau=.26,tol=1;
float y=NAN,der=0,cp=0,ci=0,cd=0,u=11;
bool marcha=true,cambio=true,estable=false;
uint32_t dentro=0,prueba=0;
int64_t ultimo=0,proximo=0;
uint32_t aceptados=0,validos=0,descartes=0;
Paquete consulta={marca,0,0,0};
struct Turno {uint32_t seq; int64_t inicio; int nivel;};
Turno turnos[8]{};
int muestra=0,nivel=11;
int64_t hora=0;
float rtt=0;
// Inicial, manual, subir, bajar, estable, limite, sin eco, detenido, en banda
// El bloqueo del USB sin lector nunca suspende la tarea de control.
QueueHandle_t salida;
struct Mensaje {char txt[320];};
void escribirUSB(void*){
  Mensaje m;
  for(;;){
    if(xQueueReceive(salida,&m,portMAX_DELAY) && Serial) Serial.print(m.txt);
  }
}
void setup() {
  nv.begin("pidled",false); pinLed=nv.getInt("pin",48); rgbLedWrite(pinLed,9,9,9); consulta.serie=esp_random();
  Serial.begin(115200);
  Serial.setTimeout(100);
  salida=xQueueCreate(1,sizeof(Mensaje));
  xTaskCreate(escribirUSB,"usb",4096,nullptr,1,nullptr);
  if(nv.getBool("ajuste",false)){
    ref=nv.getFloat("ref",ref);kp=nv.getFloat("kp",kp);
    ki=nv.getFloat("ki",ki);kd=nv.getFloat("kd",kd);tau=nv.getFloat("tau",tau);
  }
  cola = xQueueCreate(12,sizeof(Evento));
  WiFi.persistent(false);
  esp_now_peer_info_t peer{};
  memcpy(peer.peer_addr,par,6);
  peer.channel = canal;
  peer.ifidx = WIFI_IF_STA;
  if (!cola || !WiFi.mode(WIFI_STA) || esp_wifi_set_ps(WIFI_PS_NONE) ||
      esp_wifi_set_channel(canal,WIFI_SECOND_CHAN_NONE) || esp_now_init() ||
      esp_now_add_peer(&peer) || esp_now_register_recv_cb(recibe) ||
      esp_now_register_send_cb(enviado) ||
      !potencia(11)) {
    for (;;) { Serial.printf("ERROR %s radio\n",rol); delay(1000); }
  }
}


void luz(int c){
  static const byte rgb[][3]={{9,9,9},{18,0,25},{0,2,32},{25,20,0},{0,26,3},{32,6,0},{32,0,0},{0,0,0},{0,14,17}};
  if(color!=c){rgbLedWrite(pinLed,rgb[c][0],rgb[c][1],rgb[c][2]);color=c;}
}
void orden(String s){
  int m,h,p;
  float a,b,c,d,e,f;
  if(sscanf(s.c_str(),"CFG %d %f %f %f %f %d %f %f",&m,&a,&b,&c,&d,&h,&e,&f)==8 &&
     m>=0 && m<=3 && a>=-95 && a<=-15 && b>=0 && b<=5 && c>=0 && c<=10 &&
     d>=0 && d<=1 && h>=5 && h<=15 && e>=.03f && e<=3 && f>=.25 && f<=8){
    cambio |= modo!=m || kp!=b || ki!=c || kd!=d;
    modo=m;ref=a;kp=b;ki=c;kd=d;manual=h;tau=e;tol=f;
    dentro=0;estable=false;
  }else if(s=="STOP"){marcha=false;}
  else if(s=="START"||s=="RESET"){
    if(s=="RESET"){ci=cp=cd=der=0;y=NAN;ultimo=0;tx=11;}
    marcha=true;cambio=true;dentro=0;estable=false;
  }else if(sscanf(s.c_str(),"LED %d",&p)==1 && (p==38||p==48)){
    luz(7);pinLed=p;color=-1;prueba=millis();
  }else if(s=="DEFAULT"){
    nv.putFloat("ref",ref);nv.putFloat("kp",kp);nv.putFloat("ki",ki);
    nv.putFloat("kd",kd);nv.putFloat("tau",tau);nv.putBool("ajuste",true);
  }else if(s=="SAVE"){nv.putInt("pin",pinLed);prueba=0;}
  else {Serial.println("ERR");return;}
  Serial.println("OK");
}
// Solo se usa el eco mas reciente, ordenado por tiempo de envio.
void recoger(){
  Evento e;
  while(xQueueReceive(cola,&e,0)){
    Turno t=turnos[e.p.seq%8];
    if(e.p.serie!=consulta.serie || t.seq!=e.p.seq || t.inicio<=max(ultimo,hora)
       || esp_timer_get_time()-t.inicio>160000 || e.us<t.inicio){++descartes;continue;}
    hora=t.inicio;rtt=(e.us-hora)*.001f;muestra=e.p.rssi;nivel=t.nivel;
  }
}
void paso(int64_t ahora){
  bool fresco=hora>ultimo && ahora-hora<=160000;
  if(fresco){
    ++validos;
    float dt=(hora-ultimo)*1e-6f;
    bool reinicio=!ultimo || dt>.5 || isnan(y);
    if(reinicio){y=muestra;der=0;cambio=true;dentro=0;estable=false;}
    else{
      float antes=y;
      y+=(1-expf(-dt/tau))*(muestra-y);
      der+=dt/(.18f+dt)*((y-antes)/dt-der);
    }
    ultimo=hora;
    float error=ref-y;
    if(fabsf(error)>tol){dentro=0;if(fabsf(error)>tol+.2f)estable=false;}
    else if(!dentro)dentro=millis();
    else if(millis()-dentro>=1000)estable=true;
    cp=modo?kp*error:0;cd=modo==3?-kd*der:0;
    // Transferencia sin salto integral y anti-windup condicional.
    if(modo<2 || ki==0)ci=0;
    else if(cambio)ci=constrain(tx-11-cp-cd,-6.f,4.f);
    else if(marcha && dt<.2f){
      float v=11+cp+ci+cd;
      if(!((v>=15 && error>0)||(v<=5 && error<0)))
        ci=constrain(ci+ki*dt*error,-6.f,4.f);
    }
    cambio=false;
  }
  int edad=ultimo?(ahora-ultimo)/1000:99999;
  bool perdido=edad>=500;
  if(perdido){estable=false;dentro=0;}
  u=modo?11+cp+ci+cd:manual;
  if(marcha && (!modo||fresco)){
    // Cuantizador con histeresis y rampa de un dB por actualizacion.
    if(u>tx+.63f && tx<15)++tx;
    else if(u<tx-.63f && tx>5)--tx;
  }
  if(limite!=4*tx && !potencia(tx)){tx=limite/4;++otros;}
  bool sat=(tx==15||tx==5);
  float err=ref-y;
  int estado=!marcha?7:perdido?6:!modo?1:
    ((tx==15 && err>tol)||(tx==5 && err< -tol))?5:estable?4:
    err>tol?2:err< -tol?3:8;
  if(prueba && millis()-prueba<14000)estado=(millis()-prueba)/2000;
  else prueba=0;
  if(millis()<750)estado=0;
  luz(estado==6 && millis()%600>=300?7:estado);
  if(marcha){
    ++consulta.seq;
    Turno &t=turnos[consulta.seq%8];t={consulta.seq,esp_timer_get_time(),limite/4};
    if(!enviar(consulta))++aceptados;
  }
  // Telemetria CSV. El control no espera al puerto USB.
  {
    Mensaje msg;
    snprintf(msg.txt,sizeof(msg.txt),"T,%lld,%d,%d,%d,%.2f,%.3f,%.3f,%.3f,%d,%.3f,%.2f,%d,%.3f,%.3f,%.2f,%d,%.3f,%.3f,%.3f,%.3f,%d,%d,%d,%d,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%d\n",
      ahora/1000,marcha,modo,fresco,ref,kp,ki,kd,manual,tau,tol,fresco?muestra:0,y,err,limite*.25f,nivel,cp,ci,cd,fresco?rtt:0,edad,estado,color,sat,
      consulta.seq,aceptados,validos,fallos.load(),saltos.load(),memoria.load(),otros.load(),descartes,desbordes.load(),pinLed);
    xQueueOverwrite(salida,&msg);
  }
}
void loop(){
  static String linea;
  while(Serial.available()){
    char c=Serial.read();
    if(c=='\n'){linea.trim();orden(linea);linea="";}
    else if(linea.length()<120)linea+=c;
  }
  recoger();
  int64_t ahora=esp_timer_get_time();
  if(ahora>=proximo){
    proximo+=50000;if(proximo<=ahora)proximo=ahora+50000;
    paso(ahora);
  }
  delay(1);
}