**Язык / Language:** [Русский](build.md) | [English](../en/build.md)

**Навигация / Navigation:** [Сборка](build.md) • [Конфигурация](config.md) • [Коды клавиш](keycodes.md) • [Раскладка](keymap.md) • [Пины](pins.md) • [VIA/DIA/Vial](vial.md) • [DIA](dia.md) • [Модули](modules.md) • [MIDI](midi.md) • [Визард](https://aroum.github.io/dmk/wizard/)

---

## Установка зависимостей

Флаг `HHKB_MIDI` включает USB MIDI на Classic и Classic Type-S. В стандартной сборке Hybrid не хватает флеш-памяти. См. [команды сборки HHKB](../../keyboards/hhkb_pro/docs/ru/midi.md) и [схемы MIDI-слоёв](../../keyboards/hhkb_pro/docs/ru/midi.md#раскладка-и-управление).

Для сборки прошивки понадобятся компилятор `ARM GCC` и инструмент `uv`.

### Linux (Ubuntu/Debian)

1. Установите системные утилиты и инструменты сборки:

   ```bash
   sudo apt update
   sudo apt install -y build-essential cmake ninja-build git python3 python3-pip
   ```

2. Установите компиляторы ARM GCC и RISC-V GCC (для процессоров Baikal):

   ```bash
   sudo apt install -y gcc-arm-none-eabi binutils-arm-none-eabi libnewlib-arm-none-eabi gcc-riscv64-unknown-elf
   ```

3. Установите `uv` (рекомендуемый менеджер окружения Python):

   ```bash
   curl -LsSf https://astral.sh/uv/install.sh | sh
   ```

### macOS

1. Установите Homebrew (если он еще не установлен):

   ```bash
   /bin/bash -c "$(curl -fsSL https://raw.githubusercontent.com/Homebrew/install/HEAD/install.sh)"
   ```

2. Установите инструменты и компилятор:

   ```bash
   brew install cmake ninja git python
   brew tap osx-cross/arm
   brew install arm-gcc-bin
   ```

3. (Опционально) Установите утилиты для прошивки по USB:

   ```bash
   brew install dfu-util
   brew install picotool
   brew install --cask nrfutil
   ```

4. Установите `uv`:

   ```bash
   curl -LsSf https://astral.sh/uv/install.sh | sh
   ```

### Windows

1. **Используя Scoop (Рекомендуется)**:
   Откройте PowerShell и выполните:

   ```powershell
   # Установка Scoop (если не установлен)
   Set-ExecutionPolicy -ExecutionPolicy RemoteSigned -Scope CurrentUser
   Invoke-RestMethod -Uri https://get.scoop.sh | Invoke-Expression

   # Установка необходимых утилит
   scoop install git cmake ninja python uv

   # Установка компилятора ARM GCC
   scoop bucket add extras
   scoop install gcc-arm-none-eabi
   ```

2. **Используя winget**:
   Откройте Командную строку / PowerShell и выполните:

   ```cmd
   winget install Kitware.CMake
   winget install Python.Python.3
   winget install Git.Git
   winget install Ninja-build.Ninja
   ```

   Для установки компилятора ARM GCC скачайте установщик напрямую с [сайта разработчика ARM](https://developer.arm.com/downloads/-/gnu-rm) и добавьте путь к папке `bin` в переменную окружения System PATH.
3. Установите `uv`:

   ```powershell
   powershell -c "irm https://astral.sh/uv/install.ps1 | iex"
   ```

---

## Использование

Для запуска сборки используйте скрипт `build_all.sh` (или `build_all.ps1` в Windows через PowerShell):

```bash
# Linux / macOS (bash)
./build_all.sh [ФЛАГИ]

# Windows (PowerShell)
.\build_all.ps1 [ФЛАГИ]
```

## Описание аргументов и флагов

### Основные параметры

- `--keyboard [NAME]`/ `-b [NAME]` — Выбор клавиатуры. `NAME` соответствует названию подпапки в директории `keyboards`.
- `--build-dir [PATH]` — Отдельный каталог сборки.
- `--platform-dir [PATH]` — Каталог внешнего пакета платформы MCU.
- `--probe [PROBE]` / `-p [PROBE]` — Выбор отладчика для прошивки `milandr`. По умолчанию используется `j-link`.
- `--mcu [MCU]` — Выбор целевого микроконтроллера (`milandr`, `rp2040`, `rp2350`, `nrf52840`, `baikal` или идентификатор внешней платформы). По умолчанию используется контроллер, указанный в `config.h` клавиатуры (через `#define MCU <mcu>` или `#define DEFAULT_MCU <mcu>`); если он не задан, используется `milandr`. Переданный флаг `--mcu` всегда имеет наивысший приоритет и переопределяет дефолт.
- `--memory [SIZE]` — Выбор размера памяти для прошивки (например, `256KB`, `512KB`, `2MB`, `4MB`, `16MB`). Используется для плат с внешней флеш-памятью.
- `--define [DEFS]`/`-d [DEFS]` — Определить макросы при сборке (например, `-d LEFT, 6_COL_LAYOUT, KEEPER_KEYMAP`).
- `-m, --modules [MODS]` — Подключить модули (пути, разделённые точкой с запятой).
- `--nrf-port [PORT]` — Последовательный порт для прошивки `nrf52840` через USB (например, `/dev/tty.usbmodemXXX` или `auto`).
- `--uf2` — Принудительно сгенерировать UF2-файл (примечание: `.bin` и `.uf2` генерируются автоматически при поддержке платформой).
- `--dfu` — Принудительный выбор режима DFU при прошивке микроконтроллера Миландр (K1986BE92FI) через USB.
- `--lang [LANG]` — Установить язык скрипта (`ru` или `en`).

### Комбинированные флаги

Можно использовать объединение флагов (например, `-cf`):

- `-c`, `--clean` — Выполнить «чистую» сборку (очистка временных файлов).
- `-f`, `--flash` — Прошивка через внешник отладчик.
- `-u`, `--usb-flash` — Прошивка через USB (для RP2040/RP2350, nRF52, Milandr и Baikal).
- `-h`, `--help` — Показать справку.

## Способы и инструменты прошивки

Прошить микроконтроллер можно несколькими способами в зависимости от платформы и наличия отладчика:

### 1. Прошивка UF2 (как на обычную флешку)

Для плат с UF2 bootloader (RP2040, RP2350, nRF52840, Baikal BE-U1000, Milandr K1986BE92FI):

1. Зажмите кнопку `BOOTSEL` / `RESET` при подключении USB (или дважды нажмите Reset / клавишу с кодом `K_BOOT`) и вставьте плату в ПК — она появится в системе как обычный съемный диск (`RPI-RP2`, `NICENANO`, `BAIKAL_LI`, `K1986VE92FI` и т.д.).
2. Скопируйте собранный файл `.uf2` из папки `build/` на этот диск. Плата прошьется и перезагрузится автоматически.

### 2. Инструменты для автоматической прошивки по USB (`-u`, `--usb-flash`)

- **RP2040 / RP2350**: [`picotool`](https://github.com/raspberrypi/picotool) — автоматическая прошивка через USB.
  - macOS: `brew install picotool`
- **nRF52840**: [`nrfutil`](https://pypi.org/project/nrfutil/) / `adafruit-nrfutil` — прошивка через DFU-бутлоадер Adafruit.
  - macOS: `brew install --cask nrfutil`
  - Linux / Windows: `pip install nrfutil` / `pip install adafruit-nrfutil`
- **Миландр (K1986BE92FI)**:
  - **UF2-загрузчик (по умолчанию при `-u` / `--uf2`)**: автоматическое копирование `.uf2` на смонтированный диск `K1986VE92FI` (с бутлоадером [K1986BE92FI-uf2-bootloader](https://github.com/aroum/K1986BE92FI-uf2-bootloader)).
  - **DFU-загрузчик (при передаче флага `--dfu`)**: [`dfu-util`](http://dfu-util.sourceforge.net/) — прошивка с бутлоадером [K1986BE92FI-dfu-bootloader](https://github.com/aroum/K1986BE92FI-dfu-bootloader).
    - macOS: `brew install dfu-util`
    - Linux: `sudo apt install dfu-util`
- **Baikal BE-U1000**: автоматическое копирование `.uf2` на смонтированный диск `BAIKAL_LI` (с бутлоадером [baikal-uf2-bootloader](https://github.com/aroum/baikal-uf2-bootloader)).

### 3. Прошивка через внешний отладчик (`-f`, `--flash`)

- **[OpenOCD](https://openocd.org/)**: Используется для прямой прошивки микроконтроллеров по SWD/JTAG (J-Link, ST-Link, CMSIS-DAP). Поддерживает Миландр, RP2040, nRF52840 и Байкал.

Установка OpenOCD через пакетный менеджер вашей системы:

- **macOS (Homebrew)**: `brew install open-ocd`
- **Debian / Ubuntu**: `sudo apt install openocd`
- **Fedora**: `sudo dnf install openocd`
- **Windows (MSYS2)**: `pacman -S mingw-w64-x86_64-openocd`

Полезные ссылки на утилиты:

- **picotool (RP2040/RP2350)**: <https://github.com/raspberrypi/picotool>
- **nrfutil (nRF52840)**: <https://pypi.org/project/nrfutil/>
- **dfu-util (USB DFU)**: <http://dfu-util.sourceforge.net/>
- **OpenOCD (SWD/JTAG)**: <https://openocd.org/>
- **Milandr UF2 Bootloader**: <https://github.com/aroum/K1986BE92FI-uf2-bootloader>
- **Milandr DFU Bootloader**: <https://github.com/aroum/K1986BE92FI-dfu-bootloader>
- **Baikal UF2 Bootloader**: <https://github.com/aroum/baikal-uf2-bootloader>

## Примеры использования

### Milandr

**Полная сборка с прошивкой через отладчик и очисткой для сплит-клавиатуры:**

```bash
./build_all.sh -b corne -d LEFT -cf
./build_all.sh -b corne -d RIGHT -cf
```

**Чистая сборка и прошивка по USB через UF2 (по умолчанию):**

```bash
./build_all.sh -b corne -d LEFT -cu
```

**Чистая сборка и прошивка по USB через старый DFU bootloader:**

```bash
./build_all.sh -b corne -d LEFT -cu --dfu
```

### Raspberry Pi (RP2040/RP2350)

**Сборка с генерацией UF2:**

```bash
./build_all.sh -b pncateho --uf2 --mcu rp2040
```

**Чистая сборка и прошивка через USB:**

```bash
./build_all.sh -b pncateho --uf2 --mcu rp2040 -cu
```

**Чистая сборка, UF2 и USB-прошивка одновременно:**

```bash
./build_all.sh -b pncateho --uf2 --mcu rp2040 -cu --uf2
```

**Чистая сборка с указанием размера памяти:**

```bash
./build_all.sh -b pncateho --uf2 --mcu rp2040 -cf --memory 512KB
```

### Baikal BE-U1000

**Чистая сборка с поддержкой USB 2.0 High Speed (480 Мбит/с, 8 кГц polling rate) и прошивка через USB (UF2):**

```bash
./build_all.sh -b kabarga --mcu baikal -d CE,HIGH_SPEED_USB -cu --uf2
```

Микроконтроллер Baikal BE-U1000 оснащен встроенным аппаратным USB 2.0 High Speed PHY. При передаче флага `-d HIGH_SPEED_USB` опрос USB HID переводится на максимальную частоту **8 кГц (интервал 125 мкс)**.

Прошивка платы осуществляется простым копированием полученного `.uf2` файла на накопитель `BAIKAL_LI` (или автоматически через флаг `-u`). Для входа в режим загрузчика используется двойное нажатие Reset, удержание кнопки Boot при перезагрузке или клавиша `K_BOOT` в раскладке клавиатуры.

## Автоматическая сборка в своем репозитории (GitHub Actions)

Вы можете вынести конфигурацию своих клавиатур и кастомные модули в отдельный репозиторий (например, `my-dmk-config`) и собирать прошивки автоматически через GitHub Actions при каждом коммите без форка ядра DMK.

### Структура пользовательского репозитория

```text
my-dmk-config/
├── .github/
│   └── workflows/
│       └── build.yml       # Сценарий автоматической сборки GitHub Actions
├── keyboards/
│   ├── corne/              # Папка клавиатуры (содержит config.h)
│   │   ├── config.h
│   │   └── vial.json       # (Опционально)
│   └── magneteno/
│       ├── config.h
│       └── modules/
│           ├── matrix_magneteno/
│           │   ├── module.cmake
│           │   └── matrix_magneteno.c
│           └── hall_calibration/
│               ├── module.cmake
│               └── hall_calibration.c
└── modules/                # (Опционально) Пользовательские внешние модули
    └── custom_display/
        ├── module.cmake
        └── custom_display.c
```

### Пример GitHub Actions Workflow (`.github/workflows/build.yml`)

Сборка использует флаги `-DKEYBOARD_DIR` (указывает напрямую на папку клавиатуры) и `-DDMK_MODULES` (список подключаемых модулей):

```yaml
name: Build DMK Firmware

on:
  push:
    branches: [ main, master ]
  pull_request:
    branches: [ main, master ]
  workflow_dispatch:

jobs:
  build:
    name: Build ${{ matrix.keyboard }} (${{ matrix.mcu }} ${{ matrix.side }})
    runs-on: ubuntu-latest
    strategy:
      fail-fast: false
      matrix:
        include:
          - keyboard: corne
            mcu: rp2040
            side: left
            modules: ""
          - keyboard: corne
            mcu: rp2040
            side: right
            modules: ""
          - keyboard: magneteno
            mcu: rp2350
            side: ""
            modules: "keyboards/magneteno/modules/hall_calibration;tests/modules/sharp_memory_lcd"

    steps:
      - name: Checkout User Config Repo
        uses: actions/checkout@v4
        with:
          path: config

      - name: Checkout DMK Firmware Core
        uses: actions/checkout@v4
        with:
          repository: aroum/dmk
          submodules: recursive
          path: dmk

      - name: Install Toolchain and Dependencies
        run: |
          sudo apt-get update
          sudo apt-get install -y build-essential cmake ninja-build gcc-arm-none-eabi libnewlib-arm-none-eabi

      - name: Install uv
        uses: astral-sh/setup-uv@v5

      - name: Build Firmware
        run: |
          EXTRA_ARGS=""
          if [ -n "${{ matrix.side }}" ]; then
            EXTRA_ARGS="$EXTRA_ARGS -DSIDE=${{ matrix.side }} -DDEFINE=${{ matrix.side }}"
          fi
          if [ -n "${{ matrix.modules }}" ]; then
            EXTRA_ARGS="$EXTRA_ARGS -DDMK_MODULES=${{ matrix.modules }}"
          fi

          cmake -B build -S dmk \
            -DKEYBOARD_DIR="$GITHUB_WORKSPACE/config/keyboards/${{ matrix.keyboard }}" \
            -DMCU=${{ matrix.mcu }} \
            $EXTRA_ARGS

          cmake --build build -j$(nproc)

      - name: Upload Artifacts
        uses: actions/upload-artifact@v4
        with:
          name: firmware-${{ matrix.keyboard }}-${{ matrix.mcu }}${{ matrix.side && format('-{0}', matrix.side) || '' }}
          path: |
            build/dmk_*.bin
            build/dmk_*.hex
            build/dmk_*.uf2
          if-no-files-found: error
```

> [!TIP]
> Если в `config.h` клавиатуры задан дефолтный микроконтроллер (например, `#define MCU rp2040`), передавать параметр `-DMCU` в CMake не обязательно — CMake автоматически определит и применит нужный контроллер.

### Сборка с нестандартной ветки DMK (например, `dev`)

По умолчанию `actions/checkout` клонирует основную ветку репозитория DMK (`main`). Если вам нужно собрать прошивку с ветки разработки (например, `dev`) или произвольного коммита:

1. **Статическая фиксация ветки**: добавьте параметр `ref: dev` в шаг клонирования DMK:
   ```yaml
   - name: Checkout DMK Firmware Core
     uses: actions/checkout@v4
     with:
       repository: aroum/dmk
       ref: dev # Ветка, тег или SHA коммита
       submodules: recursive
       path: dmk
   ```

2. **Динамический выбор через интерфейс GitHub (`workflow_dispatch`)**:
   Позволяет выбирать ветку DMK вручную при нажатии кнопки **Run workflow** в Actions:
   ```yaml
   on:
     push:
       branches: [ main, master ]
     pull_request:
       branches: [ main, master ]
     workflow_dispatch:
       inputs:
         dmk_ref:
           description: 'Ветка, тег или коммит DMK (по умолчанию dev)'
           required: true
           default: 'dev'
           type: string
   ```
   И используйте эту переменную в шаге `actions/checkout`:
   ```yaml
   - name: Checkout DMK Firmware Core
     uses: actions/checkout@v4
     with:
       repository: aroum/dmk
       ref: ${{ github.event.inputs.dmk_ref || 'dev' }}
       submodules: recursive
       path: dmk
   ```

Пример шаблона пользовательского репозитория: `https://github.com/aroum/dmk-config-template`.

## Единое окружение uv

Все инструменты (`tools/nrfutil`, `tools/uf2`) делят одну общую среду, настроенную в корневом файле `pyproject.toml`.

Для синхронизации зависимостей выполните:

```bash
uv sync
```

Будет создана одна общая директория `.venv` в корне проекта. Скрипты сборки (`build_all.sh` и `build_all.ps1`) автоматически запускают скрипты через `uv run --project . ...` в этом корневом окружении.

## Автоматическое обнаружение порта для nice!nano

При прошивке nRF52840 вы можете передать аргумент `--nrf-port auto`, чтобы скрипт автоматически нашёл и выбрал последовательный порт, содержащий `nice!nano` в имени или описании. Если такое устройство не будет найдено, скрипт выведет пронумерованный список всех доступных портов для интерактивного выбора.

```bash
./build_all.sh -b kabarga --mcu nrf52840 -cu --nrf-port auto
```

---

## Версионирование прошивки (CalVer)

В DMK используется календарное версионирование (CalVer) в формате `YY.MM.DD` (например, `26.11.15`).

Строка версии `DMK_FW_VERSION` зашивается непосредственно в бинарный образ микроконтроллера системой сборки CMake при компиляции:

- **Релизные сборки (теги git):** Если HEAD соответствует точному тегу git (через `git describe --tags --exact-match`), используется имя этого тега (например, `26.11.15`).
- **Ночные и девелоперские сборки (Nightly / Dev):** Если сборка выполняется не из релизного тега, версия автоматически формируется из даты последнего коммита и его 7-значного короткого хэша: `YY.MM.DD-<хэш>` (например, `26.11.15-b8c21fe`).
- **Переопределение версии:** Версию можно задать вручную через переменную окружения `DMK_FW_VERSION` или аргумент CMake:
  ```bash
  cmake -B build -DKEYBOARD=hhkb_pro -DDMK_FW_VERSION="26.11.15"
  ```
- **Использование в прошивке:**
  1. В качестве USB Serial Number в сборках с VIA v3 (отображается в диспетчере устройств ОС и системных логах).
  2. В меню **Debug** веб-конфигуратора VIA v3 через динамический опрос кастомного значения по протоколу VIA (канал 0, ID 28).
