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

void setup() {
  Serial.begin(115200);
  Serial.setTimeout(100);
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


void estado() {
  Serial.printf("STAT,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%d\n",millis(),
    recibidos.load(),acuses.load(),fallos.load(),saltos.load(),memoria.load(),
    otros.load(),desbordes.load(),int(ocupado.load()));
}
#if CONFIG_IDF_TARGET_ESP32S3
void ecos() {
  Evento e;
  while(xQueueReceive(cola,&e,0))
    Serial.printf("E,%lu,%lu,%lld,%d\n",e.p.serie,e.p.seq,e.us,e.p.rssi);
}
// Comando: RUN hz segundos dBm. Cada tramo tiene una serie propia.
void tramo(String orden) {
  int hz,seg,dbm;
  if(sscanf(orden.c_str(),"RUN %d %d %d",&hz,&seg,&dbm)!=3 ||
     (hz!=10 && hz!=20 && hz!=50) || seg<1 || seg>180 ||
     (dbm!=5 && dbm!=11 && dbm!=15) || !potencia(dbm)){
    Serial.println("ERROR comando/potencia"); return;
  }
  delay(100);
  ecos();
  Paquete p={marca,esp_random(),0,0};
  Serial.printf("INICIO,%lu,%d,%d,%d,%d,%d\n",p.serie,hz,seg,dbm,limite,ESP_ERR_ESPNOW_NO_MEM);
  estado();
  int64_t base=esp_timer_get_time();
  for(int i=0;i<=hz*seg;++i){
    int64_t cita=base+i*(1000000/hz);
    while(esp_timer_get_time()+1600<cita){ ecos(); delay(1); }
    while(esp_timer_get_time()<cita){}
    if(i==hz*seg) break;
    ++p.seq;
    int64_t t=esp_timer_get_time();
    esp_err_t err=enviar(p);
    Serial.printf("D,%lu,%lld,%lld,%d\n",p.seq,t,t-base,err);
  }
  for(int i=0;i<500;++i){ ecos(); delay(1); }
  estado();
  Serial.printf("FIN,%lu\n",p.serie);
}
#endif
void loop(){
  static uint32_t proximo=0;
  if(int32_t(millis()-proximo)>=0){
    Serial.printf("LISTO %s %s canal=%d qdBm=%d ms=%lu\n",rol,WiFi.macAddress().c_str(),canal,limite,millis());
    estado();
    proximo=millis()+1000;
  }
#if CONFIG_IDF_TARGET_ESP32S3
  if(Serial.available()) tramo(Serial.readStringUntil('\n'));
  delay(2);
#else
  Evento e;
  if(xQueueReceive(cola,&e,pdMS_TO_TICKS(10))) enviar(e.p);
#endif
}
