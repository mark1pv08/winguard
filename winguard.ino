/*
 * WinGuard - Automação de janela (versão inicial)
 * Placa: Arduino Uno
 * Sensores: FC-37 (chuva), DHT11 (temperatura/umidade), LDR (luz)
 * Atuador: Servomotor SG90 (posição da janela)
 *
 * Bibliotecas necessárias (Gerenciador de Bibliotecas da Arduino IDE):
 *   - "DHT sensor library" (Adafruit)
 *   - "Adafruit Unified Sensor" (dependência da anterior)
 *   - Servo (já inclusa na IDE)
 */

#include <Arduino.h>
#include <Servo.h>
#include <DHT.h>

// ===================== PINAGEM =====================
const uint8_t PIN_CHUVA_AO = A0;  // FC-37 saída analógica (AO)
const uint8_t PIN_LDR      = A1;  // LDR em divisor de tensão
const uint8_t PIN_DHT      = 2;   // DHT11 (pino de dados)
const uint8_t PIN_SERVO    = 9;   // SG90 (sinal PWM)

// ===================== PARÂMETROS AJUSTÁVEIS =====================
// Servo: ângulos da janela
const uint8_t ANGULO_FECHADA = 0;
const uint8_t ANGULO_ABERTA  = 90;

// FC-37: quanto MENOR a leitura, mais molhado (0 a 1023)
const int LIMIAR_CHUVA = 600;
const uint8_t LEITURAS_CONFIRMA_CHUVA = 2;  // leituras seguidas para confirmar

// LDR (divisor com LDR no 5V e resistor de 10k no GND): quanto MAIOR, mais claro
const int LIMIAR_ESCURO = 250;  // abaixo disso: noite/escuro

// Temperatura (°C) com histerese para não ficar abrindo/fechando toda hora
const float TEMP_ABRIR  = 28.0;
const float TEMP_FECHAR = 24.0;

// Umidade (%) acima disso, com ambiente abafado, favorece abrir
const float UMIDADE_ALTA = 75.0;

// Tempo entre ciclos de leitura (DHT11 exige no mínimo ~1 s)
const unsigned long INTERVALO_LEITURA_MS = 2000;

// Velocidade do movimento do servo (ms por grau)
const uint8_t PASSO_SERVO_MS = 15;

// ===================== OBJETOS E ESTADO =====================
DHT dht(PIN_DHT, DHT11);
Servo servoJanela;

enum EstadoJanela { FECHADA, ABERTA };
EstadoJanela estado = FECHADA;
uint8_t anguloAtual = ANGULO_FECHADA;
uint8_t contagemChuva = 0;
unsigned long ultimaLeitura = 0;

// ===================== SERVO =====================
void moverServo(uint8_t destino) {
  servoJanela.attach(PIN_SERVO);
  while (anguloAtual != destino) {
    anguloAtual += (destino > anguloAtual) ? 1 : -1;
    servoJanela.write(anguloAtual);
    delay(PASSO_SERVO_MS);
  }
  delay(300);
  servoJanela.detach();  // evita tremor e economiza energia
}

void abrirJanela() {
  if (estado == ABERTA) return;
  Serial.println(F(">> Abrindo janela"));
  moverServo(ANGULO_ABERTA);
  estado = ABERTA;
}

void fecharJanela() {
  if (estado == FECHADA) return;
  Serial.println(F(">> Fechando janela"));
  moverServo(ANGULO_FECHADA);
  estado = FECHADA;
}

// ===================== SENSORES =====================
bool detectouChuva() {
  int leitura = analogRead(PIN_CHUVA_AO);
  if (leitura < LIMIAR_CHUVA) {
    if (contagemChuva < 255) contagemChuva++;
  } else {
    contagemChuva = 0;
  }
  return contagemChuva >= LEITURAS_CONFIRMA_CHUVA;
}

// ===================== SETUP / LOOP =====================
void setup() {
  Serial.begin(9600);
  dht.begin();

  // Posição inicial conhecida: janela fechada
  servoJanela.attach(PIN_SERVO);
  servoJanela.write(ANGULO_FECHADA);
  delay(500);
  servoJanela.detach();

  Serial.println(F("WinGuard iniciado"));
}

void loop() {
  if (millis() - ultimaLeitura < INTERVALO_LEITURA_MS) return;
  ultimaLeitura = millis();

  int chuvaBruto = analogRead(PIN_CHUVA_AO);
  int luz = analogRead(PIN_LDR);
  float temp = dht.readTemperature();
  float umid = dht.readHumidity();

  bool chuva = detectouChuva();
  bool dhtOk = !(isnan(temp) || isnan(umid));

  Serial.print(F("Chuva(raw): ")); Serial.print(chuvaBruto);
  Serial.print(F(" | Luz: "));     Serial.print(luz);
  if (dhtOk) {
    Serial.print(F(" | Temp: "));  Serial.print(temp);
    Serial.print(F(" C | Umid: ")); Serial.print(umid);
    Serial.print(F(" %"));
  } else {
    Serial.print(F(" | DHT11: erro de leitura"));
  }
  Serial.println();

  // 1) Prioridade máxima: chuva -> fecha
  if (chuva) {
    fecharJanela();
    return;
  }

  // 2) Sem leitura confiável do DHT11: mantém o estado atual
  if (!dhtOk) return;

  // 3) Escuro (noite) -> mantém fechada por segurança
  bool escuro = (luz < LIMIAR_ESCURO);
  if (escuro) {
    fecharJanela();
    return;
  }

  // 4) Ventilação com histerese
  if (temp >= TEMP_ABRIR || (temp > TEMP_FECHAR && umid >= UMIDADE_ALTA)) {
    abrirJanela();
  } else if (temp <= TEMP_FECHAR) {
    fecharJanela();
  }
}
