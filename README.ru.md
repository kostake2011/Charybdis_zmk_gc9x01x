# Charybdis 4x6 · ZMK · донгл с круглым экраном

**[English](README.md)** · Русский

Форк [choovick/zmk-config-charybdis](https://github.com/choovick/zmk-config-charybdis): беспроводная сплит-клавиатура **Charybdis 4x6** на ZMK, где центральным устройством работает **USB-донгл на nice!nano с круглым дисплеем GC9A01**. Экран показывает заряд обеих половин, связь, активный слой и Caps Lock. Сверху добавлены сглаживание трекбола, повышенная частота опроса сенсора и сервисный слой для прошивки.

<p align="center">
  <img src="docs/images/hero.jpg" alt="Charybdis с донглом" width="720">
</p>

## Что нового по сравнению с оригиналом

- Донгл на nice!nano с круглым экраном GC9A01 240×240 и собственным экраном статуса на LVGL.
- Частота отчётов трекбола поднята примерно с 62 до 125 Гц.
- Модули сглаживания: spike filter, ускорение указателя, инерционный скролл.
- BOOT-слой: вход в загрузчик любого из трёх устройств с клавиатуры, без кнопок на платах.
- Комбо разблокировки ZMK Studio и переключения игрового слоя.
- `build.yaml` ужат до того, что реально нужно: левая половина, правая половина (для донгла и без него), донгл, сброс настроек.

## Экран донгла

<p align="center">
  <img src="docs/images/dongle-screens.jpg" alt="Состояния экрана донгла" width="520"><br>
  <sub>Верхний ряд: слой BASE, BASE с включённым Caps Lock. Нижний ряд: левая половина офлайн, режим мыши.</sub>
</p>

| Элемент | Что показывает |
|---|---|
| Боковые дуги | Заряд левой и правой половины, заполняются снизу; зелёный, жёлтый, красный по уровню |
| Верх | Индикаторы связи каждой половины; красный крестик, если половина офлайн |
| Центр | Название активного слоя в плашке фиксированного размера; при потере связи надпись LINK LOST |
| Под названием слоя | Маленькая плашка режима мыши: MOUSE, SCROLL, SNIPE |
| Нижний ряд | Заряд L и R в процентах |
| Низ | Плашка CAPS |
| Простой | Через 5 минут бездействия поверх статуса появляется анимированный кот; любая клавиша возвращает статус |

Перерисовка пакетируется (задержка по умолчанию 250 мс), а поток дисплея работает с самым низким приоритетом, чтобы не мешать BLE, USB HID и трекболу.

Код экрана: [`src/status_screen.c`](src/status_screen.c), шилд: [`boards/shields/dongle_screen/`](boards/shields/dongle_screen/), настройки: [`dongle_nice_round.conf`](boards/shields/charybdis/dongle_nice_round.conf).

### Подключение экрана

Нумерация пинов как на Pro Micro (подписи на nice!nano).

| GC9A01 | nice!nano |
|---|---|
| SCL / SCK | 15 |
| SDA / MOSI | 16 |
| CS | 10 |
| DC | 9 |
| RES | 8 |
| VCC | 3V3 |
| GND | GND |
| BLK | 3V3 (подсветка всегда включена) |

SPI работает на 24 МГц. Если экран стоит вверх ногами, в [`dongle_screen.overlay`](boards/shields/dongle_screen/dongle_screen.overlay) раскомментируйте `orientation = "180"`. Если подсветка слишком яркая, можно включить резистор последовательно в линию BLK.

## Железо

| Устройство | Контроллер | Прошивка (shield) |
|---|---|---|
| Левая половина | nice!nano v2 | `charybdis_left` |
| Правая половина с трекболом PMW3610 | nice!nano v2 | `dongle_charybdis_right` |
| Донгл с экраном GC9A01 | nice!nano (в том числе клон) | `dongle_nice_round dongle_screen` |

В режиме донгла обе половины работают как периферия и подключаются к донглу. RGB в этой сборке нет, поэтому все `_rgb` варианты убраны из `build.yaml`. Список деталей, платы и STL корпуса: [docs/bom](docs/bom/readme.md).

## Подключённые модули

Все модули перечислены в [`config/west.yml`](config/west.yml).

| Модуль | Зачем |
|---|---|
| [zmkfirmware/zmk](https://github.com/zmkfirmware/zmk) `main` | Основа, Zephyr 4.1 |
| [badjeff/zmk-pmw3610-driver](https://github.com/badjeff/zmk-pmw3610-driver) `zmk-0.4` | Драйвер сенсора PMW3610 |
| [mjmjm0101/zmk-input-processor-scroll-inertia](https://github.com/mjmjm0101/zmk-input-processor-scroll-inertia) | Инерционный скролл |
| [kaievns/zmk-trackball-processors](https://github.com/kaievns/zmk-trackball-processors) | Spike filter против рывков сенсора |
| [oleksandrmaslov/zmk-pointing-acceleration](https://github.com/oleksandrmaslov/zmk-pointing-acceleration) | Ускорение указателя по скорости |

Модули [prospector](https://github.com/carrefinho/prospector), [zmk-dongle-display](https://github.com/englmaxi/zmk-dongle-display) и [zmk-dongle-screen-engine](https://github.com/hitsmaxft/zmk-dongle-screen-engine) остались в `west.yml` ради вариантов оригинального конфига, но в сборку с круглым экраном не входят: он использует собственный `status_screen.c`.

## Трекбол

### Частота опроса

Сенсор отдаёт данные каждые 8 мс, но `CONFIG_PMW3610_ALT_REPORT_INTERVAL_MIN=12` округлял интервал до 16 мс, то есть около 62 Гц. Значение `7` пропускает каждый отсчёт: около 125 Гц. Режим force-awake не используется, поэтому в простое расход не вырос; лишний радиообмен идёт только пока шарик движется. Если появятся зависания трекбола, верните `12`.

Параметр лежит в `dongle_charybdis_right.conf` и `charybdis_right_standalone.conf`.

### Обработка движения

| Слой | Цепочка |
|---|---|
| BASE, POINTER | spike filter (3), затем ускорение 1.0× на малой скорости до 2.0× на быстрой |
| SCROLL | инверсия Y, преобразование в скролл, инерция, масштаб 1/40 |
| SNIPING | масштаб 1/3 |

CPI сенсора: 600. Чтобы отключить любой эффект, удалите его из списка `input-processors` в [`charybdis_trackball_processors.dtsi`](boards/shields/charybdis/charybdis_trackball_processors.dtsi). Подробности: [TRACKBALL_MODULES.md](TRACKBALL_MODULES.md).

## Раскладка

<details open>
<summary><b>BASE</b></summary>
<img src="docs/images/layer-base.png" alt="BASE" width="100%">
</details>

<details>
<summary><b>POINTER</b></summary>
<img src="docs/images/layer-pointer.png" alt="POINTER" width="100%">
</details>

<details>
<summary><b>LOWER</b></summary>
<img src="docs/images/layer-lower.png" alt="LOWER" width="100%">
</details>

<details>
<summary><b>RAISE</b></summary>
<img src="docs/images/layer-raise.png" alt="RAISE" width="100%">
</details>

<details>
<summary><b>SYMBOLS</b></summary>
<img src="docs/images/layer-symbols.png" alt="SYMBOLS" width="100%">
</details>

<details>
<summary><b>BOOT</b></summary>
<img src="docs/images/layer-boot.png" alt="BOOT" width="100%">
</details>

`CA` = Ctrl+Alt, `CAC` = Ctrl+Alt+Cmd, `CSA` = Ctrl+Shift+Alt. Мелкий текст под клавишей это действие при удержании. Розовым отмечена клавиша, активирующая слой.

| № | Слой | Назначение |
|---|---|---|
| 0 | BASE | Основной набор, Tab и Ctrl слева, пробел и Alt на большом пальце |
| 1 | POINTER | Мышь, навигация, F-клавиши |
| 2 | LOWER | Макросы Ctrl+Alt и Ctrl+Alt+Cmd |
| 3 | RAISE | Медиа, громкость, выбор Bluetooth-профиля, сброс BT |
| 4 | SYMBOLS | Символы (`blt`: удержание Del) |
| 5 | SCROLL | Скролл трекболом |
| 6 | SNIPING | Точный режим трекбола |
| 7 | GAMING | Игровой слой |
| 8 | BOOT | Сервисный слой: загрузчики и сброс |

Автошифт включён на клавише тильды: удержание даёт `~`, нажатие даёт `` ` ``. Домашний ряд модификаторов настроен на балансный режим с `require-prior-idle-ms`.

## Служебные комбинации

Номера позиций: ряд 1 это 0–11 (слева направо), ряд 2 это 12–23, ряд 3 это 24–35, ряд 4 это 36–47. Большие пальцы: левая рука 48–52, правая 53–55.

| Действие | Как вызвать |
|---|---|
| Разблокировать ZMK Studio | Три правые клавиши большого пальца вместе (53 + 54 + 55) |
| Включить и выключить GAMING | Позиции 49 + 55 + 54 одновременно |
| Открыть BOOT-слой | Два верхних угловых ключа вместе (0 + 11) |
| Загрузчик левой половины | На BOOT-слое верхний левый угол (0) |
| Загрузчик правой половины | На BOOT-слое верхний правый угол (11) |
| Загрузчик донгла | На BOOT-слое два внутренних верхних ключа вместе (5 + 6) |
| Мягкий сброс половины | На BOOT-слое крайние ключи второго ряда (12 и 23) |
| Выйти из BOOT-слоя | Нижние угловые ключи (36 или 47) |
| Выбрать Bluetooth-профиль 0–3 | На BOOT-слое A, S, D, F |
| Очистить текущий профиль | На BOOT-слое `;` |

Комбо работают на центральном устройстве (донгл, а без него правая половина), поэтому BOOT-слой открывается, пока оно включено. Без донгла комбо 5 + 6 переводит в загрузчик правую половину.

После выбора профиля вернитесь на BASE. Ключи на BOOT-слое действуют на ту половину, на которой нажаты.

ZMK Studio включён в сборках центрального устройства: донгла и правой половины без донгла (`snippet: studio-rpc-usb-uart`). Подключайте это устройство по USB, разблокируйте комбо и открывайте [studio.zmk.dev](https://zmk.studio).

## Сборка

### GitHub Actions

1. Сделайте форк репозитория.
2. Любой push запускает сборку, готовые `.uf2` лежат в артефактах Actions.

Собираются пять прошивок:

| Файл | Куда |
|---|---|
| `charybdis_left-nice_nano-zmk.uf2` | Левая половина |
| `dongle_charybdis_right-nice_nano-zmk.uf2` | Правая половина, режим с донглом |
| `charybdis_right_standalone-nice_nano-zmk.uf2` | Правая половина, режим без донгла |
| `dongle_nice_round_dongle_screen-nice_nano-zmk.uf2` | Донгл |
| `settings_reset-nice_nano-zmk.uf2` | Сброс настроек |

Точные имена файлов проверьте в артефактах: они зависят от версии workflow.

### Локально

См. [manual_build/BUILD_README.md](manual_build/BUILD_README.md).

## Прошивка

1. Прошейте `settings_reset` на каждое устройство при первой установке или после смены режима.
2. Прошейте нужный режим:

| Режим | Левая | Правая | Донгл |
|---|---|---|---|
| С донглом | `charybdis_left` | `dongle_charybdis_right` | `dongle_nice_round_dongle_screen` |
| Без донгла | `charybdis_left` | `charybdis_right_standalone` | отключён |

3. Включите устройства: с донглом половины подключатся к нему, без донгла левая подключится к правой.
4. Без донгла спарьте правую половину с компьютером по Bluetooth (или подключите по USB). Компьютер покажет 6 цифр: наберите их на клавиатуре и нажмите Enter.

Для нового компьютера `settings_reset` не нужен: выберите свободный профиль и спарьте.

Загрузчик можно вызвать двойным нажатием reset на плате или комбинациями из таблицы выше. Если устройство не отвечает, отключите его от питания, дважды нажмите reset и перетащите `.uf2` на появившийся диск.

## Благодарности

- [choovick/zmk-config-charybdis](https://github.com/choovick/zmk-config-charybdis): оригинальная конфигурация, от которой сделан форк.
- [Bastard Keyboards](https://bastardkb.com): Charybdis.
- [ZMK](https://zmk.dev), [badjeff](https://github.com/badjeff), [mjmjm0101](https://github.com/mjmjm0101), [kaievns](https://github.com/kaievns), [oleksandrmaslov](https://github.com/oleksandrmaslov): прошивка и модули трекбола.
- [englmaxi](https://github.com/englmaxi), [carrefinho](https://github.com/carrefinho), [hitsmaxft](https://github.com/hitsmaxft): идеи для экрана донгла.

## Лицензия

MIT, как в оригинале.
