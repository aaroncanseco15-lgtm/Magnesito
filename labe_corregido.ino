// ============================================================
//  🐭 MICROMOUSE — Torneo ITP 2025
//  ESP32 + L298N + TCRT5000 x4 + N20 con encoder
//  VERSIÓN CORREGIDA
// ============================================================
//
//  PINOUT FINAL:
//  ─────────────────────────────────────────────────────────
//  MOTORES (L298N)
//    GPIO25 → IN1   Motor A dirección
//    GPIO26 → IN2   Motor A dirección
//    GPIO27 → IN3   Motor B dirección
//    GPIO14 → IN4   Motor B dirección
//    GPIO18 → ENA   Motor A PWM velocidad
//    GPIO19 → ENB   Motor B PWM velocidad
//
//  SENSORES TCRT5000
//    GPIO34 → S1 Frontal Izq  D0 (digital)
//    GPIO36 → S1 Frontal Izq  A0 (analógico)
//    GPIO35 → S2 Frontal Der  D0 (digital)
//    GPIO39 → S2 Frontal Der  A0 (analógico)
//    GPIO32 → S3 Lateral Izq  D0 (digital)
//    GPIO33 → S4 Lateral Der  D0 (digital)
// ============================================================

// ── Pines Motores ──────────────────────────────────────────
#define IN1  25
#define IN2  26
#define IN3  27
#define IN4  14
#define ENA  18   // PWM Motor A
#define ENB  19   // PWM Motor B

// ── Pines Sensores ─────────────────────────────────────────
#define S1_DIG  34   // Frontal Izq digital
#define S1_ANA  36   // Frontal Izq analógico
#define S2_DIG  35   // Frontal Der digital
#define S2_ANA  39   // Frontal Der analógico
#define S3_DIG  32   // Lateral Izq digital
#define S4_DIG  33   // Lateral Der digital

// ── Canales PWM (LEDC ESP32) ───────────────────────────────
#define PWM_FREQ   1000   // Hz
#define PWM_RES    8      // bits → 0-255

// ── Velocidades ────────────────────────────────────────────
#define VEL_NORMAL     160  // 0-255
#define VEL_GIRO       130
#define VEL_CORRECCION  20  // ajuste lateral suave

// ── Umbrales analógicos ────────────────────────────────────
// ESP32 ADC: 0–4095 (12 bits)
// Valor más alto = más cerca de la pared
#define UMBRAL_FRONTAL_ANA   2800  // pared frontal detectada
#define UMBRAL_CENTRO_DIFER   150  // diferencia S1-S2 para corrección

// ── Tiempo de giro 90° ─────────────────────────────────────
#define TIEMPO_GIRO_MS  350  // ms aproximado para girar 90°


// ============================================================
//  SETUP
// ============================================================
void setup() {
  Serial.begin(115200);
  Serial.println("Micromouse iniciando...");

  // Pines de dirección motor
  pinMode(IN1, OUTPUT);
  pinMode(IN2, OUTPUT);
  pinMode(IN3, OUTPUT);
  pinMode(IN4, OUTPUT);

  // CORRECCIÓN 1: API nueva LEDC (Core 3.x)
  // ledcAttach(pin, frecuencia, resolución) — sin canales separados
  ledcAttach(ENA, PWM_FREQ, PWM_RES);
  ledcAttach(ENB, PWM_FREQ, PWM_RES);

  // Pines sensores digitales
  // CORRECCIÓN 2: GPIO34,35,36,39 son input-only, no necesitan pinMode
  // pero se deja para claridad, no causa error
  pinMode(S3_DIG, INPUT);
  pinMode(S4_DIG, INPUT);

  detener();
  delay(2000);  // pausa antes de arrancar
  Serial.println("Arrancando!");
}


// ============================================================
//  LOOP PRINCIPAL
// ============================================================
void loop() {
  // Leer sensores
  bool paredFrente = hayParedFrente();
  bool paredIzq    = !digitalRead(S3_DIG);  // LOW = pared detectada
  bool paredDer    = !digitalRead(S4_DIG);

  // CORRECCIÓN 3: Limitar valores analógicos a rango válido ESP32 (0-4095)
  int anaIzq = constrain(analogRead(S1_ANA), 0, 4095);
  int anaDer = constrain(analogRead(S2_ANA), 0, 4095);

  // Debug Serial
  Serial.printf("F:%d  I:%d  D:%d  | anaIzq:%d  anaDer:%d\n",
                paredFrente, paredIzq, paredDer, anaIzq, anaDer);

  // ── Lógica de navegación (Left-Hand Rule) ─────────────────
  if (!paredFrente) {
    // Camino libre al frente → avanzar con corrección lateral
    int correccion = calcularCorreccion(anaIzq, anaDer, paredIzq, paredDer);
    avanzarConCorreccion(correccion);

  } else if (!paredIzq) {
    // Pared al frente, izquierda libre → girar izquierda
    detener();
    delay(50);
    girarIzquierda();

  } else if (!paredDer) {
    // Pared al frente e izquierda, derecha libre → girar derecha
    detener();
    delay(50);
    girarDerecha();

  } else {
    // Callejón sin salida → giro 180°
    detener();
    delay(50);
    girar180();
  }
}


// ============================================================
//  DETECCIÓN DE PARED FRONTAL
// ============================================================
bool hayParedFrente() {
  bool d1 = !digitalRead(S1_DIG);
  bool d2 = !digitalRead(S2_DIG);

  // CORRECCIÓN 4: Limitar lectura analógica a rango válido
  int a1 = constrain(analogRead(S1_ANA), 0, 4095);
  int a2 = constrain(analogRead(S2_ANA), 0, 4095);

  // Pared detectada si ambos digitales activos O ambos analógicos superan umbral
  return (d1 && d2) || (a1 > UMBRAL_FRONTAL_ANA && a2 > UMBRAL_FRONTAL_ANA);
}


// ============================================================
//  CORRECCIÓN LATERAL
// ============================================================
int calcularCorreccion(int anaIzq, int anaDer, bool paredIzq, bool paredDer) {
  if (paredIzq && paredDer) {
    int dif = anaIzq - anaDer;
    if (abs(dif) > UMBRAL_CENTRO_DIFER) {
      return (dif > 0) ? VEL_CORRECCION : -VEL_CORRECCION;
    }
    return 0;
  }

  if (paredIzq && !paredDer) return -VEL_CORRECCION;
  if (!paredIzq && paredDer) return  VEL_CORRECCION;

  return 0;
}


// ============================================================
//  CONTROL DE MOTORES
// ============================================================

void avanzarConCorreccion(int correccion) {
  int velA = constrain(VEL_NORMAL - correccion, 0, 255);
  int velB = constrain(VEL_NORMAL + correccion, 0, 255);

  digitalWrite(IN1, HIGH);
  digitalWrite(IN2, LOW);
  ledcWrite(ENA, velA);   // CORRECCIÓN 5: usar pin directo, no canal

  digitalWrite(IN3, HIGH);
  digitalWrite(IN4, LOW);
  ledcWrite(ENB, velB);
}

void avanzar() {
  avanzarConCorreccion(0);
}

void retroceder() {
  digitalWrite(IN1, LOW);
  digitalWrite(IN2, HIGH);
  ledcWrite(ENA, VEL_NORMAL);

  digitalWrite(IN3, LOW);
  digitalWrite(IN4, HIGH);
  ledcWrite(ENB, VEL_NORMAL);
}

void girarIzquierda() {
  digitalWrite(IN1, LOW);
  digitalWrite(IN2, HIGH);
  ledcWrite(ENA, VEL_GIRO);

  digitalWrite(IN3, HIGH);
  digitalWrite(IN4, LOW);
  ledcWrite(ENB, VEL_GIRO);

  delay(TIEMPO_GIRO_MS);
  detener();
}

void girarDerecha() {
  digitalWrite(IN1, HIGH);
  digitalWrite(IN2, LOW);
  ledcWrite(ENA, VEL_GIRO);

  digitalWrite(IN3, LOW);
  digitalWrite(IN4, HIGH);
  ledcWrite(ENB, VEL_GIRO);

  delay(TIEMPO_GIRO_MS);
  detener();
}

void girar180() {
  girarDerecha();
  delay(50);
  girarDerecha();
}

void detener() {
  digitalWrite(IN1, LOW);
  digitalWrite(IN2, LOW);
  digitalWrite(IN3, LOW);
  digitalWrite(IN4, LOW);
  ledcWrite(ENA, 0);   // CORRECCIÓN 5: usar pin directo
  ledcWrite(ENB, 0);
}
