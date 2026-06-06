/*
  ======================================================================
  Aspire - Follower (sensor- og planteenhet)
  ----------------------------------------------------------------------
  IN1060 - eksamensprosjekt

  HVA GJOER DENNE ENHETEN?
  Follower-enheten staar ved planten. Den har en jordfuktighetssensor,
  en knapp og tre LED-lys. Den kan maale paa to maater:
    1) Lokalt: brukeren trykker paa knappen paa selve enheten.
    2) Eksternt: leader-enheten ber om en maaling over I2C.

  I begge tilfeller leser followeren sensoren, regner ut en status
  (toerr / fuktig / vaat) og lyser opp riktig LED i 5 sekunder.
  Den siste statusen lagres slik at leader kan hente den.

  Mellom maalingene legger enheten seg i stroemsparende dvale og
  vaakner ved knappetrykk.

  KOMMUNIKASJON
  Followeren har I2C-adresse 0x08. Den lytter etter to ting fra leaderen:
    - onReceive: leader sender kommandoen 'R' = "gjoer en maaling"
    - onRequest: leader ber om aa faa lese siste status (1 byte)

  STATUSGRENSER (raaverdi fra analogRead, 0-1023)
    > 430        -> CRITICAL (toerr)
    230 til 430  -> NORMAL   (fuktig)
    < 230        -> GOOD     (vaat)
  Hoeyere raaverdi = toerrere jord

  KOBLINGER (follower)
    D2  -> knapp (intern pull-up, kobles til GND)
    A0  -> jordfuktighetssensor
    D8  -> roed LED   (kritisk / toerr)
    D9  -> gul LED    (normal / fuktig)
    D10 -> groenn LED (god / vaat)
    A4/A5 -> I2C (SDA/SCL) til leaderen
  ======================================================================
*/

#include <Wire.h>          // Bibliotek for I2C-kommunikasjon
#include <avr/sleep.h>     // Bibliotek for stroemsparing (sleep-modus)

// Followerens egen adresse paa I2C-bussen. Maa vaere lik adressen
// leaderen bruker (FOLLOWER_ADDRESS i leader-koden).
#define I2C_ADDRESS 0x08

const byte buttonPin = 2;      // Knapp paa D2. D2 = INT0, kan vekke enheten via interrupt

const byte criticalLed = 8;    // Roed   - toerr
const byte normalLed   = 9;    // Gul    - fuktig
const byte goodLed     = 10;   // Groenn - vaat

const byte sensorPin = A0;     // Jordfuktighetssensor paa analog pinne A0

// "volatile" fordi disse flaggene endres inne i interrupt-rutiner.
volatile bool localButtonPressed = false;   // Settes naar den fysiske knappen trykkes
volatile bool measureRequested   = false;   // Settes naar leaderen ber om maaling via I2C

byte lastStatus = 0;   // Siste maalte status, slik at leaderen kan hente den

// Lesbare navn paa statusene (samme tall som leaderen forventer).
enum Status
{
  CRITICAL = 1,   // Toerr
  NORMAL   = 2,   // Fuktig
  GOOD     = 3    // Vaat
};

unsigned long ledStartTime = 0;   // Naar (millis) LED-en ble slaatt paa
bool ledActive = false;           // Er en LED paa naa?

//--------------------------------------------------

// ISR for den fysiske knappen. Holder seg kort: setter bare et flagg.
void wakeISR()
{
  localButtonPressed = true;
}

//--------------------------------------------------

// Leser sensoren 5 ganger og returnerer gjennomsnittet (raaverdien).
// Flere maalinger gir et roligere/stabilere resultat enn en enkelt.
int lesRaaverdi()
{
  const int ANTALL_MALINGER = 5;
  const int PAUSE_MS        = 100;   // Liten pause mellom hver maaling

  long sum = 0;
  for (int i = 0; i < ANTALL_MALINGER; i++)
  {
    sum += analogRead(sensorPin);    // Les sensoren (0-1023) og legg til summen
    delay(PAUSE_MS);
  }
  int snitt = sum / ANTALL_MALINGER; // Gjennomsnittet av de 5 maalingene

  Serial.println(snitt);             // Skriv verdien til Serial Monitor (nyttig for testing)

  return snitt;
}

//--------------------------------------------------

// Gjoer om raaverdien til en status (toerr / fuktig / vaat).
byte evaluateSensor()
{
  int raaverdi = lesRaaverdi();

  if (raaverdi > 430)
    return CRITICAL;   // Toerr  (> 430)

  if (raaverdi >= 230)
    return NORMAL;     // Greit  (230 - 430)

  return GOOD;         // Vaat   (< 230)
}

//--------------------------------------------------

// Slaar av alle tre LED-ene.
void turnOffLeds()
{
  digitalWrite(criticalLed, LOW);
  digitalWrite(normalLed,   LOW);
  digitalWrite(goodLed,     LOW);
}

//--------------------------------------------------

// Slaar paa LED-en som hoerer til statusen og starter 5-sekunders timeren.
void showStatus(byte status)
{
  turnOffLeds();   // Slaa av alt foerst saa bare ett lys er paa

  switch (status)
  {
    case CRITICAL:
      digitalWrite(criticalLed, HIGH);
      break;

    case NORMAL:
      digitalWrite(normalLed, HIGH);
      break;

    case GOOD:
      digitalWrite(goodLed, HIGH);
      break;
  }

  ledStartTime = millis();
  ledActive = true;
}

//--------------------------------------------------

// Utfoerer en hel maaling: les sensor -> finn status -> lagre -> vis lys.
void performMeasurement()
{
  lastStatus = evaluateSensor();   // Lagre status saa leaderen kan hente den
  showStatus(lastStatus);          // Vis riktig LED lokalt
}

//--------------------------------------------------

// Kjoeres automatisk naar leaderen SENDER data til oss over I2C.
// VIKTIG: vi gjoer minst mulig inne i en interrupt. Derfor leser vi
// ikke sensoren her (det tar tid). Vi bare setter et flagg, saa tar
// loop() selve maalingen etterpaa.
void receiveEvent(int bytesReceived)
{
  if (bytesReceived > 0)
  {
    char cmd = Wire.read();   // Les kommandobyten leaderen sendte

    if (cmd == 'R')           // 'R' = Read = "gjoer en maaling"
    {
      measureRequested = true;
    }
  }
}

//--------------------------------------------------

// Kjoeres automatisk naar leaderen BER OM data fra oss over I2C.
// Vi sender den siste statusen (1 byte) tilbake.
void requestEvent()
{
  Wire.write(lastStatus);
}

//--------------------------------------------------

// Legger enheten i lett dvale (IDLE) for aa spare stroem.
// Vaakner igjen ved neste interrupt (knapp eller I2C).
void enterIdleSleep()
{
  set_sleep_mode(SLEEP_MODE_IDLE);
  sleep_enable();
  sleep_mode();
  sleep_disable();
}

//--------------------------------------------------

// setup() kjoeres EN gang ved oppstart.
void setup()
{
  Serial.begin(9600);                 // Start Serial saa vi kan se sensorverdier under testing
  pinMode(buttonPin, INPUT_PULLUP);   // Knapp med intern pull-up (LOW naar trykket)

  // LED-pinnene settes som utganger
  pinMode(criticalLed, OUTPUT);
  pinMode(normalLed,   OUTPUT);
  pinMode(goodLed,     OUTPUT);

  turnOffLeds();   // Start med alle lys av

  // Knappen kobles til interrupt. FALLING = i selve trykk-oeyeblikket.
  attachInterrupt(
    digitalPinToInterrupt(buttonPin),
    wakeISR,
    FALLING);

  // Start I2C som follower med vaar adresse, og registrer hva som skal
  // skje naar leaderen henholdsvis sender til oss og ber om data.
  Wire.begin(I2C_ADDRESS);
  Wire.onReceive(receiveEvent);   // leaderen sender 'R'
  Wire.onRequest(requestEvent);   // leaderen ber om status
}

//--------------------------------------------------

// loop() kjoeres om og om igjen.
void loop()
{
  // 1) Ble den fysiske knappen trykket? Da maaler vi.
  if (localButtonPressed)
  {
    localButtonPressed = false;
    performMeasurement();
  }

  // 2) Ba leaderen om en maaling via I2C? Da maaler vi.
  //    (Selve maalingen gjoeres her, ikke i interruptet.)
  if (measureRequested)
  {
    measureRequested = false;
    performMeasurement();
  }

  // 3) Har LED-en lyst i 5 sekunder? Da slaar vi den av.
  if (ledActive && millis() - ledStartTime >= 5000)
  {
    turnOffLeds();
    ledActive = false;
  }

  // 4) Ingen LED paa = ingenting aa gjoere -> spar stroem.
  if (!ledActive)
  {
    enterIdleSleep();
  }
}
