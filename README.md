# BLD teszteszköz – Raspberry Pi Pico firmware

Ez a firmware egy BLD (blood leak detector) szenzor viselkedését utánozza a
teszteszközön: beolvassa a BLD-től érkező PWM jelet, a GP16-on továbbítja a
GP17 LED-bemenetet, a GP18-on generálja a szimulált RED/GREEN jelet (1 Hz vagy
fix szín), a mért PWM-et a GP15-ön visszaadja (echo), majd a tárolt lookup
tábla alapján analóg feszültséget állít elő a DAC kimeneteken.

A táblázat a `BLD_PWM-analog_function.csv` laboratóriumi mérésekből készül.
A szimulátor a **1578059-es mérési blokk** pontos értékeit használja
(WATER / TESZT FOLIA / AIR). A mért szenzorjel 0–5 V, a teszteszköz DAC
kimenete 0–3,3 V, kalibrált maximuma 3,2208 V; a konverziót a firmware végzi.

---

## Pin kiosztás

| Jel | GPIO | Pico láb | Irány | Funkció |
|---|---:|---:|---|---|
| DAC controller | **GPIO1** | **2** | kimenet | 10 kHz PWM → RC szűrő → 0–3,3 V analóg kimenet |
| DAC supervisor | **GPIO2** | **4** | kimenet | 10 kHz PWM → RC szűrő → 0–3,3 V analóg kimenet |
| PWM input | **GPIO14** | **19** | bemenet | PIO-val mért PWM a BLD felől |
| Spare PWM / PWM echo | **GPIO15** | **20** | kimenet | Szimuláció közben ECHO (a GP14-en mért PWM másolata) vagy CUSTOM (beállított frekvencia/duty); egyébként általános PWM (alapból 10 kHz / 41 %), a 4. menüben állítható |
| INPUT_LED | **GPIO17** | **22** | bemenet | BLD LED-állapot bemenet; a szimuláció ezt olvassa |
| OUTPUT_LED | **GPIO16** | **21** | kimenet | Alapból pass-through (GP17); a 10. menüben fix RED/GREEN vagy SIM (GP18) módra állítható |
| SIM_LED | **GPIO18** | **24** | kimenet | Szimulált R/G jel: 1 Hz-es váltás vagy fix RED/GREEN |
| Beépített LED | **GPIO25** | – | kimenet | A Pico saját LED-je (nem a 40 pines headeren) |

A „Pico láb” oszlop a 40 pines Pico header fizikai lábait jelöli. A teszteszköz
külső csatlakozójának kiosztása a PCB-től függ; ehhez a kapcsolási rajzot kell
ellenőrizni.

### Tápellátás

| Jel | Pico láb | Megjegyzés |
|---|---:|---|
| VBUS | 40 | 5 V USB-ről |
| VSYS | 39 | Külső tápfeszültség bemenet |
| 3V3(OUT) | 36 | 3,3 V kimenet a Pico stabilizátoráról |
| GND | 3, 8, 13, 18, 23, 27, 33, 38 | Közös föld |

> **Figyelem:** a Pico GPIO-jai **3,3 V-osak**, nem 5 V-tűrők. Ha a BLD PWM
> kimenete 5 V-os, a GPIO14 előtt osztót vagy level shiftert kell használni.
> A GP16 pass-through és a GP18 szimulált LED kimenet is 3,3 V-os; ha a BLD
> 5 V-os logikát vár, ott is level shifter vagy ellenállásosztó szükséges lehet.
> A BLD 5 V-os táplálását ne a Pico 3V3 kimenetéről oldd meg.

### Kiosztás vázlatban

```text
                         Raspberry Pi Pico
              ┌────────────────────────────────────┐
       GP0  1 │                                    │ 40  VBUS (5V)
       GP1  2 │ ● DAC controller                   │ 39  VSYS
       GND  3 │                                    │ 38  GND
       GP2  4 │ ● DAC supervisor                   │ 37  3V3_EN
       GP3  5 │                                    │ 36  3V3(OUT)
       ...    │                                    │ ...
       GP14 19 │ ● PWM input                        │ 22  GP17 ● INPUT_LED
       GP15 20 │ ● Spare PWM / PWM echo             │ 21  GP16 ● OUTPUT_LED
       GP18 24 │ ● SIM LED                          │
               └────────────────────────────────────┘
```

### Hardveres bekötési vázlat

```text
BLD PWM out ──[osztó/level shifter]──> GP14 (19)
BLD LED state out ───────────────────> GP17 (22)
GP15 (20) ──────────────────────────> PWM echo (a GP14-en mért PWM másolata)
GP16 (21) ──────────────────────────> BLD LED control input (pass-through / SIM)
GP18 (24) ──────────────────────────> szimulált R/G jel (teszteszköz felé)
GP1  (2)  ──[RC szűrő]──────────────> BLD controller analog input
GP2  (4)  ──[RC szűrő]──────────────> BLD supervisor analog input
GND ────────────────────────────────> GND
```

A GP16 alapból a GP17 bemenetet továbbítja a BLD LED-vezérlő bemenetére; a
10. menüben fix RED/GREEN-re vagy a GP18 szimulált jelére (SIM) állítható.
A GP18 a szimulált R/G jel kimenete (1 Hz-es váltás vagy fix RED/GREEN); a
GP17 bemenet a BLD LED-állapotát olvassa.

A pontos irányokat (a teszteszköz melyik BLD-bemenetre megy) a hardver
kapcsolási rajza pontosítja; a firmware a fenti GPIO-kat a táblázat szerint
használja.

---

## LED állapotok

A firmware mindenhol ugyanazt a konvenciót használja:

| Érték | LED |
|---:|---|
| `0` | RED |
| `1` | GREEN |

- **INPUT_LED (GPIO17):** a BLD LED-állapot bemenete.
- **OUTPUT_LED (GPIO16):** alapból pass-through (a GP17 állapotát követi); a
  10. menüben fix RED/GREEN-re vagy `SIM` módra (a GP18 szimulált jelét
  követi) állítható.
- **SIM_LED (GPIO18):** a szimulált R/G jel. `AUTO` módban 1 Hz-cel vált
  (500 ms RED, 500 ms GREEN), `RED`/`GREEN` módban fixen azt a színt adja.

A szimuláció státuszsorában az `IN` a GP17 bemenetet, az `OUT` a GP16
pass-through kimenetet mutatja. A GP18 szimulált állapota nem jelenik meg a
státuszsorban; a 2. menüben és a futás közbeni `r`/`g`/`t` billentyűkkel
állítható.

---

## DAC kimenetek és a jelkonverzió

A két DAC kimenet 10 kHz-es PWM, amit a hardveren RC szűrő alakít analóg
feszültséggé. A kimenetek a kiválasztott LED-forrás (alapból GP17 input,
vagy GP18 szimulált LED / GP16 output), a kiválasztott médium és a mért PWM
duty alapján állnak be.

- Supervisor: **GPIO2**, Controller: **GPIO1**
- Névleges tartomány: **0–3,3 V**
- Kalibrált maximum: **3,2208 V** (`3,3 V × 0,976`)
- A lookup táblák a mért **szenzorfeszültséget** tartalmazzák 0–5 V között.
- A kimeneti feszültség és duty:

```text
U_DAC [V]    = U_sensor [V] / 5,0 V × 3,2208 V
DAC duty [%] = U_DAC [V] / 3,3 V × 100 %
             = U_sensor [V] / 5,0 V × 97,6 %
```

Így 5,0 V szenzorjelnél a kimenet 3,2208 V, ami 97,6%-os PWM duty-nak felel
meg. A szimuláció a szenzorjelet 5,0 V-nál levágja.

A táblák és a konverzió a `include/simulator.h` fájlban vannak:

- `sim_sensor_water_red/green`
- `sim_sensor_blood_red/green`
- `sim_sensor_air_red/green`

A generálás forrása: `BLD_PWM-analog_function.csv`.
A tisztított, származtatott tábla: `BLD_PWM-analog_function_lookup.csv`.
A szimulátor alapértelmezett táblái a **1578059-es mérési blokk** pontos
értékei.

### Lookup tábla újragenerálása

```bash
# a szimulátor alapértelmezett táblái (1578059-es mérés):
python3 tools/bld_lookup.py --label 1578059 --write

# az összes jó szenzor vágott átlaga:
python3 tools/bld_lookup.py --write

# sima átlag
python3 tools/bld_lookup.py --stat mean --write

# medián
python3 tools/bld_lookup.py --stat median --write
```

A `--label` egyetlen mérési blokkot választ ki. A script továbbra is kizárja
a ~3 V-nál telítődő hibás szenzort, a duplikált mérési blokkot és a kék
LED-es egység BLUE csatornáját.

## PWM bemenet mérése

A firmware nem fix mintavételi frekvencián mintavételez, hanem a bejövő PWM
jel periódusidejét méri:

- PIO órajel: **125 MHz** (sys_clk, osztó nélkül)
- A PIO számláló **2 órajel/tick**, így a felbontás **16 ns**
- `duty = high idő / (high + low idő)`
- A bemeneti PWM frekvenciáját a BLD adja; a firmware nem állítja.
- Normál szimuláció: a vezérlés **~100 Hz**, a soros kimenet **~10 Hz** (100 ms-onként)
- Gyors szimuláció: a vezérlés **~100 Hz**, a soros kimenet **~20 Hz** (50 ms-onként)
- PWM mérés menü: 20 minta, ~100 ms-onként
- A DAC kimenetek 10 kHz PWM-je a szimulációs ciklusban frissülő duty-val
- A mért PWM duty exponenciális szűrőn megy át a DAC lookup előtt
  (`SIM_PWM_FILTER_ALPHA`, alapból 0,15 → ~67 ms időállandó 100 Hz-en)
- A GP15 a szimuláció alatt ECHO módban a GP14-en mért PWM-et adja ki (azonos
  frekvencia és duty, szűrés nélkül), CUSTOM módban a beállított fix
  frekvenciát/duty-t; ez nem befolyásolja a DAC kimeneteket
- A GP17 LED-bemenet élváltására a GP16 pass-through és a DAC duty azonnal,
  GPIO él-megszakításban (ISR) frissül, nem a ciklusra vár

A PIO a high és low időt külön számlálja, majd a `pwm_in_read_all()` adja
vissza a duty-t. A 10 kHz-es BLD PWM méréséhez a 16 ns-os felbontás bőven
elegendő.

A `pwm_in_read()` minden mérés előtt újraindítja a PIO programot és törli a
FIFO-t, így a kapott high/low pár mindig egy friss, teljes periódusból jön,
nem pedig egy régi, a FIFO-ban ragadt mintából. A szimuláció a PWM-mintát
minden ciklusban beolvassa, a szimulált RED/GREEN állapotot a GP18-on generálja
(1 Hz vagy fix szín), a GP16-on pedig továbbítja a GP17 bemenetet. A GP17
élváltását GPIO megszakítás kezeli: az ISR azonnal átállítja a GP16-ot és a
DAC duty-kat; a PWM duty és a médium változását a szimulációs ciklus követi.

---

## Menü

| Menüpont | Funkció |
|---:|---|
| 1 | LED bemenet és kimenet ellenőrzése (GPIO17/GPIO16) |
| 2 | Szimulált LED beállítása (GPIO18: AUTO/RED/GREEN) |
| 3 | Szimuláció: PWM bemenet → DAC kimenet, AUTO 1 Hz vagy fix R/G, futás közbeni médium-, szín- és feszültség-beállítás |
| 4 | PWM konfigurálása (GPIO15, frekvencia/duty) |
| 5 | PWM mérés a GPIO14-en (20 minta) |
| 6 | DAC supervisor teszt (GPIO2, +/- 5 %) |
| 7 | DAC controller teszt (GPIO1, +/- 5 %) |
| 8 | DAC kimeneti feszültségek beállítása (0–3,3 V) |
| 9 | Szimulációs teszt konfiguráció (médium, supervisor/controller offset, csak az egyik kimenet, stb.) |
| 10 | GP16 mód / DAC forrás / GP15 kimenet (PASS/RED/GREEN/SIM, SIM/INPUT/OUTPUT, ECHO/CUSTOM) |

A 3. menüpont a 9. menüben kiválasztott médiummal indul. Alapértelmezés a
**WATER**; a **BLOOD (TESZT FOLIA)** és **AIR** a 9. menü 7. pontjában is
választható.

Futás közben a `w`/`1`, `b`/`2`, `a`/`3` billentyűkkel váltható a
WATER / BLOOD / AIR médium; az `r`, `g`, `t` billentyűkkel a szimulált LED
fix RED, fix GREEN, illetve AUTO (1 Hz) módja; a `v` billentyűvel a
feszültség-override menü nyitható meg; a `0` leállítja a szimulációt.

A szimulált LED kezdő módja a 2. menüben állítható be.

### Feszültség-override szimuláció közben

A `v` billentyűvel megnyitható menüben külön beállítható:

- supervisor RED és GREEN feszültsége,
- controller RED és GREEN feszültsége,
- a supervisor és a controller override ki-/bekapcsolása.

Az override 0,0–3,3 V között állítható. Egy feszültség beállítása
automatikusan bekapcsolja az adott kimenet override-át; az 5/6 opcióval
kikapcsolható. Az override a DAC forrás által kiválasztott színhez
(RED/GREEN) tartozó értéket használja. Ha egy kimenet override-a be van
kapcsolva, az a kimenet a tábla/offset helyett a beállított fix feszültséget
adja a megfelelő színnél (RED vagy GREEN). A másik kimenet továbbra is a
tábla szerint működik. A menüből visszatérve a beállítás azonnal érvényesül,
a státuszsor pedig a tényleges SUP/CON feszültséget mutatja.

A GUI-ban a **SUP override** / **CON override** checkbox jelöli, melyik kimenet
legyen felülírva (alapból egyik sincs bejelölve). Alkalmazáskor először mindkettő
kikapcsol, majd csak a bejelölt kimenet(ek) értékei kerülnek beállításra — a
kikapcsolt kimenet értékei nem íródnak felül, és az override-ja kikapcsolva
marad.

### GP16 mód és DAC forrás (10. menü)

A 10. menüben külön állítható:

- **GP16 mód:** `PASS` (a GP17-et követi), `RED` (fix), `GREEN` (fix),
  `SIM` (a GP18 szimulált RED/GREEN jelét követi).
- **DAC forrás:** `SIM` (GP18), `INPUT` (GP17), `OUTPUT` (GP16).
- **GP15 kimenet:** `ECHO` (a GP14-en mért PWM másolata) vagy `CUSTOM`
  (a beállított fix frekvencia/duty). A fix értékek a 10/11-es menüpontban
  állíthatók (1–125000000 Hz, 0–100 %). A GP15 a DAC-októl független.

A GP16 `SIM` módjában a szimulált LED (GP18) állapota a GP16-on is megjelenik,
így a GP18 és a GP16 ugyanazt a RED/GREEN jelet adja ki.

A DAC forrás dönti el, hogy a szimulált feszültség melyik LED-állapotból
számolódik. `OUTPUT` esetén a GP16 (fix, pass-through vagy SIM) állapota,
`INPUT` esetén a GP17, `SIM` esetén a GP18 a mérvadó. A GP16 fix/SIM módja
csak a kimeneti lábat állítja; a DAC forrástól függ, hogy ez befolyásolja-e
a szimulált értéket.

### Miért változik több érték között a kimenet?

A szimulátor kimenete nem bináris. Egyszerre függ:

- a kiválasztott médiumtól (WATER / BLOOD / AIR),
- a szimulált LED színtől (GP18, RED/GREEN, 1 Hz-es AUTO vagy fix),
- a GP16 módtól (PASS/RED/GREEN/SIM) és a DAC forrástól (SIM/INPUT/OUTPUT),
- a BLD-től érkező PWM duty-tól (0–100 %, exponenciálisan szűrve),
- attól, hogy a SUP és CON kimenet azonos vagy offsetelt (9. menü),
- a beállított feszültség-override-tól (`v` menü, SUP/CON RED/GREEN).

A RED és GREEN értékek AUTO módban 1 Hz-cel váltakoznak a GP18-on, ezért a
DAC kimenet is váltakozik a két táblaérték között. Fix RED/GREEN módban a
kimenet a kiválasztott színnek megfelelő értéken marad. Ha ehhez még a PWM
duty is változik, több kimeneti szint is normális. A PWM duty a PIO méréséből
jön, és a szimulátor egy exponenciális szűrővel simítja
(`SIM_PWM_FILTER_ALPHA` a `include/simulator.h`-ban, alapból 0,15; 1,0 kikapcsolja),
hogy a BLD PWM-jének kismértékű ditheringje ne rázza a DAC kimenetet. A
vezérlés ~100 Hz-en fut; a soros kimenet normál módban ~10 Hz, gyors módban
~20 Hz. A LED váltogatása ettől függetlenül 1 Hz marad. A médium és a szimulált
szín futás közben is váltható (`w/1`, `b/2`, `a/3`, illetve `r`/`g`/`t`).

Ha a `v` menüben egy kimenet override-a be van kapcsolva, az a kimenet a
beállított fix RED/GREEN feszültséget adja a tábla helyett; a többi kimenet
továbbra is a tábla, a médium és a PWM duty szerint működik.

A firmware a PWM-mintát minden ciklusban beolvassa, a szimulált RED/GREEN
állapotot pedig maga generálja. A GP17 bemenet élváltását GPIO él-megszakítás
kezeli, ezért a GP16 pass-through és — ha a DAC forrás INPUT vagy OUTPUT —
a DAC duty azonnal, a szimulációs ciklustól függetlenül frissül.

---

## Build

Szükséges: Raspberry Pi Pico SDK 2.1.0, CMake, Ninja és `arm-none-eabi` toolchain.

```bash
cmake -S . -B build -G Ninja
cmake --build build -j
```

A kész firmware:

- `build/test_device_blood_leak.elf`
- `build/test_device_blood_leak.uf2`
- `build/test_device_blood_leak.hex`
- `build/test_device_blood_leak.bin`

## Flashing

### WSL-ből (ajánlott)

```bash
./flash.sh build/test_device_blood_leak.elf
```

A script WSL2 alatt a Windows-os `picotool.exe`-t használja, mert a WSL2 nem
látja közvetlenül az USB-eszközt.

### Windows PowerShell-ből

```powershell
powershell -ExecutionPolicy Bypass -File flash.ps1 build\test_device_blood_leak.elf
```

### UF2-vel

Tartsd nyomva a **BOOTSEL** gombot, dugd be a Pico USB-jét, majd másold a
`build/test_device_blood_leak.uf2` fájlt az `RPI-RP2` meghajtóra.

### Soros konzol

A firmware USB CDC soros portot használ (UART nincs engedélyezve).
Windows alatt COM-portként jelenik meg; a menü ezen keresztül érhető el.

---

## Web GUI

A `gui/` mappában egy statikus webes GUI található, ami a **Web Serial API**-val
csatlakozik a Pico USB CDC portjához. Chrome vagy Edge szükséges; macOS és
Windows alatt is működik.

Indítás a projekt gyökeréből (ajánlott):

```bash
python3 -m http.server 8000 --directory gui
```

Windows PowerShell alatt:

```powershell
py -m http.server 8000 --directory gui
```

Ezután nyisd meg: <http://localhost:8000>

Alternatívaként a projekt gyökeréből is indítható:

```bash
python3 -m http.server 8000
```

Ekkor a gyökér `index.html` automatikusan átirányít a `/gui/` alá, így
ugyanaz a <http://localhost:8000> cím használható. Ha a szerver már fut, és a
gyökér listája jelenik meg, nyisd meg közvetlenül:
<http://localhost:8000/gui/>

A GUI a meglévő CLI-t használja:

- a státuszsort
  (`MED:... | PWM:duty@freq | PWMOUT:duty@freq | IN:... | OUT:... | SUP:... | CON:...`)
  parsolja és kártyákon, illetve grafikonon jeleníti meg (a PWM kártya a GP14
  bemenetet, a PWM kimenet kártya a GP15 echót/fix kimenetet mutatja),
- a gombok a megfelelő billentyűket/parancsokat küldik,
- a feszültség-override a `v` menüt, a GP16/DAC forrás/GP15 kimenet a 10. menüt
  vezérli.

A Web Serial csak biztonságos kontextusban (localhost vagy HTTPS) működik, és
csak Chromium alapú böngészőkben érhető el. Csatlakozáskor a böngésző
portválasztója jelenik meg; a Pico USB CDC portját kell kiválasztani.

A GUI a CLI-t vezérli, ezért egyszerre csak az egyik felületről küldj
parancsot.

---

## Megjegyzések

- A PWM bemenet mérése PIO-val történik (`PwmIn.pio`), a duty-t a
  `pwm_in_read_all()` adja vissza.
- A GP16 alapból a GP17 bemenetet továbbítja GPIO él-megszakítással; a
  10. menüben fix RED/GREEN-re vagy SIM (GP18) módra állítható. A szimulált
  RED/GREEN jelet a GP18 generálja (1 Hz vagy fix); SIM módban ugyanez a jel
  a GP16-on is megjelenik.
- A DAC forrás a 10. menüben választható: INPUT (GP17, alapértelmezett),
  SIM (GP18), OUTPUT (GP16).
- A GP18 állapota nem jelenik meg a folyamatos státuszsorban; a 2. menüben
  vagy futás közben az `r`/`g`/`t` billentyűkkel állítható.
- A szimulátor táblái a 1578059-es mérésből származnak; az összes szenzoros
  átlag a `--label` nélküli `bld_lookup.py` futtatásával állítható elő.
- A DAC kimenetek PWM-je 10 kHz-es; a tényleges analóg feszültséget a
  hardveres RC szűrő állítja elő.
- A GPIO15 szimuláció közben ECHO módban a GP14-en mért PWM-et adja vissza
  (azonos frekvencia/duty), CUSTOM módban a 10. menüben beállított fix
  frekvenciát/duty-t, a DAC kimenetektől függetlenül. Szimuláción kívül „spare
  PWM”, a 4. menüponton keresztül kézi teszthez használható.
- Ha a teszteszköz kimeneti fokozata eltér (pl. 5 V-os amplifier vagy más
  osztó), a `SIM_SENSOR_MAX_VOLTAGE`, `SIM_DAC_MAX_VOLTAGE` és
  `SIM_DAC_CALIBRATION` értékeket kell módosítani a `simulator.h`-ban.
