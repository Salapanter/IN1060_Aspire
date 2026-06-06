/*
  ======================================================================
  Aspire - Leader (kontrollenhet)
  ----------------------------------------------------------------------
  IN1060 - eksamensprosjekt

  HVA GJOER DENNE ENHETEN?
  Leader-enheten er "fjernkontrollen" i systemet. Den har en knapp og
  tre LED-lys. Naar brukeren trykker paa knappen, ber leaderen
  follower-enheten (planten/sensoren) om aa maale jordfuktigheten. Followeren
  sender tilbake en status (1, 2 eller 3), og leaderen lyser opp
  riktig LED i 5 sekunder.

  Mellom hvert knappetrykk legger leaderen seg i en stroemsparende
  "idle sleep"-tilstand for aa spare batteri. Den vaakner igjen naar
  knappen trykkes.

  KOMMUNIKASJON
  Leader og follower snakker sammen over I2C-bussen (bibliotekene Wire.h).
  Leaderen er "leader" paa bussen og styrer naar det skal kommuniseres.

  KOBLINGER (leader)
    D2  -> knapp (med intern pull-up, knappen kobles til GND)
    D8  -> roed LED   (kritisk / toerr jord)
    D9  -> gul LED    (normal / fuktig jord)
    D10 -> groenn LED (god / vaat jord)
    A4/A5 -> I2C (SDA/SCL) til followeren
  ======================================================================
*/

#include <Wire.h>          // Bibliotek for I2C-kommunikasjon mellom enhetene
#include <avr/sleep.h>     // Bibliotek for stroemsparing (sleep-modus)

// Adressen til follower-enheten paa I2C-bussen. Leader og follower maa
// bruke samme adresse for aa finne hverandre.
#define FOLLOWER_ADDRESS 0x08

const byte buttonPin = 2;      // Knapp paa D2. D2 er INT0 = en pinne som kan vekke Arduinoen via interrupt

// Pinner for de tre statuslysene
const byte criticalLed = 8;    // Roed LED   - kritisk status
const byte normalLed   = 9;    // Gul LED    - normal status
const byte goodLed     = 10;   // Groenn LED - god status

// "volatile" forteller kompilatoren at variabelen kan endres naar som
// helst (her: inne i en interrupt). Da unngaar vi at verdien caches feil.
volatile bool buttonPressed = false;

// Navn paa de tre statusene slik at koden blir lettere aa lese enn
// rene tall. CRITICAL=1, NORMAL=2, GOOD=3 (samme tall som follower sender).
enum Status
{
  CRITICAL = 1,
  NORMAL   = 2,
  GOOD     = 3
};

unsigned long ledStartTime = 0;   // Tidspunkt (millis) for naar LED-en ble slaatt paa
bool ledActive = false;           // Er en LED akkurat naa paa?

//--------------------------------------------------

// ISR = Interrupt Service Routine. Dette er den lille funksjonen som
// kjoeres automatisk naar knappen trykkes. Vi gjoer minst mulig her:
// bare setter et flagg, saa haandterer loop() resten.
void wakeISR()
{
  buttonPressed = true;
}

//--------------------------------------------------

// Slaar av alle tre LED-ene.
void turnOffLeds()
{
  digitalWrite(criticalLed, LOW);
  digitalWrite(normalLed, LOW);
  digitalWrite(goodLed, LOW);
}

//--------------------------------------------------

// Slaar paa LED-en som hoerer til den mottatte statusen, og starter
// nedtellingen paa 5 sekunder (se loop()).
void showStatus(byte status)
{
  turnOffLeds();   // Sjekk at alle er av foerst, saa bare ett lys er paa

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

  ledStartTime = millis();   // Husk naar lyset ble slaatt paa
  ledActive = true;          // Marker at et lys naa er aktivt
}

//--------------------------------------------------

// Ber follower om aa maale, og leser status-svaret tilbake.
// Returnerer 0 hvis vi ikke fikk noe svar.
byte requestStatusFromFollower()
{
  // Steg 1: send kommandoen 'R' (Read/Request) til follower
  Wire.beginTransmission(FOLLOWER_ADDRESS);
  Wire.write('R');
  Wire.endTransmission();

  // Steg 2: vent litt mens followeren rekker aa gjoere maalingen.
  // Followeren tar 5 maalinger med 100 ms pause = ca 500 ms, saa vi
  // venter 600 ms for aa vaere paa den sikre siden.
  delay(600);

  // Steg 3: be om 1 byte (statusverdien) fra followeren
  Wire.requestFrom(FOLLOWER_ADDRESS, 1);

  if (Wire.available())
  {
    return Wire.read();   // Les og returner statusen (1, 2 eller 3)
  }

  return 0;   // Ingen svar mottatt
}

//--------------------------------------------------

// Legger Arduinoen i lett dvale (IDLE). Prosessoren stopper og sparer
// stroem, men vaakner igjen ved neste interrupt (knappetrykk).
void enterIdleSleep()
{
  set_sleep_mode(SLEEP_MODE_IDLE);   // Velg dvale-type
  sleep_enable();                    // Laas opp muligheten til aa sove
  sleep_mode();                      // Sov naa (kjoeringen stopper her til interrupt)
  sleep_disable();                   // Etter oppvaakning: laas dvale igjen
}

//--------------------------------------------------

// setup() kjoeres EN gang naar Arduinoen starter. Her settes alt opp.
void setup()
{
  Wire.begin();   // Start I2C som leader

  // Knappen bruker intern pull-up: pinnen er HIGH i ro og blir LOW
  // naar knappen trykkes (knappen kobles mellom pinne og GND).
  pinMode(buttonPin, INPUT_PULLUP);

  // De tre LED-pinnene settes som utganger
  pinMode(criticalLed, OUTPUT);
  pinMode(normalLed, OUTPUT);
  pinMode(goodLed, OUTPUT);

  turnOffLeds();   // Start med alle lys av

  // Koble knappen til interrupt. FALLING = reager i det signalet gaar
  // fra HIGH til LOW, altsaa i selve trykk-oeyeblikket. Da kjoeres wakeISR.
  attachInterrupt(
    digitalPinToInterrupt(buttonPin),
    wakeISR,
    FALLING);
}

//--------------------------------------------------

// loop() kjoeres om og om igjen saa lenge Arduinoen er paa.
void loop()
{
  // 1) Ble knappen trykket? (flagget settes i wakeISR)
  if (buttonPressed)
  {
    buttonPressed = false;   // Nullstill flagget saa vi bare reagerer en gang

    byte status = requestStatusFromFollower();   // Hent status fra followeren

    if (status != 0)         // 0 betyr "ingen svar" -> da gjoer vi ingenting
    {
      showStatus(status);    // Vis riktig LED
    }
  }

  // 2) Har LED-en lyst i 5 sekunder (5000 ms)? Da slaar vi den av.
  if (ledActive && millis() - ledStartTime >= 5000)
  {
    turnOffLeds();
    ledActive = false;
  }

  // 3) Hvis ingen LED er paa, har vi ingenting aa gjoere -> spar stroem.
  if (!ledActive)
  {
    enterIdleSleep();
  }
}
