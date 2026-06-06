# Aspire

Eksamensprosjekt i IN1060 – *Informatikk: design, bruk og interaksjon* (UiO).

Aspire er et lite system av to Arduino-enheter som hjelper deg å holde øye med jordfuktigheten til en plante. Du trykker på en knapp, og systemet lyser grønt, gult eller rødt etter hvor tørr jorda er.

## Hvordan det virker

Systemet består av to enheter som snakker sammen over I2C-bussen:

- **Follower** står ved planten. Den har jordfuktighetssensoren. Når den får beskjed, måler den jorda, regner ut en status og lyser opp riktig LED.
- **Leader** er en fjernkontroll med en knapp. Når du trykker, ber den followeren om en måling og viser svaret på sine egne LED-lys.

Begge enhetene legger seg i strømsparende dvale mellom målingene, og våkner ved knappetrykk.

### Statusene

| Status | Farge | Betydning | Råverdi fra sensor |
|--------|-------|-----------|--------------------|
| Kritisk | Rød | Tørr jord – planten trenger vann | over 430 |
| Normal | Gul | Fuktig jord – greit | 230–430 |
| God | Grønn | Våt jord | under 230 |

Høyere råverdi betyr tørrere jord.

## Filer

Begge sketsjene ligger i mappen `IN1060_aspire`:

- `leader_final.ino` – koden for leader-enheten (knapp + LED).
- `follower_final.ino` – koden for follower-enheten (sensor + knapp + LED).


## Koblinger

Begge enhetene bruker samme oppsett for knapp og LED:

| Pinne | Kobles til |
|-------|------------|
| D2 | Knapp (intern pull-up, andre ben til GND) |
| D8 | Rød LED |
| D9 | Gul LED |
| D10 | Grønn LED |
| A4 / A5 | I2C (SDA / SCL) mellom de to enhetene |

I tillegg har followeren:

| Pinne | Kobles til |
|-------|------------|
| A0 | Jordfuktighetssensor |

Begge enhetene bruker I2C-adresse `0x08`.

## Slik kjører du koden

1. Åpne `.ino`-filen i Arduino IDE.
2. Velg riktig kort og port under *Verktøy*.
3. Last opp leader-koden til det ene Arduino-kortet og follower-koden til det andre.
4. Koble de to kortene sammen på I2C (SDA–SDA, SCL–SCL, og felles GND).
5. Trykk på knappen for å gjøre en måling.

For followeren kan du åpne *Serial Monitor* (9600 baud) for å se de målte sensorverdiene.
