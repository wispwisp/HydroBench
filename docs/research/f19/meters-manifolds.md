# F19 research: water meters with a pulse output, more manifold sizes

All sources accessed 2026-12-24. Only the makers' own sites count as evidence. Quotes are verbatim (Russian), with the URL and the page or table. "Derived" marks a number I calculated; the maker does not state it.

---

## 1. DN15 meters with a pulse output, 110 mm, ¾″ male ends

**Short answer.**
- **Valtec VLF-15U-IL.110** is the only verified product that matches today's meter form. It is the pulse-output version of the VLF-15U-L.110 and shares its passport (VLF-0824), so the body, ends, length, rating and pressure loss are identical: DN15, 110 mm, G¾″ male on both ends, PN 1.6 MPa (16 bar), 0.25 bar at 1.5 m³/h (Kv 3.0, derived). It is for cold and hot water (+5…+90 °C). It gives 10 L per pulse through a reed switch ("геркон", a passive dry contact) on a 4-wire cable 1 m long that also works with NAMUR.
- Other current Valtec pulse articles: **VLF-15U-IL** (80 mm, no nut connectors) and **VLF-15U-I** (80 mm, sold with nut connectors). **VLF-R-I** and **VLF-R-IL** are on Valtec's archive list (discontinued). "VLF-15C-I" was not found. Only an old passport (ПС-0402РУ) mentions the VLF-C (cold) and VLF-W (hot) models.
- Article name of the existing catalog meter: on valtec.ru the 110 mm meter without nut connectors is **VLF-15U-L.110**; the 80 mm one is VLF-15U-L.80.
- **Stout**: sells no water meters (not found on stout.ru).
- **Gidrolock**: sells no water meters (not found on gidrolock.ru).
- **Neptun**: sells one meter, an electronic meter made by "Пульсар" under the NEPTUN trade mark. It has an **RS-485 output, not a pulse output**. Data: DN15, 80 or 110 mm, G¾″ meter thread, 1.6 MPa. Recorded below for completeness.
- **Controllers that read pulse meters** (the maker says so):
  - Gidrolock **Standard Wi-Fi** (Radio Wi-Fi, Radio Wi-Fi RS-485), **Standard DIN Radio Wi-Fi** and **Premium Plus Radio Wi-Fi**: 2 meters on inputs INP1/INP2, pulse rate up to 1 Hz, litres per pulse set in the app. The Premium Plus product page also claims pulse meters.
  - Neptun **Smart+** (kits **Profi Smart+**, **Bugatti Smart+**) with the expansion module "Модуль расширения Neptun Smart. Счётчики воды": 2 pulse or NAMUR meters per module.
  - Neptun **Smart Evo** reads only Neptun's own RS-485 electronic meters.
  - **Аквасторож**: none. The manuals for Эксперт, Эксперт+, Классика and Классика+ never mention meters.

### 1.1 Valtec VLF-15U-IL.110 (meter with a pulse output, no nut connectors, 110 mm)

| Field | Value | Source |
|---|---|---|
| Brand | Valtec | |
| Series (EN) | VLF universal vane water meter, pulse output | |
| Model / article | **VLF-15U-IL.110** (sibling: VLF-15U-IL = 80 mm) | product page, article table |
| Ends | G¾″ **male** both ends | passport table 2 row 15; price list "НР-НР" |
| Length | 110 mm (170 mm with nut connectors) | passport row 26; product page |
| Rating | PN 1.6 MPa = 16 bar | passport table 2 row 2 |
| Pressure loss | 0.025 MPa (0.25 bar) at nominal 1.5 m³/h; 0.1 MPa (1.0 bar) at max 3.0 m³/h → **Kv 3.0 (derived; both points give 3.0)** | passport rows 3.4, 3.5, 8.1, 8.2 |
| Litres per pulse | 10 L | passport row 19; §7.5 |
| Output | reed switch, passive dry contact; 4 wires (relay mode or NAMUR); cable 4×0.11 mm², 1 m; max 100 mA / 24 V | passport §7.1–7.4, rows 20–23 |
| Cold / hot | both (U = cold and hot), +5…+90 °C | passport §2.1, §3.3 |
| Kazakhstan | product page links a KZ type-approval certificate | product page |

Quotes:
- Product page https://valtec.ru/catalog/pribory_ucheta/schetchiki_dlya_vody/vodoschetchik_universalnyj_s_impulsnym_vyhodom_novyj_bez_sgonov.html (article table): "Водосчетчик универсальный с импульсным выходом без сгонов . VLF-15U-IL" / "Условный диаметр модели – 1/2"; номинальный расход воды – 1,5 куб. м/ч. Длина прибора – 80 или 110 мм. Резьба присоединительных патрубков – 3/4"." / "VLF-15U-IL | 1/2", 80 мм" / "VLF-15U-IL.110 | 1/2", 110 мм". The page links the passport `/document/technical/VLF-0824.pdf` and "Сертификат о признании утверждения типа средств измерения в Республике Казахстан" (https://valtec.ru/document/technical/VLF-sert-kz.PDF).
- Passport ПС-47457, https://valtec.ru/document/technical/VLF-0824.pdf:
  - p.1 §2.1: "Счетчики предназначены для измерения расхода холодной питьевой воды и горячей сетевой воды … при давлении до 1,6 МПа и диапазоне температур от +5 ºС до +90ºС."
  - p.2 §3.3 (designation): "VLF – U (I) ( L ) 15 (3/4) - 1,5- 110 … 2- U – для холодной и горячей воды; 3- I – наличие импульсного выхода; 4- L –счетчик без комплектации полусгонами; … 6- присоединительная наружная резьба корпуса в дюймах; … 8- монтажная длина в мм"
  - p.2 table 2, column VLF-15-1,5: "2 Номинальное давление, PN МПа 1,6"; "3.4 - номинальный Gном … м3/час 1,5 (1,5)"; "3.5 -максимальный Gmax … м3/час 3,0 (3,0)"; "8.1. -при номинальном расходе ΔРном МПа (бар) 0,025 (0,25)"
  - p.3 table 2: "8.2. - при максимальном расходе ΔРмакс МПа (бар) 0,1 (1,0)"; "15 Присоединительная наружная резьба корпуса дюймы G3/4""; "19 Вес импульса (для счетчиков с импульсным выходом) дм3/имп. 10"; "20 Максимальный коммутируемый ток мА 100"; "21 Максимальное коммутируемое напряжение В 24"; "22 Сечение кабеля шт. х мм2 4х0,11"; "23 Длина кабеля м 1"; "26 Длина мм 80(140); 110 (170)"
  - p.4 note 8: "Цифра в скобках обозначает длину счетчика с установленными полусгонами." Note 7: "При установке обратного клапана в присоединительный полусгон потери давления по таблице 2 п. 8 – увеличиваются на 20%."
  - p.6 §7.1: "Импульсный выход основан на воздействии магнитного поля постоянного магнита на геркон … Геркон формирует пассивный выходной сигнал («сухой контакт»)". §7.2: "Импульсный выход решен по 4-х проводной схеме … как к обычным релейным считывающим устройствам, так и к устройствам, поддерживающих стандарт NAMUR". §7.4: "Для присоединения по релейной схеме провода 2 (серый) и 3 (синий) не используются. Сигнал передается по проводам 1(белый) и 4 (красный)". §7.5: "Датчик выдает один полный импульс при прохождении 10 л жидкости."
- Price list https://valtec.ru/document/Price_VALTEC_2025.pdf, PDF p.196 (printed 194), table VLF-U-I: "VLF-UIL15-110 без сгонов 110 15 90 1,5 408" and "Водосчетчик квартирный универсальный с импульсным выходом тахометрический, для холодной и горячей воды, НР-НР". The price list spells the articles differently (VLF-UIL15-110) from the product page (VLF-15U-IL.110).

### 1.2 Other Valtec pulse articles
- **VLF-15U-I**: 80 mm, with nut connectors. https://valtec.ru/catalog/pribory_ucheta/schetchiki_dlya_vody/vodoschetchik_universalnyj_s_impulsnym_vyhodom_novyj.html: "VLF-15U-I | 1/2", 80 мм" / "Длина прибора без сгонов – 80 мм. Резьба присоединительных патрубков – 3/4"." Same passport VLF-0824. There is no 110 mm article with nut connectors.
- **Archived** (Valtec archive page https://valtec.ru/catalog/archive/arhiv_modelej_vyvedennyh_iz_assortimenta.html): "Водосчетчик универсальный с импульсным выходом (VLF-R-I)", "… без сгонов (VLF-R-IL)", "Водосчетчик универсальный с проводными и беспроводными интерфейсами передачи данных (VLF-15U-IRS)".
- **Not pulse, for reference**: VLF-U-15-3.110.LW / .RS / .MB / .WM / .NT are electronic meters with LoRaWAN, RS-485, M-Bus, WM-Bus or NB-IoT outputs (price list 2025, PDF p.197).
- **Non-pulse catalog item**: https://valtec.ru/catalog/pribory_ucheta/schetchiki_dlya_vody/vodoschetchik_universalnyj_novyj_bez_sgonov.html: "VLF-15U-L.110 | 1/2", 110 мм", "VLF-15U-L.80 | 1/2", 80 мм".

### 1.3 Stout and Gidrolock meters: none
- Stout: stout.ru has no metering category; the top-level catalog list at https://stout.ru/catalog/ has none. A site search for "счетчик" returns nothing (the search page errors with 0 results). A search for "счетчик воды" returns only flexible hoses.
- Gidrolock: https://gidrolock.ru/search/index.php?q=счетчик says "По запросу «счетчик» найдено: 0". There is no meter category in the catalog.

### 1.4 Neptun electronic meter (RS-485, **not** a pulse output)
- Page: https://teploluxe.ru/catalog/zashchita-ot-protechek-vody/elektronnye-schetchiki/product/elektronnyy-schetchik-neptun/. Variants "15 мм" and "20 мм"; "Подключение к модулю по протоколу RS485"; "Давление измеряемой среды е более 1,6 МПа" (sic). No article code is shown.
- Passport ЮТЛИ.407223.007 РЭ, https://teploluxe.ru/upload/iblock/1d0/d5l1957grvlofx10vy8hk7rt9sx92tjx.pdf:
  - p.1: "Счетчики воды электронные «Пульсар» (торговая марка «NEPTUN»)"; "1.6 Счетчики поставляются с интерфейсом RS-485."; "Потеря давления при qmax, МПа, не более 0,1"; "Максимальный расход, qmax, м3/ч 3,0" (DN15). That gives Kv ≥ 3.0 (derived; the loss is an upper bound).
  - Temperatures: cold model "от 0 °С до плюс 40 °С", universal model "от 0 °С до плюс 95 °С".
  - Appendix 1: "Ду 15 15 20 / Монтажная длина, L мм 80 110 130 / Резьба счётчика воды, G 3/4 3/4 1 / … Высота, H мм 75 75 80". The appendix gives only the thread size, not its gender.

### 1.5 Leak-protection controllers that read pulse meters
**Gidrolock (yes, models with Wi-Fi)**
- Standard Wi-Fi passport, https://gidrolock.ru/upload/iblock/fe2/lk11rot5lgkfmawpd7dup0k8zr1sawlp/25_Z_0156_Standart_WiFi_32str-aktualnyy.pdf
  - p.2: "Входы проводных датчиков блоков управления Gidrolock Standard Wi-Fi могут быть переключены в режим подсчёта импульсов от счётчиков расхода воды." The models covered are "Radio Wi-Fi, Radio Wi-Fi RS-485".
  - p.3: "Возможность контроля расхода воды от двух счётчиков воды."
  - p.24: "Входы проводных датчиков INP1 и INP2 могут работать в одном из двух режимов: контроль протечки или счётчик импульсов … Также необходимо установить множитель импульс/литр."
  - p.25: "Регистрация импульсов происходит при замыкании соответствующего входа INP1 или INP2 с общим проводом GND. Частота импульсов не должна превышать 1 Гц."
  - Product page: https://gidrolock.ru/catalog/bloki_upravleniya/blok_upravleniya_standard_wi_fi/
- Standard DIN Radio Wi-Fi passport, https://gidrolock.ru/upload/iblock/735/tbw8d0ht9rp6tu7y7next8rv4b59khbt/Pasport-Standard-DIN-Radio-Wi_Fi-_RS_485_-_A6_-ot-26_02_25-_1_.pdf
  - p.2: "У блоков управления Gidrolock Standard DIN с интерфейсом Wi-Fi входы проводных датчиков могут быть переключены в режим подсчёта импульсов от счётчиков расхода воды."
  - p.3: "Возможность контроля расхода воды от двух счётчиков воды."
  - pp.22–23: the same INP1/INP2 text and the 1 Hz limit.
  - Product page: https://gidrolock.ru/catalog/bloki_upravleniya/blok-upravleniya-standard-din-radio-wifi/
- Premium Plus Radio Wi-Fi passport, https://gidrolock.ru/upload/iblock/e82/yiyubhtyvslisl1ws0h1l2nhf5a8zfh7/pasport-PREMIUM-PLUS-RADIO-WIFI.pdf
  - p.24: "Первые два входа проводных датчиков INP1 и INP2 могут работать в одном из двух режимов: контроль протечки или счётчик импульсов." and "Частота импульсов не должна превышать 1 Гц."
- Premium Plus (product page only): https://gidrolock.ru/catalog/bloki_upravleniya/blok-upravleniya-gidrolock-premium-s-akkumulyatorom/ says "Также предусмотрено подключение импульсных счетчиков воды." The category page https://gidrolock.ru/catalog/bloki_upravleniya/ says "Отличительные особенности GIDROLOCK Premium Plus — возможность резервного питания от аккумулятора Li-Ion и подключения импульсных счетчиков воды." The text of its passport (Pasport_PremiumPlus_new_1_.pdf, 12 MB) does not mention meters, so this is unconfirmed by a passport.
- Compatibility (derived): the VLF at its 3.0 m³/h maximum gives 1 pulse per 12 s (0.083 Hz), well below the 1 Hz limit.

**Neptun (yes, Smart+ with the meter expansion module)**
- Smart+ manual (Profi Smart+ / Bugatti Smart+), https://teploluxe.ru/upload/iblock/7e5/a6mqdecq83m6msa2vxxj90vso8ikz3ox.pdf, p.17: "10. Модули расширения: В слот №1 установлен: Модуль расширения. Счетчики. Для подключения импульсных счетчиков и счетчиков NAMUR. На плате расположены 4 зажимных клеммы. Поддерживает подключение 2 счетчиков. *Импульсные счетчики в комплект не входят"
- Module page (Артикул 1С 100035644300): https://teploluxe.ru/catalog/zashchita-ot-protechek-vody/dopolnitelnaya-apparatura/product/modul-rasshireniya-neptun-smart-schyetchiki-vody/
  - "Модуль подключения счетчиков предназначен для считывания показаний с приборов учета расхода воды … К одному модулю расширения можно подключить до 2 счетчиков."
  - "Модуль расширения поддерживает работу со счетчиками с выходом по стандарту NAMUR (настраивается через приложение)."
  - "Обновление показаний со счетчиков происходит каждые 10 минут."
- Smart+ Tuya page: https://teploluxe.ru/catalog/zashchita-ot-protechek-vody/moduli-upravleniya/product/modul-upravleniya-neptun-smart-plus-tuya/ ("Снятие показаний счетчиков через приложение").
- Smart Evo: https://teploluxe.ru/catalog/zashchita-ot-protechek-vody/moduli-upravleniya/product/modul-upravleniya-neptun-smart-evo/ says "Подключение электронных счетчиков NEPTUN с функцией ELP". These are the RS-485 meters; pulse support is not stated.
- Module "Нептун – умный дом с Алисой": its Modbus map https://teploluxe.ru/upload/iblock/b63/ydsxvz15klwr1vpas1kfdpbitgklfveq.pdf (register 0004, "Конфигурация входа проводных датчиков, линия 1") lists "0x03 — импульсный счетчик" as a line mode, with registers for "значения импульсного счетчика, линия 1/2…". The product page itself only names "Подключение электронных счетчиков NEPTUN". Weak evidence for pulse support.

**Аквасторож (not found)**
- The manuals for Эксперт, Эксперт+, Классика and Классика+ do not contain "счетч", "расходомер", "учёт" or "импульсн…", except for "короткий импульс", which is the controller's own relay output. Files:
  - https://xn--80aafrr0aaphk.xn--p1ai/assets/pdfs/expert.pdf
  - https://xn--80aafrr0aaphk.xn--p1ai/assets/pdfs/expertplus.pdf
  - https://xn--80aafrr0aaphk.xn--p1ai/assets/pdfs/classic.pdf
  - https://xn--80aafrr0aaphk.xn--p1ai/assets/pdfs/classicaplus.pdf
  - https://xn--80aafrr0aaphk.xn--p1ai/assets/pdfs/instrukcziya_3_23_sajt.pdf

---

## 2. More sizes of today's manifold section (¾″ F in, ¾″ M out, ½″ M outlets, each with a ball valve)

**Short answer.**
- **Valtec VTc.580.N** comes only with **2 or 3 outlets**, in a ¾″ body (0502, 0503) or a 1″ body (0602, 0603). **No 4-outlet article exists. That refutes the 4-outlet VTc.580, three ways:**
  1. the product page lists 4 articles;
  2. the dimension drawing shows 4 articles;
  3. the 2025 price list shows only 2 and 3 outlets.
  The archive has no VTc.580 either.
- **Stout** comes with **2, 3 or 4 outlets in a ¾″ body** and **2 or 3 outlets in a 1″ body**. There are four series that differ only in handle colour and seal:
  - SMB 6200: red handles;
  - SMB 6201: blue handles;
  - SMB 6210: red handles, extra EPDM o-ring;
  - SMB 6211: blue handles, extra EPDM o-ring.
  So a **4-outlet section exists only at Stout**: SMB 6200-341204, SMB 6201-341204, SMB 6210-341204, SMB 6211-341204.
- **No 5- or 6-outlet ball-valve section** was found on any maker site.
- **1″ bodies with ½″ outlets**: Valtec VTc.580.N.0602 and .0603; Stout SMB 62x0/62x1-011202 and -011203. Their end threads are 1″, so they do not fit today's ¾″ chain.
- **1″ bodies with ¾″ outlets**: only with eurocone outlets (Valtec VTc.580.NE.0602 and .0603); see question 3. There is no ¾″ plain-thread outlet version.
- Ratings: both brands give 10 bar.
- Kv: Stout states Kvs 1.151 per outlet. Valtec states Kv 2.7 (passport) and "Kvs 2,7 (3/4”), 3,3 (1”)" (product page) without saying what it is measured across.

### 2.1 Table (all from the makers' documents)

| Brand | Article | Body | Outlets | Length L, mm | Height, mm | Spacing, mm | Rating | Kv |
|---|---|---|---|---|---|---|---|---|
| Valtec | VTc.580.N.0502 | ¾″ | 2 × ½″ M | 93.5 | 70.5 | 36 | 10 bar | 2.7 |
| Valtec | VTc.580.N.0503 | ¾″ | 3 × ½″ M | 129.5 | 70.5 | 36 | 10 bar | 2.7 |
| Valtec | VTc.580.N.0602 | 1″ | 2 × ½″ M | 95.5 | 76.5 | 36 | 10 bar | 3.3 (page) |
| Valtec | VTc.580.N.0603 | 1″ | 3 × ½″ M | 131.5 | 76.5 | 36 | 10 bar | 3.3 (page) |
| Stout | SMB 6200 / 6201 / 6210 / 6211 -341202 | ¾″ | 2 × ½″ M | 86.5 | not stated (H = 33.5) | 37 | 10 bar | 1.151 per outlet |
| Stout | … -341203 | ¾″ | 3 × ½″ M | 123.5 | not stated | 37 | 10 bar | 1.151 |
| Stout | … **-341204** | ¾″ | **4** × ½″ M | **160.5** | not stated | 37 | 10 bar | 1.151 |
| Stout | … -011202 | 1″ | 2 × ½″ M | 93 | not stated (H = 36.5) | 37 | 10 bar | 1.151 |
| Stout | … -011203 | 1″ | 3 × ½″ M | 130 | not stated | 37 | 10 bar | 1.151 |

The "…" rows apply to all four series: SMB 6200, 6201, 6210 and 6211.

Stout drawing letters (passport 4.2), read from the drawing:
- L: overall length;
- A: outlet spacing;
- B: inlet end to the first outlet axis (24 mm for ¾″);
- C: last outlet axis to the outlet end (25.5 mm for ¾″);
- l / l1: thread lengths (13.5 mm);
- H: a vertical dimension of the outlet branch. It is not the overall height.

### 2.2 Evidence: Valtec VTc.580
- Product page https://valtec.ru/catalog/kollektornye_sistemy/kollektory_dlya_vody/kollektor_s_otsekayushimi_kranami_vtc580n.html:
  - "Имеет выходы диаметром 1/2" с наружной резьбой. На каждом выходе предусмотрен отсекающий шаровой кран … Диаметр коллектора – 3/4 или 1", резьба – внутренняя/наружная. … Рабочая температура – до 110 °С, давление – до 10 бар."
  - Table: "Условная пропускная способность, Kvs, м3/ч | 2,7 (3/4”), 3,3 (1”)"; "Расстояние между осями выходов, мм | 36".
  - Articles: "VTc.580.N.0502 | 3/4", 2 х 1/2"", "VTc.580.N.0503 | 3/4", 3 х 1/2"", "VTc.580.N.0602 | 1", 2 х 1/2"", "VTc.580.N.0603 | 1", 3 х 1/2"". There is no 0504 or 0604.
- Passport ПС-47599-1, https://valtec.ru/document/technical/VTc.580.pdf:
  - p.1: "VTc.580.N –коллекторы с выходами стандарта «конус» (1/2"НР)"; "Коллекторы снабжены промышленными шаровыми кранами".
  - p.2 table: "1 Номинальное давление, PN МПа 1,0"; "8 Пропускная способность, Kv м3/час 2,7".
  - p.3 drawings: "Артикул VTc.580.N.0502" with G 3/4 / G 3/4, 93,5, 70,5, 36, 27; "Артикул VTc.580.N.0503" with 129,5, 70,5, 36, 36, 27; "Артикул VTc.580.N.0602" with G 1, 95,5, 76,5.
  - p.4: "VTc.580.NE.0603", 131,5, 77,5. The weight table lists "VTc.580.N.0502" twice (391 g and 543 g); the second is evidently the 0503 (the price list gives "3 вых. х 3/4” х 1/2”К 543").
- Dimension drawing https://valtec.ru/document/technical/drawing/VTc.580.N/VTc.580.N.pdf: only VTc.580.N.0502, .0503, .0602 and .0603. It gives L 93,5 / 129,5 / 95,5 / 131,5 and heights 70,5 (¾″) / 76,5 (1″). The drawing shows the male spigot on the left and the female end on the right, mirrored relative to the app.
- Price list https://valtec.ru/document/Price_VALTEC_2025.pdf, PDF p.66: "VTc.580.N Коллектор с отсечными кранами латунный (CW617N), никелированный, с выходами стандарта конус (НР-ВР-выходы К)". Sizes: "2 вых. х 3/4” х 1/2”К 391", "3 вых. х 3/4” х 1/2”К 543", "2 вых. х 1” х 1/2”К 427", "3 вых. х 1” х 1/2”К 566". Also "Рабочее давление, МПа 1,0".

### 2.3 Evidence: Stout SMB 62xx
- Passport, edition 3 of 17.05.2021, https://stout.ru/upload/iblock/013/246j390ngefgg4jg3ylv4z69ipkhlpxt/kollektory_tip_smb_62hh_teh_pasport_17_05_2021.pdf:
  - p.2: "Распределительные коллекторы могут иметь два, три или четыре выхода с наружной резьбой 1/2". Коллекторы на выходах укомплектованы встроенными шаровыми кранами."
  - p.3 (3.2): "Максимальное рабочее давление Рраб, бар 10"; "Пропускная способность отводов, Kvs, м3/ч 1,151".
  - p.3 (4.1): "SMB-6200-341204 3/4" 4 … красный", "SMB-6201-341204 3/4" 4 … синий".
  - p.3 (4.2), columns L A B C l/l1 H: "SMB-6200-341204 красный 160,5 37 24 25,5 13,5 33,5 3/4" 3/4" … 4 0,663", "SMB-6200-011202 красный 93 37 27 29 17 36,5 1" 1" 2 0,389".
- Passport, edition 4 of 24.04.2023 (adds SMB 6210/6211), https://stout.ru/upload/iblock/76c/di1ynrwllmv2w2bcixcsphb3f6nwb4nc/%D0%9A%D0%BE%D0%BB%D0%BB%D0%B5%D0%BA%D1%82%D0%BE%D1%80%D1%8B%20%D1%82%D0%B8%D0%BF%20SMB-62%D1%85%D1%85%20%D0%A2%D0%B5%D1%85%20%D0%BF%D0%B0%D1%81%D0%BF%D0%BE%D1%80%D1%82%2024.04.2023.pdf:
  - Nomenclature: "SMB 6210 341204 3/4" 4", "SMB 6211 341204 3/4" 4", plus -341202, -341203, -011202 and -011203 in each series.
  - The dimension table puts SMB 6200 and SMB 6210 (and 6201 and 6211) on the same rows.
  - p.2: "5* Уплотнительное кольцо EPDM PEROX 70 … *Только для артикулов SMB-6210/SMB-6211".
  - p.3: "Максимальное рабочее давление Рраб, бар 10", "Пропускная способность отводов, Kvs, м3/ч 1,151".
- Product pages (characteristics block): "Тип резьбы внутренняя/наружная", "Межосевое расстояние, мм 37", "Макс. рабочее давление, бар 10", "Количество выходов (шт) 4".
  - SMB 6200 341204: https://stout.ru/catalog/kollektory-i-nasosno-smesitelnye-uzly/kollektory-dlya-vodosnabzheniya/stout-kollektor-s-sharovymi-kranami-34-4-otvoda-12-krasnye-ruchki/
  - SMB 6210 341204: https://stout.ru/catalog/kollektory-i-nasosno-smesitelnye-uzly/kollektory-dlya-vodosnabzheniya/stout-smb-6210-341204-stout-kollektor-s-sharovymi-kranami-34-4-otvoda-12-krasnye-ruchki/
  - Blue-handle pages: `…/stout-kollektor-s-sharovymi-kranami-34-4-otvoda-12-sinie-ruchki/` and `…/stout-smb-6211-341204-stout-kollektor-s-sharovymi-kranami-34-4-otvoda-12-sinie-ruchki/` (same catalog path).
- Category listing https://stout.ru/catalog/kollektory-i-nasosno-smesitelnye-uzly/kollektory-dlya-vodosnabzheniya/ (pages 1–2): ball-valve sections exist only as ¾″ × 2/3/4 and 1″ × 2/3 outlets. There is no 5 or 6, and no 1″ × 4.

### 2.4 Other brands (ball-valve sections with ½″ M outlets): none verified
- Giacomini (ru.giacomini.com): the water-supply sections R585CS have screw-down shut-off valves ("Запорные краны с ручным маховиком") and ¾″ eurocone outlets, so they are not today's form. Listed under question 3.
- Rommer (rommer.ru): the catalog lists only stainless-steel manifolds; no brass sections with ball valves.
- Itap (itap.it): only the manifold accessories catalog was reachable (it offers a ball-valve kit "098RSK Kit valvole a sfera diritte"). The manifold catalog itself returned 404.
- Shop-only leads, not confirmed on a maker site:
  - Hoobs HB-6200R6H0504B3A (3 outlets);
  - ZEISSLER ZSc.403.0503E (3/4″ × 3/4″, 3 outlets);
  - Terma 14004 (5 ball valves, but 16 mm compression outlets).

---

## 3. Other manifold forms common in flats (brief list)

**Sections without valves (½″ outlets)**
- Valtec **VTc.500.N** (½″ male "конус" outlets, 16 bar, spacing 36): VTc.500.N.0502 / .0503 / .0504 (¾″ × 2/3/4) and VTc.500.N.0602 / .0603 / .0604 (1″ × 2/3/4). https://valtec.ru/catalog/kollektornye_sistemy/kollektory_dlya_vody/kollektor_s_narujnoj_rezboj_vtc500n.html. Passport https://valtec.ru/document/technical/VTc.500.N.pdf
- Valtec **VTc.550.N** (½″ female outlets, 16 bar): VTc.550.N.0502 / .0503 / .0504 / .0602 / .0603 / .0604. https://valtec.ru/catalog/kollektornye_sistemy/kollektory_dlya_vody/kollektor_s_vnutrennej_rezboj_vtc550n.html
- Caleffi 349350 ("COLLETTORE 3/4X5 1/2F I.35": ¾″ body, 5 × ½″ female, spacing 35, no valves). https://www.caleffi.com/sites/default/files/media/external-drawing/349350%20%28pdf%29.pdf. Whether it is sold in Russia/KZ was not checked.
- Stout: no valve-less water-supply sections are listed on stout.ru.

**Sections with ¾″ eurocone outlets**
- Valtec **VTc.580.NE** (ball valves, 1″ body, 10 bar, page Kvs 3,3): VTc.580.NE.0602 / .0603. https://valtec.ru/catalog/kollektornye_sistemy/kollektory_dlya_vody/kollektor_s_otsekayushimi_kranami_pod_evrokonus_vtc580ne.html. Passport https://valtec.ru/document/technical/VTc.580.pdf
  - Spacing: the page says 36; the 2025 price list says 40.
- Valtec **VTc.500.NE** (no valves, 1″, 16 bar, spacing 40): VTc.500.NE.060502 / 060503 / 060504. https://valtec.ru/catalog/kollektornye_sistemy/kollektory_dlya_vody/kollektor_c_narujnoj_rezboj_pod_evrokonus_vtc500ne.html
- Valtec **VTc.560.NE** (shut-off valves, 1″): VTc.560.NE.060502 / 060503 / 060504. https://valtec.ru/catalog/kollektornye_sistemy/kollektory_dlya_vody/kollektor_s_reguliruyushimi_ventilyami_i_komplektom_ruchek_vtc560ne.html
- Valtec **VTc.570.NE** (regulating valves, 1″): VTc.570.NE.0602 / .0603 / .0604. https://valtec.ru/catalog/kollektornye_sistemy/kollektory_dlya_vody/kollektor_s_reguliruyushimi_ventilyami_i_vyhodami_standarta_evrokonus.html
- Stout **SMB 6851** (shut-off valves, 10 bar, Kvs 2,1): SMB-6851-343402 / 343403 / 343404 (¾″) and SMB-6851-013402 / 013403 / 013404 (1″). Passport https://stout.ru/upload/iblock/a6e/kpkkgf055im6bf03makkdwd2v1syz6yz/%D0%9A%D0%BE%D0%BB%D0%BB%D0%B5%D0%BA%D1%82%D0%BE%D1%80%D1%8B%20%D1%82%D0%B8%D0%BF%20SMB-6851%282%29%20%D0%A2%D0%B5%D1%85%20%D0%BF%D0%B0%D1%81%D0%BF%D0%BE%D1%80%D1%82%2017.05.2021.pdf ("Коллекторы распределительные с запорными клапанами").
- Stout **SMB 6850** (regulating and shut-off valves, 16 bar, Kvs 2,5, spacing 45): SMB-6850-343402 / 343403 / 343404 and SMB-6850-013402 / 013403 / 013404. Passport https://stout.ru/upload/iblock/618/x5ngn8rvjudjjs1n75hxkoo3qa1943s7/%D0%9A%D0%BE%D0%BB%D0%BB%D0%B5%D0%BA%D1%82%D0%BE%D1%80%D1%8B%20%D1%82%D0%B8%D0%BF%20SMB-6849%2850%29%20%D0%A2%D0%B5%D1%85%20%D0%BF%D0%B0%D1%81%D0%BF%D0%BE%D1%80%D1%82%2017.05.2021.pdf
- Giacomini **R585CS** (shut-off valves with handwheels, 10 bar, spacing 40, Kv 2,54 for ¾″ and 2,95 for 1″): R585CSX122 / 123 / 124 (G ¾″ × ¾″E, 2/3/4 outlets) and R585CSX142 / 143 / 144 (G 1″ × ¾″E). https://dam.giacomini.com/ru.giacomini.com/product_documentations/datasheets/R585CS.pdf

**One-piece 1″ manifolds for 2–4 lines**
- Valtec VTc.500.N.0602 / .0603 / .0604 (no valves, ½″ M); VTc.550.N.0602–0604 (½″ F); VTc.500.NE.060502–060504 (¾″ eurocone). URLs as above.
- Valtec VTc.580.N.0602 / .0603 (ball valves, 2–3 lines only); VTc.560.N.0602 / .0603 / .0604 (regulating valves, ½″ M; https://valtec.ru/catalog/kollektornye_sistemy/kollektory_dlya_vody/kollektor_s_reguliruyushimi_ventilyami_i_narujnoj_rezboj_vtc560n.html). VTc.570.N comes in ¾″ bodies only (0502–0504; https://valtec.ru/catalog/kollektornye_sistemy/kollektory_dlya_vody/kollektor_c_reguliruyushimi_ventilyami.html).
- Stout SMB-6851-011202 / 011203 / 011204 (shut-off valves, ½″) and SMB-6852-011202–011204 (flat-seal outlets); SMB-6850-011202–011204 (regulating). Passports as above.
  - Product page example: https://stout.ru/catalog/kollektory-i-nasosno-smesitelnye-uzly/kollektory-dlya-vodosnabzheniya/stout-kollektor-raspredelitelnyy-1-4-otvoda-12/ (SMB 6851, "Межосевое расстояние, мм 40", "Макс. рабочее давление, бар 10").
- Stout ball-valve 1″ sections: only 2–3 outlets (see question 2).

---

## Could not verify
- **Stout SMB 62xx overall height**: the passport gives only H = 33.5 mm (¾″) or 36.5 mm (1″) for the outlet branch, not the overall height. The 71 mm in today's catalog comes from Valtec (70.5).
- **What Valtec's VTc.580 Kv covers**: through the body or per outlet is not stated. The passport gives 2.7 for all sizes; the product page gives 2.7 for ¾″ and 3.3 for 1″.
- **Kv of the VLF meter**: derived from two Δp points, not stated as a Kv.
- **Neptun electronic meter**: no article code on teploluxe.ru, and the thread gender is not stated (only "Резьба счётчика воды, G 3/4"). It has no pulse output, so it is out of scope anyway.
- **Gidrolock Premium Plus (non-Wi-Fi)**: pulse-meter support is stated only on the product and category pages. Its passport text does not mention it.
- **Neptun Smart Evo and the "умный дом с Алисой" module**: support for third-party pulse meters is not stated in plain text. One register map lists a pulse mode.
- **Valtec 4-outlet VTc.580**: searched the product page, the dimension drawing, the 2025 price list and the archive. Not found, so it does not exist.
- **5- or 6-outlet ball-valve sections, and 1″ × 4 ball-valve sections**: not found on valtec.ru or stout.ru, and not found on any other maker site.
- **Itap water-supply manifolds**: the manifold catalog URL returned 404.
- **Caleffi and Itap in Russia/KZ**: whether they are sold there was not checked.
- **Other pulse meters** (Itelma WFK24.D110, Пульсар with a pulse output, Декаст): not checked on maker sites. itelma.ru's corporate site has no product catalog.
- **"VLF-15C-I"**: not found on valtec.ru.
