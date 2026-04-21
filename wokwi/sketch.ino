/**
 * FarmTech Solutions - Fase 2: irrigacao inteligente (simulacao Wokwi / ESP32)
 *
 * Cultura de referencia: CAFE (continuidade com fase1/cap1).
 *
 * Substituicoes didaticas:
 * - Tres botoes verdes = niveis adequados de N, P, K (1 = adequado, botao pressionado com pull-up interno).
 * - Modulo fotoresistor (AO no ADC) = proxy de pH do solo (mapeamento linear ADC para faixa 4,0 a 8,0).
 * - DHT22 = proxy de umidade do solo (usa umidade relativa do ar no simulador).
 * - Modulo de rele azul = bomba de irrigacao (no Wokwi, IN ativo em LOW -> COM-NO; ver README).
 *
 * Ligacao NPK -> pH: se qualquer nutriente estiver inadequado, a faixa de pH aceitavel fica mais restrita
 * (exigencia mais rigida), simulando desequilibrio que exige correcao antes de irrigar com seguranca.
 */

// No ESP32 + Wokwi a Adafruit DHT costuma falhar na leitura; use DHTesp (ex. oficial Wokwi).
#include <DHTesp.h>

// Pinos (ESP32 DevKit no Wokwi) — devem coincidir com diagram.json / fios no simulador
static const int PIN_N = 13;
static const int PIN_P = 12;
static const int PIN_K = 14;
static const int PIN_LDR = 34;  // ADC1, somente entrada
// GPIO21 + pull-up 10k no DATA (diagram.json). DevKit V1 nao tem GND.3; D2 partilha LED onboard.
static const int PIN_DHT = 21;
static const int PIN_RELE = 2;

DHTesp dht;

/** Leitura DHT22 com retentativas; preenche ultima leitura/status da ultima tentativa (para log). */
static bool lerUmidadeETemperatura(float* umidade, float* temperatura, float* ultUmid, float* ultTemp,
                                   int* ultStatus) {
  for (int t = 0; t < 5; t++) {
    if (t > 0) {
      delay(300);
    }
    const TempAndHumidity r = dht.getTempAndHumidity();
    *ultUmid = r.humidity;
    *ultTemp = r.temperature;
    *ultStatus = (int)dht.getStatus();
    if (!isnan(r.humidity) && !isnan(r.temperature)) {
      *umidade = r.humidity;
      *temperatura = r.temperature;
      return true;
    }
  }
  return false;
}

/** Log de uma linha quando o DHT falha (Wokwi / depuracao). */
static void logDiagDhtFalha(unsigned long agoraMs, float ultUmid, float ultTemp, int ultStatus) {
  Serial.print(F("DIAG DHT falhou | "));
  Serial.print(dht.getStatusString());
  Serial.print(F(" code="));
  Serial.print(ultStatus);
  Serial.print(F(" | GPIO_DATA="));
  Serial.print(PIN_DHT);
  Serial.print(F(" | millis="));
  Serial.print(agoraMs);
  Serial.print(F(" | ult_leitura umid="));
  Serial.print(ultUmid, 2);
  Serial.print(F(" temp="));
  Serial.print(ultTemp, 2);
  Serial.print(F(" | NPK(raw)="));
  Serial.print(digitalRead(PIN_N));
  Serial.print(digitalRead(PIN_P));
  Serial.print(digitalRead(PIN_K));
  Serial.print(F(" (0=pressionado) | ADC34="));
  Serial.print(analogRead(PIN_LDR));
  Serial.print(F(" | releIN="));
  Serial.println(digitalRead(PIN_RELE));
  // DHTesp: 0=OK, 1=TIMEOUT (sem pulso do sensor), 2=CHECKSUM
  if (ultStatus == 1) {
    Serial.print(F(" -> TIMEOUT: ligue GPIO "));
    Serial.print(PIN_DHT);
    Serial.println(F(" ao SDA do DHT22 (diagram: esp:D21). DevKit so tem GND.1 e GND.2. Reimporte diagram.json sem editar fios."));
  } else if (ultStatus == 2) {
    Serial.println(F(" -> CHECKSUM: leitura instavel (fio DATA solto ou ruído); refaca a ligacao SDA."));
  }
}

// Limiares de umidade do solo (proxy DHT22), com histerese
static const float UMIDADE_LIGA = 45.0f;
static const float UMIDADE_DESLIGA = 55.0f;

// Amostragem
static const unsigned long INTERVALO_MS = 2500;
static unsigned long ultimoCiclo = 0;

// Media movel do ADC do LDR
static const int LDR_AMOSTRAS = 16;
static bool bombaLigada = false;

static float lerPhSimulado() {
  long acc = 0;
  for (int i = 0; i < LDR_AMOSTRAS; i++) {
    acc += analogRead(PIN_LDR);
    delay(2);
  }
  float adc = acc / (float)LDR_AMOSTRAS;
  // ESP32 ADC ~ 0-4095; mapeia para pH didatico 4.0 - 8.0
  float ph = 4.0f + (adc / 4095.0f) * 4.0f;
  return ph;
}

static bool nutrienteAdequado(int pino) {
  // INPUT_PULLUP: pressionado = LOW = adequado para esta simulacao
  return digitalRead(pino) == LOW;
}

/**
 * Regra documentada (README):
 * - Se N, P e K adequados: pH aceitavel entre 5.0 e 7.0 (janela ampla).
 * - Se algum inadequado: pH aceitavel apenas entre 5.5 e 6.5 (janela restrita, cafe).
 * Bomba: liga com umidade baixa (< UMIDADE_LIGA) e pH ok; desliga com umidade alta (> UMIDADE_DESLIGA)
 * ou se pH sair da faixa. Anti-oscilacao por histerese na umidade.
 */
static bool phDentroDaFaixa(float ph, bool nOk, bool pOk, bool kOk) {
  bool todos = nOk && pOk && kOk;
  const float phMin = todos ? 5.0f : 5.5f;
  const float phMax = todos ? 7.0f : 6.5f;
  return ph >= phMin && ph <= phMax;
}

static bool decidirBomba(float umidade, float ph, bool nOk, bool pOk, bool kOk, bool estadoAtual) {
  const bool phOk = phDentroDaFaixa(ph, nOk, pOk, kOk);

  if (!phOk) {
    return false;
  }

  const bool seca = umidade < UMIDADE_LIGA;
  const bool umida = umidade > UMIDADE_DESLIGA;

  if (estadoAtual) {
    if (umida) {
      return false;
    }
    return true;
  }

  if (seca) {
    return true;
  }
  return false;
}

static void aplicarRele(bool ligado) {
  // Wokwi relay-module (npn padrao): IN LOW conecta COM a NO (carga em NO "liga").
  digitalWrite(PIN_RELE, ligado ? LOW : HIGH);
}

void setup() {
  Serial.begin(115200);
  delay(500);

  pinMode(PIN_N, INPUT_PULLUP);
  pinMode(PIN_P, INPUT_PULLUP);
  pinMode(PIN_K, INPUT_PULLUP);
  pinMode(PIN_RELE, OUTPUT);
  aplicarRele(false);

  dht.setup(PIN_DHT, DHTesp::DHT22);
  // DHT22: intervalo minimo entre leituras (~2 s); sem isto a 1a leitura costuma falhar.
  {
    const int ms = dht.getMinimumSamplingPeriod();
    delay(ms > 0 ? (unsigned)ms : 2200U);
  }

  Serial.println(F("FarmTech Fase2 - cafe | CSV: umidade,ph_sim,N,P,K,bomba"));
  Serial.print(F("DIAG pinos firmware | DHT="));
  Serial.print(PIN_DHT);
  Serial.print(F(" N="));
  Serial.print(PIN_N);
  Serial.print(F(" P="));
  Serial.print(PIN_P);
  Serial.print(F(" K="));
  Serial.print(PIN_K);
  Serial.print(F(" Rele="));
  Serial.print(PIN_RELE);
  Serial.print(F(" LDR_ADC="));
  Serial.println(PIN_LDR);
  Serial.print(F("DIAG boot | lib=DHTesp | GPIO DHT="));
  Serial.print(PIN_DHT);
  Serial.print(F(" | minSample_ms="));
  Serial.print(dht.getMinimumSamplingPeriod());
  TempAndHumidity teste = dht.getTempAndHumidity();
  Serial.print(F(" | 1a_leitura umid="));
  Serial.print(teste.humidity, 2);
  Serial.print(F(" temp="));
  Serial.print(teste.temperature, 2);
  Serial.print(F(" | status="));
  Serial.print((int)dht.getStatus());
  Serial.print(F(" "));
  Serial.println(dht.getStatusString());
  if (isnan(teste.humidity) || isnan(teste.temperature) || (int)dht.getStatus() != 0) {
    Serial.print(F("DIAG aviso boot: DHT sem dados validos. Confirme no esquema: esp:"));
    Serial.print(PIN_DHT);
    Serial.println(F(" -> dht1:SDA (esp:D21 + pull-up 10k 3V3-SDA)."));
  }
}

void loop() {
  const unsigned long agora = millis();
  if (agora - ultimoCiclo < INTERVALO_MS) {
    delay(10);
    return;
  }
  ultimoCiclo = agora;

  const bool nOk = nutrienteAdequado(PIN_N);
  const bool pOk = nutrienteAdequado(PIN_P);
  const bool kOk = nutrienteAdequado(PIN_K);

  const float phSim = lerPhSimulado();
  float umidade = NAN;
  float tempAr = NAN;
  float ultU = NAN;
  float ultT = NAN;
  int ultSt = -1;
  if (!lerUmidadeETemperatura(&umidade, &tempAr, &ultU, &ultT, &ultSt)) {
    Serial.println(F("Erro leitura DHT22; repetindo ciclo."));
    logDiagDhtFalha(agora, ultU, ultT, ultSt);
    return;
  }

  bombaLigada = decidirBomba(umidade, phSim, nOk, pOk, kOk, bombaLigada);
  aplicarRele(bombaLigada);

  const int n = nOk ? 1 : 0;
  const int p = pOk ? 1 : 0;
  const int k = kOk ? 1 : 0;
  const int bomba = bombaLigada ? 1 : 0;

  Serial.print(F("Umidade(proxy)="));
  Serial.print(umidade, 1);
  Serial.print(F("% | pH(sim)="));
  Serial.print(phSim, 2);
  Serial.print(F(" | NPK="));
  Serial.print(n);
  Serial.print(p);
  Serial.print(k);
  Serial.print(F(" | Bomba="));
  Serial.println(bomba);

  // Linha CSV para copiar/colar no data/telemetria.csv (Ir além R)
  Serial.print(F("CSV;"));
  Serial.print(umidade, 2);
  Serial.print(F(","));
  Serial.print(phSim, 3);
  Serial.print(F(","));
  Serial.print(n);
  Serial.print(F(","));
  Serial.print(p);
  Serial.print(F(","));
  Serial.print(k);
  Serial.print(F(","));
  Serial.println(bomba);
}
