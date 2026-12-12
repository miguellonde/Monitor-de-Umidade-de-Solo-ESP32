/*
  Esse código controla um sistema de irrigação automática usando um ESP32, um
  sensor capacitivo de umidade de solo, três LEDs e um servo motor.

  Funciona assim:
  O sensor (no pino 34) mede a umidade da terra e retorna um valor em milivolts (mV).
  Nesse sensor, quanto mais baixa a tensão, mais úmido tá o solo. Quando a terra
  seca (ou o sensor fica fora do vaso), a tensão sobe.

  Como a leitura analógica do ESP32 costuma oscilar um pouco por ruído, a função
  ler_tensao_media_mv() faz 32 leituras seguidas, descarta a maior e a menor e tira
  a média das 30 restantes. Assim a leitura fica bem mais estável.

  A cada 1 segundo o código avalia essa média:
  - Abaixo de 100 mV: erro (fio solto ou curto no GND). Apaga os LEDs e fecha o servo.
  - Até 1250 mV (Úmido): acende o LED verde (pino 25) e deixa o servo em 0° (fechado).
  - Entre 1250 mV e 1750 mV (Intermediário): acende o LED amarelo (pino 26) e mantém
    o servo fechado.
  - Acima de 1750 mV (Seco): acende o LED vermelho (pino 27) e gira o servo (pino 33)
    para 90°, simulando a abertura do irrigador.

  A função definir_irrigador() guarda se o servo já tá aberto ou fechado e só envia
  comando pro motor quando o estado muda, evitando que ele fique tremendo à toa.

  Na parte de IoT, o ESP32 conecta no Wi-Fi e manda avisos direto pro celular por
  meio de um bot no Telegram. Pra não ficar inundando o chat de mensagem a cada
  segundo, ele só envia o alerta quando o estado do solo muda, já informando se o
  irrigador ficou aberto ou fechado.
*/

#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <UniversalTelegramBot.h>
#include <ESP32Servo.h>

const char* ssid = "esp32pf";
const char* password = "irrigacao";

const char* bot_token = "9239098885:AAElRaHjBeLk3RdYVgER6jXUsJn2i7TQgzE";
const char* chat_id = "5533930074";

int pino_sensor = 34;
int led_verde = 25;
int led_amarelo = 26;
int led_vermelho = 27;
int pino_servo = 33;

float limite_molhado_mv = 1250;
float limite_seco_mv = 1750;

int angulo_fechado = 0;
int angulo_aberto = 90;

WiFiClientSecure cliente_wifi;
UniversalTelegramBot bot(bot_token, cliente_wifi);

Servo servo_irrigador;
bool irrigador_aberto = false;
String ultimo_estado = "";

float ler_tensao_media_mv() {
  long soma_mv = 0;
  int menor_mv = 100000;
  int maior_mv = 0;

  for (int i = 0; i < 32; i++) {
    int mv = analogReadMilliVolts(pino_sensor);
    soma_mv = soma_mv + mv;

    if (mv < menor_mv) {
      menor_mv = mv;
    }
    if (mv > maior_mv) {
      maior_mv = mv;
    }

    delay(5);
  }

  return (soma_mv - menor_mv - maior_mv) / 30.0;
}

void desligar_leds() {
  digitalWrite(led_verde, LOW);
  digitalWrite(led_amarelo, LOW);
  digitalWrite(led_vermelho, LOW);
}

void definir_irrigador(bool abrir) {
  if (abrir != irrigador_aberto) {
    irrigador_aberto = abrir;

    if (abrir) {
      servo_irrigador.write(angulo_aberto);
    } else {
      servo_irrigador.write(angulo_fechado);
    }
  }
}

void enviar_status(float tensao_mv, String estado) {
  if (ultimo_estado != estado) {
    ultimo_estado = estado;

    if (WiFi.status() == WL_CONNECTED) {
      String irrigador = "Fechado";
      if (irrigador_aberto) {
        irrigador = "Aberto";
      }

      String mensagem = "Mudanca de estado!\n";
      mensagem += "Solo: " + estado + "\n";
      mensagem += "Irrigador: " + irrigador + "\n";
      mensagem += "Tensao: " + String(tensao_mv, 1) + " mV";

      bot.sendMessage(chat_id, mensagem, "");
    }
  }
}

void setup() {
  analogReadResolution(12);
  analogSetPinAttenuation(pino_sensor, ADC_11db);

  pinMode(led_verde, OUTPUT);
  pinMode(led_amarelo, OUTPUT);
  pinMode(led_vermelho, OUTPUT);
  desligar_leds();

  servo_irrigador.attach(pino_servo);
  servo_irrigador.write(angulo_fechado);
  irrigador_aberto = false;

  cliente_wifi.setInsecure();

  WiFi.begin(ssid, password);

  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
  }

  bot.sendMessage(chat_id, "Sistema de irrigacao iniciado e conectado no Wi-Fi.\nIrrigador: Fechado", "");
}

void loop() {
  float tensao_mv = ler_tensao_media_mv();

  if (tensao_mv < 100) {
    desligar_leds();
    definir_irrigador(false);
    enviar_status(tensao_mv, "ERRO (sensor desconectado ou em curto)");
  }
  else if (tensao_mv <= limite_molhado_mv) {
    desligar_leds();
    digitalWrite(led_verde, HIGH);
    definir_irrigador(false);
    enviar_status(tensao_mv, "Umido");
  }
  else if (tensao_mv <= limite_seco_mv) {
    desligar_leds();
    digitalWrite(led_amarelo, HIGH);
    enviar_status(tensao_mv, "Intermediario");
  }
  else {
    desligar_leds();
    digitalWrite(led_vermelho, HIGH);
    definir_irrigador(true);
    enviar_status(tensao_mv, "Seco");
  }

  delay(1000);
}