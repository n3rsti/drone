## Link do tablicy: https://github.com/users/Iterb-exe/projects/1/views/1

# Drone — lista komponentów technicznych

Jedyne firmware to [firmware.ino](firmware/firmware.ino): sterowanie gazem z aparatury ELRS na stanowisku **bez śmigieł**, nie do lotu. Instrukcja kompilacji i wgrywania znajduje się w sekcji [Sterowanie silnikami z ELRS](#sterowanie-silnikami-z-elrs).

## 1. FC / mikrokontroler

### STM32F411CEU6 / STM32 BlackPill F411

| Parametr | Wartość |
|---|---|
| Układ MCU | STM32F411CEU6 |
| Rdzeń | ARM Cortex-M4 32-bit + FPU |
| Taktowanie maksymalne | 100 MHz |
| Flash | 512 KB |
| SRAM | 128 KB |
| Zasilanie MCU | 1.7–3.6 V |
| Logika I/O | 3.3 V |
| Obudowa samego STM32F411CEU6 | UFQFPN48 |
| Wymiary układu STM32F411CEU6 | 7 × 7 mm |
| Wymiary płytki BlackPill F411 | ok. 20.78 × 52.81 mm |
| Programowanie | SWD |
| USB | USB FS / USB-C lub microUSB, zależnie od wersji BlackPill |
| Dokumentacja STM32F411CEU6 | [STMicroelectronics — STM32F411CE datasheet](https://www.st.com/resource/en/datasheet/stm32f411ce.pdf) |
| Dokumentacja STM32F411 reference manual | [STMicroelectronics — RM0383 STM32F411 reference manual](https://www.st.com/en/microcontrollers-microprocessors/stm32f411ce.html#documentation) |
| Dokumentacja BlackPill | [WeActStudio MiniSTM32F4x1 GitHub](https://github.com/WeActStudio/WeActStudio.MiniSTM32F4x1) |
| Dane płytki BlackPill | [STM32-base — WeAct BlackPill F411](https://stm32-base.org/boards/STM32F411CEU6-WeAct-Black-Pill-V2.0.html) |

### Połączenia FC

| Funkcja | Połączenie |
|---|---|
| Zasilanie FC | BEC 5 V -> pin 5V BlackPill |
| Masa | GND BlackPill -> wspólna masa |
| Czujniki I2C | `PB7` (SDA) i `PB6` (SCL) BlackPill -> wspólna magistrala MPU6050, BMP280 i magnetometru QMC5883 |
| Odbiornik ELRS | USART1: PA15 (TX) -> RX odbiornika, PB3 (RX) <- TX odbiornika |
| Telemetria do stacji naziemnej | PA2 (USART2_TX) -> D7 (UART RX) modułu XIAO ESP32-C3 |
| ESC | PA6 / PA7 / PB0 / PB1 -> S1 / S2 / S3 / S4 ESC (DShot300) |
| Pomiar napięcia baterii | VBAT -> dzielnik napięcia -> ADC BlackPill |
| Programowanie | ST-Link SWDIO/SWCLK/GND/3V3 -> piny SWD BlackPill |

---

## 2. Odbiornik RC

### Flywoo TCXO 2.4G ELRS EL24P

| Parametr | Wartość |
|---|---|
| Typ | Odbiornik RC ExpressLRS |
| Pasmo | 2.4 GHz |
| Zakres częstotliwości | 2400–2500 MHz |
| MCU | ESP8285 |
| Układ RF | SX1280 / SX1281 |
| Protokół komunikacji z FC | CRSF |
| Interfejs do FC | UART |
| Odświeżanie | 25–500 Hz |
| Zasilanie | 5 V |
| Masa | ok. 0.44 g bez anteny |
| Wymiary | 10 × 10 × 6 mm |
| Antena | T-antenna, zależnie od wersji zestawu |
| Dokumentacja / strona producenta | [Flywoo — TCXO 2.4G ELRS EL24E / EL24P](https://flywoo.net/products/0-4g-flywoo-2-4g-expresslrs-elrs-el24e-el24p) |

### Połączenia odbiornika

| Pin odbiornika | Połączenie |
|---|---|
| 5V | BEC 5 V |
| GND | wspólna masa |
| TX | PB3 (USART1_RX) BlackPill |
| RX | PA15 (USART1_TX) BlackPill |

UART: CRSF, 420 000 baud, 8N1, bez inwersji, logika 3,3 V. BlackPill odbiera kanały RC na `PB3` i odsyła telemetrię do odbiornika na `PA15`. Piny `PB8` i `PB9` nie obsługują sprzętowego UART w STM32F411CE.

Przy działającym MPU6050 szkic wysyła do aparatury ramkę CRSF Attitude (`0x1E`) do 10 razy na sekundę. Włącz telemetrię w ExpressLRS (np. `TLM Ratio: Std`, nie `Off`), a w EdgeTX uruchom wykrywanie czujników w zakładce telemetrii modelu. Pitch i Roll to szacowane kąty względem grawitacji, wiarygodne tylko w spoczynku lub przy małych przyspieszeniach. Yaw to ten sam przybliżony kurs magnetyczny co w NDJSON do XIAO, ale kodowany jako kąt ze znakiem w radianach × 10 000. Przy braku poprawnej próbki magnetometru pole Yaw ma wartość zastępczą `0`, a Pitch i Roll nadal są wysyłane.

Przy tym podłączeniu używaj debugowania SWD na `PA13`/`PA14`, bez JTAG i SWO na pinach zajętych przez odbiornik.

---

## 3. Aparatura RC

### Jumper Smart 2.4G Hall ELRS

| Parametr | Wartość |
|---|---|
| Typ | Aparatura RC |
| System radiowy | ExpressLRS 2.4 GHz |
| Gimbale | Hall |
| Firmware | JumperTX |
| Ekran | kolorowy, ok. 2" |
| Moc nadajnika | do 100 mW według danych dystrybucyjnych |
| Wymiary | ok. 152 × 160 × 63 mm według danych dystrybucyjnych |
| Masa | ok. 353 g bez baterii według danych dystrybucyjnych |
| Dokumentacja / strona produktu | [Rotorama — Jumper Smart Hall ELRS](https://www.rotorama.com/product/jumper-smart-2-4g-hall) |
| Dodatkowe dane produktu | [FlyingTech — Jumper Smart 2.4GHz ELRS](https://www.flyingtech.co.uk/product/jumper-smart-2-4ghz-elrs-radio-controller/) |

---

## 4. Bateria

### Tattu LiPo 4S 14.8 V 2300 mAh 75C XT60

| Parametr | Wartość |
|---|---|
| Typ | LiPo |
| Konfiguracja | 4S / 4 cele |
| Napięcie nominalne | 14.8 V |
| Napięcie pełnego pakietu | 16.8 V |
| Pojemność | 2300 mAh |
| C-rating | 75C |
| Energia | ok. 34.04 Wh |
| Złącze główne | XT60 |
| Złącze balansera | JST-XH / JST-XHR |
| Masa | ok. 270 g |
| Wymiary | ok. 105 × 35 × 29 mm / 105 × 33 × 28 mm, zależnie od źródła |
| Dokumentacja / strona producenta | [GensTattu — Tattu 2300mAh 4S 75C XT60](https://www.genstattu.com/tattu-2300mah-4s-75c-lipo-battery-pack-with-xt60-plug/) |
| Dane wymiarowe dystrybutora | [Rotorama — Tattu 2300mAh 4S 75C](https://www.rotorama.com/product/tattu-2300mah-4s-75c) |

### Połączenia baterii

| Wyjście baterii | Połączenie |
|---|---|
| XT60 + | ESC BAT+ oraz wejście BEC + |
| XT60 - | ESC BAT- oraz wejście BEC - |
| Balanser JST-XH / JST-XHR | tylko do ładowania / pomiaru cel |

---

## 5. Programator

### ST-Link V2 SWD STM32 / SWIM STM8

| Parametr | Wartość |
|---|---|
| Typ | Programator/debugger |
| Obsługiwane MCU | STM32 przez SWD, STM8 przez SWIM |
| Interfejs dla STM32F411 | SWD |
| Linie SWD | SWDIO, SWCLK, GND, 3V3 reference, opcjonalnie NRST |
| Dokumentacja ST-Link | [STMicroelectronics — ST-LINK/V2](https://www.st.com/en/development-tools/st-link-v2.html) |
| Oprogramowanie | [STMicroelectronics — STM32CubeProgrammer](https://www.st.com/en/development-tools/stm32cubeprog.html) |

### Połączenia ST-Link z BlackPill

| ST-Link | BlackPill / STM32 |
|---|---|
| SWDIO | SWDIO / PA13 |
| SWCLK | SWCLK / PA14 |
| GND | GND |
| 3V3 | 3V3 reference |
| NRST | NRST, opcjonalnie |

---

## 6. Magnetometr

### Magnetometr 3-osiowy QMC5883P / QMC5883L, I2C

Używany moduł: „Moduł czujnik QMC5883L Magnetometr 3-osiowy Kompas I2C do Arduino HMC5883L”. Płytka i opakowanie są oznaczone `QMC5883L`, ale egzemplarz odpowiada pod `0x2C`. Firmware sprawdza identyfikator `0x80`, zanim uruchomi sterownik QMC5883P. Jeśli sprawdzenie się nie powiedzie, próbuje QMC5883L pod `0x0D`.

| Parametr | Wartość |
|---|---|
| Typ | 3-osiowy magnetometr |
| Interfejs | I2C |
| Typowy adres I2C | `0x2C` (QMC5883P), `0x0D` (QMC5883L) |
| Zasilanie modułu w projekcie | 3,3 V |
| Obudowa układu | LGA |
| Wymiary samego układu | ok. 3 × 3 × 0.9 mm |
| Wymiary płytki | 14 × 13 mm dla [wersji GY-271](https://botland.com.pl/magnetometry/2722-magnetometr-gy-271-3-osiowy-cyfrowy-i2c-33v-5v-qmc5883l-5903351249621.html); do potwierdzenia na używanym egzemplarzu |
| Dokumentacja | [QST — QMC5883P](https://www.qstcorp.com/upload/pdf/202512/13-52-19%20QMC5883P%20Datasheet%20Rev.E.pdf), [QST — QMC5883L](https://www.qstcorp.com/upload/pdf/202512/13-52-04%20QMC5883L%20Datasheet%20Rev.%20B.pdf) |

### Połączenia magnetometru

| Pin modułu | Połączenie |
|---|---|
| VCC | 3V3 BlackPill |
| GND | GND BlackPill (wspólna masa) |
| SDA | `PB7` (`I2C1_SDA`) BlackPill |
| SCL | `PB6` (`I2C1_SCL`) BlackPill |

Firmware stosuje próbną kalibrację **zamontowanego egzemplarza QMC5883P** przed kompensacją przechyłu: `X = mx + 540`, `Y = (my − 120) × 160/140`, `Z = mz`. Offset X/Y pochodzi ze średniej pomiarów w pozycjach przeciwnych, a proporcja Y z amplitudy przy obrocie o około 90° względem próbki początkowej. To korekta pozioma, nie pełna kalibracja 3D. Po zmianie położenia modułu, ramy lub otaczających elementów współczynniki trzeba zweryfikować ponownie. QMC5883L zachowuje odczyt bez tej korekty, a log USB pokazuje surowe osie obu modeli.

---

## 7. Barometr

### BMP280 Czujnik ciśnienia i temperatury

Używany moduł: „BMP280 Czujnik ciśnienia i temperatury Arduino” ze sklepu Mikrobot.

| Parametr | Wartość |
|---|---|
| Typ | Barometr cyfrowy + czujnik temperatury |
| Zakres ciśnienia | 300–1100 hPa |
| Interfejs | I2C / SPI |
| Typowe adresy I2C | 0x76 / 0x77 |
| Zasilanie układu VDD | 1.71–3.6 V |
| Zasilanie I/O VDDIO | 1.2–3.6 V |
| Wymiary samego układu | 2.0 × 2.5 × 0.95 mm |
| Wymiary modułu | 16 × 12 × 3 mm dla [wersji GY-BMP280 3,3 V](https://kamami.pl/czujniki-cisnienia/561435-gy-bmp280-modul-z-czujnikiem-cisnienia-mems-bmp280-firmy-bosch-5906623455270.html); do potwierdzenia na egzemplarzu z Mikrobot |
| Dokumentacja | [Bosch Sensortec — BMP280 datasheet PDF](https://www.bosch-sensortec.com/media/boschsensortec/downloads/datasheets/bst-bmp280-ds001.pdf) |

### Połączenia BMP280 w trybie I2C

| Pin modułu | Połączenie |
|---|---|
| VCC / VIN | 3V3 BlackPill |
| GND | GND BlackPill (wspólna masa) |
| SDA | `PB7` (`I2C1_SDA`) BlackPill |
| SCL | `PB6` (`I2C1_SCL`) BlackPill |
| CSB | VCC, jeśli wymagane przez moduł dla trybu I2C |
| SDO | GND albo VCC — wybór adresu I2C 0x76 / 0x77 |

---

## 8. IMU

### MPU6050 GY-521 — żyroskop + akcelerometr

| Parametr | Wartość |
|---|---|
| Typ | 6-osiowy IMU |
| Żyroskop | 3 osie |
| Akcelerometr | 3 osie |
| Interfejs | I2C |
| Typowe adresy I2C | 0x68 / 0x69 |
| Zasilanie układu VDD | 2.375–3.46 V |
| Logika I/O | zależna od VLOGIC / modułu |
| Wymiary samego układu | 4 × 4 × 0.9 mm |
| Wymiary modułu GY-521 | zależne od konkretnej płytki |
| Dokumentacja | [TDK/InvenSense — MPU-6000 / MPU-6050 datasheet PDF](https://product.tdk.com/system/files/dam/doc/product/sensor/mortion-inertial/imu/data_sheet/mpu-6000-datasheet1.pdf) |

### Połączenia MPU6050 GY-521

| Pin modułu | Połączenie |
|---|---|
| VCC | 3V3 BlackPill |
| GND | wspólna masa |
| SDA | `PB7` (`I2C1_SDA`) BlackPill |
| SCL | `PB6` (`I2C1_SCL`) BlackPill |
| AD0 | GND dla adresu 0x68 albo 3V3 dla 0x69 |
| INT | nieużywany |

Firmware odczytuje MPU6050 przez I²C (100 kHz) mniej więcej co 20 ms i wykrywa oba adresy `AD0`. Linie SDA i SCL wymagają rezystorów podciągających do 3,3 V (często są już na module). Brak czujnika lub błąd I²C nie blokuje sterowania gazem; firmware ponawia próbę po 0,5 s.

---

## 9. Śmigła

### TP 5 × 4.5 3-blade CW black / 5045

| Parametr | Wartość |
|---|---|
| Typ | Śmigło do multirotora |
| Oznaczenie | 5045 |
| Średnica | 5" |
| Skok | 4.5" |
| Liczba łopat | 3 |
| Kierunek z listy | CW |
| Materiał | zależny od producenta |
| Wymiary | 5" średnicy |
| Dokumentacja oficjalna | brak jednoznacznej dokumentacji dla podanego wariantu TP |

### Wymagana konfiguracja dla quada

| Element | Ilość |
|---|---|
| Śmigło 5045 CW | 2 szt. minimum |
| Śmigło 5045 CCW | 2 szt. minimum |

---

## 10. ESC

### SpeedyBee BLS 35A Mini V2 4-in-1 ESC

| Parametr | Wartość |
|---|---|
| Zasilanie | LiPo 3–6S; w projekcie 4S |
| Prąd ciągły | 35 A na kanał, 4 kanały |
| Prąd chwilowy | 45 A na kanał przez 5 s |
| Protokoły wg producenta | DShot300 / DShot600 |
| Fabryczny firmware | BLHeli_S J-H-40 |
| Czujnik prądu | Wyjście analogowe `CURRENT`; dla oryginalnego FC producent podaje Scale=250, Offset=−500 |
| Telemetria ESC | Brak osobnej telemetrii UART; firmware STM32 nadaje jednokierunkowy DShot |
| Wyjście zasilania ze złącza ESC | VBAT (napięcie akumulatora), nie 5 V |
| Wymiary i masa | 35 × 35 × 5,5 mm; 7,2 g |
| Rozstaw otworów | 20 × 20 mm; otwory Ø 3,5 mm, mocowanie M2/M3 z gumkami |
| Dokumentacja | [Specyfikacja SpeedyBee](https://www.speedybee.com/speedybee-f405-mini-bls-35a-20x20-stack/) · [Instrukcja producenta (PDF, s. 5 i 11–15)](https://store-fhxxhuiq8q.mybigcommerce.com/product_images/img_SpeedyBee_F405_Mini_BLS_35A/SpeedyBee-f405-mini-stack-Manual-en.pdf) |

### Połączenia ESC z BlackPill F411

| ESC | Połączenie |
|---|---|
| Pady `BAT+` / `BAT−` | plus / minus LiPo 4S |
| Pady `MOTOR 1–4` | po trzy przewody fazowe do odpowiedniego silnika |
| Złącze: `GND` | GND BlackPill (wspólna masa sygnałowa) |
| Złącze: `S1` | PA6 / TIM3_CH1 |
| Złącze: `S2` | PA7 / TIM3_CH2 |
| Złącze: `S3` | PB0 / TIM3_CH3 |
| Złącze: `S4` | PB1 / TIM3_CH4 |
| Złącze: `VBAT` (`VBTA` na rysunku) | zostawić odłączone; opcjonalnie dzielnik napięcia do ADC |
| Złącze: `CURRENT`, `N/A` | zostawić odłączone w obecnym firmware |

**Nie podłączaj `VBAT` ze złącza ESC do `5V` ani `3V3` BlackPill.** BlackPill nadal zasilamy z XL1509 ustawionego na 5 V. Wiązkę 8-pin sprawdź wg rysunku **od strony ESC** w instrukcji (s. 5), nie według kolorów przewodów ani pinoutu poprzedniego ESC.

### Sterowanie silnikami z ELRS — kompilacja i wgrywanie

[firmware.ino](firmware/firmware.ino) zawiera stabilizację Quad-X. Po uruchomieniu
płytka odczekuje 1 s, a następnie nadaje `STOP` przez 5 s na potrzeby inicjalizacji
ESC (PC13 miga wolno). Szybkie miganie oznacza błąd timera. TIM3 wysyła niezależne
ramki DShot300 na S1–S4. Odbiór CRSF na USART1 korzysta z DMA.

1. W ustawieniach Arduino IDE dodaj adres Menedżera płytek: `https://github.com/stm32duino/BoardManagerFiles/raw/main/package_stmicroelectronics_index.json`. Zainstaluj **STM32 MCU based boards** (STMicroelectronics).
2. Wybierz **Generic STM32F4 series → Board part number → BlackPill F411CE**, z wariantem HSE zgodnym z płytką (typowo 25 MHz). Wybierz **Szkic → Eksportuj skompilowany plik binarny**.
3. Przy odłączonym LiPo wejdź w DFU (`BOOT0` + `RESET`). Wgraj wygenerowany `firmware.ino.bin` za pomocą `dfu-util -d 0483:df11 -a 0 -s 0x08000000:leave -D <ścieżka_do_pliku.bin>`. Alternatywnie Arduino IDE obsługuje **STM32CubeProgrammer (DFU)**, jeśli ten program jest zainstalowany.

Zamiast ręcznie wywoływać `dfu-util`, możesz użyć [Makefile](firmware/Makefile). Przy odłączonym LiPo i płytce w trybie DFU uruchom z głównego katalogu repozytorium:

```sh
make -C firmware flash                                   # kompiluje i wgrywa (arduino-cli + STM32duino)
make -C firmware flash-bin BIN=/pełna/ścieżka/do/pliku.bin # wgrywa plik z Arduino IDE
```

`make -C firmware build` tworzy `firmware/target/firmware.ino.bin`.
`flash-bin` bez `BIN` wgrywa ten plik bez ponownej kompilacji. Jeśli dostęp do USB
wymaga uprawnień administratora, po kompilacji użyj:

```sh
make -C firmware flash-bin DFU_UTIL="sudo $(command -v dfu-util)"
```

### Eksperymentalna stabilizacja Quad-X

**Zdejmij wszystkie śmigła przed weryfikacją.** Poniższe założenia dotyczą
montażu, którego nie potwierdzono na ramie. Odwrócenie osi lub zamiana silników
może spowodować natychmiastowe przewrócenie drona.

| Wyjście | Pozycja i kierunek widziane z góry |
|---|---|
| S1 | prawy tył, CW |
| S2 | prawy przód, CCW |
| S3 | lewy tył, CCW |
| S4 | lewy przód, CW |

MPU6050: +X do przodu, +Y w lewo, +Z w górę (na poziomie `az` ≈ +16384).
CRSF AETR: wzrost CH1 przechyla w prawo, CH2 opuszcza nos, CH3 zwiększa
gaz, CH4 obraca w prawo. CH5 to dwupozycyjny ARM (≤500 / ≥1500).
Wyłącz trymy i miksery nadajnika. Odbiornik musi przestać wysyłać kanały
po utracie łącza — trybu `Hold` nie da się wykryć na podstawie tych ramek.

1. Po inicjalizacji ESC pozostaw ramę nieruchomo i poziomo na ok. 2 s
   (500 próbek kalibracji żyroskopu). W logu USB `# flight` sprawdź
   `calibrated=1`, kolejność `rc` i środek drążków 992 ±30.
   Opuszczenie prawego boku zwiększa `roll_deg`, opuszczenie nosa zwiększa `pitch_deg`.
2. Przy odłączonym zasilaniu ESC sprawdź w logu pole `motors` (S1–S4).
   Z gazem na dole (≤205), pozostałymi drążkami na środku i CH5 wyłączonym
   odczekaj co najmniej 0,5 s po kalibracji. Włącz CH5. PC13 świeci,
   `armed=1`. Podnieś gaz do środka. Przy neutralnych drążkach opuszczenie
   prawego boku ma zwiększać S1/S2 względem S3/S4, a opuszczenie nosa
   zwiększać S2/S4 względem S1/S3. Wyłącz CH5: wszystkie wyjścia muszą
   wrócić do zera. Powtórz próbę z wyłączeniem nadajnika i sprawdź blokadę
   ponownego rozruchu po powrocie łącza.
3. Bez śmigieł sprawdź fizyczną kolejność, kierunki i pewny rozruch wszystkich
   silników przy minimalnym niezerowym gazie. Przed swobodnym lotem sprawdź
   stabilność i dobierz nastawy na stanowisku z ograniczeniem ruchu.
   Przerwij próbę przy oscylacjach, błędnej reakcji lub utracie kalibracji.

[FlightControl.h](firmware/FlightControl.h) łączy żyroskop z akcelerometrem
filtrem komplementarnym. Regulator kąta (±10°) wyznacza zadane prędkości
roll/pitch; yaw steruje prędkością (±60°/s). Regulatory prędkości pracują
na nowych próbkach MPU6050 (cel 250 Hz, I²C 400 kHz), z członem D dla
roll/pitch i ograniczeniem całki. DShot300 pracuje co ok. 2 ms. Gaz bazowy
125–900, maksymalna komenda po korekcie 1050. Gaz na dole zatrzymuje
silniki i zeruje PID, ale **nie rozbraja**. Wysokość kontroluje pilot;
limit DShot nie ogranicza wysokości i nie gwarantuje zawisu.

Wyłączenie ARM, utrata RC na 100 ms, błąd IMU, brak nowej próbki przez
12 ms lub przekroczenie 40° na osi roll/pitch powodują rozbrojenie
i **natychmiastowe odcięcie napędu**, bez automatycznego lądowania.
Po błędzie IMU lub przekroczeniu kąta wymagana jest ponowna kalibracja.

### Diagnostyka czujników przez USB

`Makefile` domyślnie buduje z USB CDC. W Arduino IDE wybierz **USB support → CDC (no generic 'Serial')**. Do próby z zasilaniem z USB odłącz LiPo i przewód `5V` z BEC do BlackPill. Zdejmij śmigła. Po wgraniu uruchom płytkę normalnie (bez `BOOT0`) i otwórz port USB CDC:

```sh
arduino-cli board list
arduino-cli monitor -p /dev/ttyACM0 -c baudrate=115200
```

W razie potrzeby zastąp `/dev/ttyACM0` wykrytym portem. Logi ruszają po około 6 s od uruchomienia. Co 0,5 s pokazują m.in. ciśnienie w Pa, status magnetometru, liczniki odczytów, surowe osie i ostatni błąd I²C. `mag_addr` to bieżący adres sterownika, nie wynik skanowania; `p_chip_id=0x80` potwierdza odczyt identyfikatora QMC5883P. `status` ma bit `0x01` dla gotowej próbki i `0x02` dla przepełnienia. `hal=0x4` oznacza NACK. Podczas obracania modułu obserwuj, czy `raw_reads` rośnie, a `mx`, `my`, `mz` się zmieniają. Diagnostyka jest wysyłana tylko przez USB; UART do XIAO nadal przesyła NDJSON.

Przy starcie firmware z USB CDC jednorazowo sprawdza adresy I²C `0x08`–`0x77`, bez zapisu rejestrów. Po otwarciu monitora wypisuje zapisany wynik: `# i2c_scan complete=1 found=N last=0x77` i osobną linię `# i2c_addr=0xXX` dla każdego urządzenia, które odpowiedziało. `complete=0` oznacza przerwanie skanu, np. z powodu zajętej magistrali. Skan nie zmienia adresów ani sterowników czujników.

---

## 11. Silniki

### RS2205 2300KV Brushless Motor 3–4S

| Parametr | Wartość |
|---|---|
| Typ | Silnik bezszczotkowy outrunner |
| Liczba sztuk dla quada | 4 |
| KV | 2300 KV |
| Zasilanie | 3–4S LiPo |
| Stator | 22 × 5 mm |
| Konfiguracja | 12N14P |
| Średnica silnika | ok. 27.9 mm |
| Wysokość silnika | ok. 31.7 mm |
| Masa | ok. 30 g z przewodami |
| Przewody | 20 AWG według danych EMAX RS2205 |
| Wał / gwint adaptera śmigła | M5 |
| Średnica wału | 3 mm |
| Rekomendowane śmigła | 5045 / 5" |
| Dokumentacja / strona producenta | [EMAX — RS2205 RaceSpec Motor](https://emaxmodel.com/products/emax-rs2205-racespec-motor-cooling-series) |

### Połączenia silników

| Silnik | Połączenie |
|---|---|
| Silnik 1 | trzy przewody -> pady M1 ESC |
| Silnik 2 | trzy przewody -> pady M2 ESC |
| Silnik 3 | trzy przewody -> pady M3 ESC |
| Silnik 4 | trzy przewody -> pady M4 ESC |

---

## 12. BEC / regulator 5 V

### XL1509 2A 40V Mini Step-Down DC-DC

| Parametr | Wartość |
|---|---|
| Typ | Przetwornica DC-DC step-down (buck) |
| Układ | XL1509 |
| Napięcie wejściowe | 4.5–40 V |
| Napięcie wyjściowe | Regulowane, ok. 1.27–37 V |
| Napięcie ustawione w dronie | 5.0 V |
| Maksymalny prąd wyjściowy | 2 A według sprzedawcy |
| Częstotliwość przełączania | 150 kHz |
| Regulacja napięcia | Potencjometr na płytce |
| Zasilanie wejściowe | Akumulator LiPo 4S (14.8–16.8 V) |
| Zasilane komponenty | STM32 BlackPill F411, Flywoo ELRS EL24P |
| Link | [Mikrobot — XL1509 2A 40V](https://mikrobot.pl/Modul-przetwornica-Step-Down-XL1509-2A-40V-mini-obniza-napiecie-do-Arduino) |

### Połączenia XL1509

| XL1509 | Połączenie |
|---|---|
| IN+ | XT60 + / ESC BAT+ |
| IN- | XT60 - / ESC BAT- |
| OUT+ (5 V) | BlackPill 5V |
| OUT+ (5 V) | Odbiornik ELRS 5V |
| OUT- (GND) | BlackPill GND |
| OUT- (GND) | Odbiornik ELRS GND |

### Rozmieszczenie otworów

Patrząc na płytkę od strony elementów, z zaciskami
wejściowymi u góry i potencjometrem po lewej:

- Górne dwa otwory po lewej: IN+
- Górne dwa otwory po prawej: IN-
- Dolne dwa otwory po lewej: OUT+
- Dolne dwa otwory po prawej: OUT-

Każda para otworów ma wspólne połączenie elektryczne.

### Schemat zasilania

```text
Akumulator LiPo 4S
    |
    +---- (+) ---- ESC BAT+
    |       |
    |       +---- XL1509 IN+
    |
    +---- (-) ---- ESC BAT-
            |
            +---- XL1509 IN-

XL1509 OUT+ (5V)
    |
    +---- STM32 BlackPill 5V
    |
    +---- Flywoo ELRS 5V

XL1509 OUT- (GND)
    |
    +---- STM32 BlackPill GND
    |
    +---- Flywoo ELRS GND
```

### Uwagi montażowe

- Przed podłączeniem STM32 i ELRS ustawić 5.0 V.
- Sprawdzić napięcie i polaryzację multimetrem.
- Zweryfikować stabilność napięcia pod obciążeniem.
- Wszystkie urządzenia muszą mieć wspólną masę GND.
- ESC jest zasilany bezpośrednio z LiPo 4S.
- XL1509 zasila elektronikę sterującą, nie silniki.
- Zapewnić izolację płytki i zabezpieczenie przed drganiami.

---

## 13. Kondensator wejściowy ESC

### Kondensator low-ESR

| Parametr | Wartość |
|---|---|
| Typ | elektrolityczny low-ESR |
| Pojemność | 470 µF (kondensator z zestawu SpeedyBee) |
| Napięcie znamionowe | 35 V |
| Montaż | równolegle do BAT+ i BAT- ESC |
| Dokumentacja | instrukcja SpeedyBee, s. 4 i 12; producent zaleca montaż ze względu na skoki napięcia przy włączaniu |

### Połączenia kondensatora

| Kondensator | Połączenie |
|---|---|
| + | ESC BAT+ |
| - | ESC BAT- |

---

## 14. Dzielnik napięcia VBAT do ADC

### Dzielnik pomiarowy baterii 4S

| Parametr | Wartość przykładowa |
|---|---|
| Wejście | VBAT 4S, maks. 16.8 V |
| Wyjście | ADC STM32, maks. 3.3 V |
| Rezystor górny | 100 kΩ |
| Rezystor dolny | 20 kΩ |
| Napięcie ADC przy 16.8 V | ok. 2.8 V |
| Kondensator filtrujący | 100 nF do GND, opcjonalnie |

### Połączenia dzielnika

| Punkt | Połączenie |
|---|---|
| VBAT | rezystor 100 kΩ |
| Punkt środkowy | ADC BlackPill |
| Punkt środkowy | kondensator 100 nF do GND, opcjonalnie |
| GND | rezystor 20 kΩ |

---

## 15. Moduł telemetrii do stacji naziemnej

[Seeed Studio XIAO ESP32-C3 (Botland)](https://botland.com.pl/xiao/21859-seeed-xiao-esp32-c3-wifibluetooth-seeedstudio-113991054.html) dodano do projektu jako moduł do przesyłania danych telemetrycznych drogą radiową (RF) do naziemnej stacji kontroli (GCS). Dane z BlackPill trafiają do modułu przez jednokierunkowy UART, niezależnie od łącza sterowania ELRS.

| Źródło | XIAO ESP32-C3 |
|---|---|
| BEC `5V` | `5V` (zasilanie) |
| BlackPill `PA2` (`USART2_TX`) | `D7` (`GPIO20`, UART RX) |
| Wspólna masa BEC i BlackPill | `GND` |

UART: **115 200 baud, 8N1, logika 3,3 V**. BlackPill wysyła do 20 obiektów JSON na sekundę (NDJSON). Każdy obiekt zajmuje jedną linię zakończoną `\n`, bez spacji i dodatkowych logów:

```text
{"timestampMs":12345,"roll":1.25,"pitch":-0.50,"yaw":180.00,"altitude":1.40,"batteryVoltage":0.00,"isArmed":true,"failsafe":false}
```

- `timestampMs` to `millis()` jako `uint32_t`; zeruje się przy restarcie i zawija po około 49,7 dniach.
- `roll` i `pitch` to kąty w stopniach z akcelerometru. Podczas przyspieszania nie są wiarygodnym pomiarem orientacji.
- `yaw` to przybliżony kurs magnetyczny w stopniach (`0.00`–`359.99`) z kompensacją przechyłu. Zakłada zgodne osie MPU6050 i magnetometru. Dla zamontowanego QMC5883P stosuje wstępną korektę X/Y; brak kalibracji Z i korekty deklinacji.
- `altitude` to wysokość barometryczna w metrach względem pierwszego poprawnego pomiaru ciśnienia po uruchomieniu.
- `batteryVoltage` ma tymczasowo wartość `0.00`; brak odczytu napięcia. Brak pomiaru, `NaN` i nieskończoność również są zastępowane przez `0.00`.
- `isArmed` oznacza odblokowanie sterowania gazem; `failsafe` oznacza brak aktualnego, poprawnego sygnału gazu z RC. Obie flagi to JSON-owe `true` lub `false`.

Ten szkic działa na BlackPill. Firmware XIAO musi odbierać wiersze z `D7` i przekazywać je radiowo do stacji naziemnej; kod tego mostu nie jest częścią repozytorium.

---

## 16. Zbiorczy schemat połączeń

```text
Bateria 4S XT60
  |
  +--> ESC BAT+ / BAT-
  |       |
  |       +--> Silnik 1 -> M1
  |       +--> Silnik 2 -> M2
  |       +--> Silnik 3 -> M3
  |       +--> Silnik 4 -> M4
  |
  +--> BEC 5V
          |
           +--> BlackPill 5V
           +--> ELRS 5V
           +--> XIAO ESP32-C3 5V

ESC GND ----------- BlackPill GND
BEC GND ----------- BlackPill GND
ELRS GND ---------- BlackPill GND

BlackPill GND ----- MPU6050 GND / BMP280 GND / magnetometr GND

BlackPill PA6 ----- ESC S1
BlackPill PA7 ----- ESC S2
BlackPill PB0 ----- ESC S3
BlackPill PB1 ----- ESC S4

BlackPill 3V3 ----- MPU6050 VCC
BlackPill 3V3 ----- BMP280 VCC
BlackPill 3V3 ----- magnetometr VCC

BlackPill PB7 (SDA) ----- MPU6050 SDA / BMP280 SDA / magnetometr SDA
BlackPill PB6 (SCL) ----- MPU6050 SCL / BMP280 SCL / magnetometr SCL

ELRS TX ----------- BlackPill PB3 (USART1_RX)
ELRS RX ----------- BlackPill PA15 (USART1_TX)

BlackPill PA2 (USART2_TX) --> XIAO ESP32-C3 D7 (UART RX)
BlackPill GND -------------- XIAO ESP32-C3 GND

ESC VBAT ---------- dzielnik napięcia ------- BlackPill ADC (opcjonalnie)

Kondensator + ----- ESC BAT+
Kondensator - ----- ESC BAT-
