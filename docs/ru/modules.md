**Язык / Language:** [Русский](modules.md) | [English](../en/modules.md)

**Навигация / Navigation:** [Сборка](build.md) • [Конфигурация](config.md) • [Коды клавиш](keycodes.md) • [Раскладка](keymap.md) • [Пины](pins.md) • [VIA/DIA/Vial](vial.md) • [DIA](dia.md) • [Модули](modules.md) • [MIDI](midi.md) • [Визард](https://aroum.github.io/dmk/wizard/)

---

# Внешние модули и расширения

В DMK реализована гибкая и модульная архитектура расширений, позволяющая подключать кастомные аппаратные драйверы, светодиодные индикаторы, экраны, аналоговые датчики и фоновые задачи без модификации и засорения ядра прошивки.

### Ключевые преимущества модульной системы:

- **Чистота кодовой базы ядра**: Любой экспериментальный или специфичный для конкретного проекта код живет в изолированной директории.
- **Обновление без конфликтов**: Вы можете обновлять DMK из апстрим-репозитория без конфликтов слияния.
- **Поддержка отдельных репозиториев пользователя**: Возможность вести свои клавиатуры, раскладки и модули в отдельном GitHub-репозитории и собирать прошивку через GitHub Actions без создания форка ядра DMK.

---

## 1. Структура и анатомия модуля

Внешний модуль представляет собой изолированную папку, содержащую манифест сборки `module.cmake`, исходный код на C и заголовочные файлы.

```text
my_custom_module/
├── module.cmake           # Инструкции сборки CMake для модуля
├── include/               # Публичные заголовки (автоматически добавляются в include path)
│   └── my_module.h
├── my_module.c            # Реализация модуля
├── custom_driver.pio      # (Опционально) Ассемблерная программа PIO для RP2040 / RP2350
└── README.md              # (Опционально) Описание модуля
```

### Синтаксис `module.cmake`

Внутри `module.cmake` используются стандартные директивы CMake для подключения исходных файлов и зависимостей к таргету прошивки `${TARGET_NAME}`:

```cmake
# Добавление исходных файлов модуля
target_sources(${TARGET_NAME} PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/my_module.c"
)

# Добавление путей к заголовкам (корень модуля и include/ ядро DMK подключает автоматически)
target_include_directories(${TARGET_NAME} PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/include"
)

# Опционально: флаги компиляции или системные библиотеки
# target_compile_definitions(${TARGET_NAME} PRIVATE HAS_MY_MODULE=1)
# target_link_libraries(${TARGET_NAME} PRIVATE hardware_adc)
```

---

## 2. Подключение модулей при сборке

Список модулей передается через аргумент CMake `-DDMK_MODULES` (директории разделяются точкой с запятой):

```bash
# Подключение одного модуля (относительный или абсолютный путь)
cmake -B build -DKEYBOARD=corne -DDMK_MODULES=tests/modules/led_layer_indicator -DMCU=rp2040

# Подключение нескольких модулей (берутся в кавычки, разделяются ;)
cmake -B build -DKEYBOARD=magneteno -DDMK_MODULES="tests/modules/hall_calibration;tests/modules/sharp_memory_lcd" -DMCU=rp2350
```

Поддерживаются как относительные пути (от корня репозитория DMK), так и абсолютные пути на диске (например, `/home/user/my_modules/display_driver`).

### Общие модули (`modules/`)

Переиспользуемые функции находятся в `modules/common/`, аналоговые — в `modules/analog/`. Общий модуль подключается через `DMK_MODULES` или через `include()` его `module.cmake` в адаптере клавиатуры. Например, `-DDMK_MODULES="modules/common/socd;modules/common/grave_escape"` подключает обе функции.

GPIO, полярность индикации, режим питания, аналоговое сканирование и сохранение настроек задаются адаптером клавиатуры.

### Модули внутри папки клавиатуры (`keyboards/<клавиатура>/modules/`)

Если модуль относится к конкретной клавиатуре (например, `keyboards/omsk/modules/midi_jack` или кастомная матрица `keyboards/magneteno/modules/matrix_magneteno`):

- Поместите модуль прямо в подпапку `keyboards/<клавиатура>/modules/<имя_модуля>/`.
- Система сборки DMK **автоматически находит и подключает все модули из папки `modules/` клавиатуры** при её компиляции!
- Передавать `-DDMK_MODULES` или `-m` в командной строке для них **не требуется**:
  ```bash
  # Сборка omsk автоматически подключит модуль keyboards/omsk/modules/midi_jack:
  ./build_all.sh -b omsk -c

  # Сборка magneteno автоматически подключит модули matrix_magneteno и hall_calibration:
  ./build_all.sh -b magneteno -c
  ```

---

## 3. Хуки событий и жизненного цикла ядра (Hooks API)

Модули регистрируют обработчики через `DMK_HOOK_SUBSCRIBER` из `dmk_core/include/hooks.h`; одно событие могут обрабатывать несколько модулей. Старые weak-хуки поддерживаются и вызываются первыми. При поглощении события обработка прекращается; фильтры отчётов прекращают её при возврате false. Порядок модулей не определён:

| Функция хука                                                                                                                     | Момент вызова                                              | Типичное применение                                                                                        |
| :------------------------------------------------------------------------------------------------------------------------------- | :--------------------------------------------------------- | :--------------------------------------------------------------------------------------------------------- |
| `void hook_early_init(void)`                                                                                                     | В `main.c` перед запуском `vTaskStartScheduler()`          | Инициализация GPIO/шин, создание фоновых FreeRTOS задач (`xTaskCreate`)                                    |
| `void hook_layer_change(uint8_t active_layer)`                                                                                   | При смене активного слоя клавиатуры (`layers.c`)           | Индикация слоя на светодиодах/RGB, обновление слоя на экране                                               |
| `bool hook_matrix_change(uint8_t row, uint8_t col, bool pressed)`                                                                | При каждом физическом изменении кнопки (`matrix.c`)        | Отладочные светодиоды нажатий, тактильный отклик (haptic), зуммер                                          |
| `bool hook_process_key(uint32_t keycode, bool pressed)`                                                                          | Перед обработкой кейкода ядром (`keyboard.c`)              | Кастомные кейкоды (анимации обычных LED, переключатели, триггеры). При возврате `true` событие поглощается |
| `void hook_key_sent(uint16_t keycode, bool pressed)`                                                                             | При отправке HID-кейкода хосту по USB (`keys.c`)           | Расчет скорости печати WPM в реальном времени, кейлоггинг                                                  |
| `void hook_hid_led_change(uint8_t led_mask)`                                                                                     | При обновлении хостом статуса Lock-клавиш (`led.c`)        | Индикация CapsLock (`0x02`), NumLock (`0x01`), ScrollLock (`0x04`)                                         |
| `bool hook_mouse_move(int8_t *dx, int8_t *dy)`                                                                                   | Перед отправкой отчета движения курсора (`mouse.c`)        | Перехват движения трекбола/мыши, drag-scroll (скролл колесом при зажатии слоя), масштабирование DPI        |
| `bool hook_mouse_scroll(int8_t *wheel, int8_t *pan)`                                                                             | Перед отправкой отчета прокрутки (`mouse.c`)               | Инверсия или программная фильтрация вертикального и горизонтального скролла                                |
| `void hook_mouse_report(uint8_t buttons, int8_t dx, int8_t dy, int8_t wheel, int8_t pan)`                                        | Перед отправкой составного USB HID Mouse отчета            | Аналитика, светодиодная индикация кликов или репликация на вторичные интерфейсы                            |
| `void hook_gamepad_report(int8_t *x, int8_t *y, int8_t *z, int8_t *rz, int8_t *rx, int8_t *ry, uint8_t *hat, uint32_t *buttons)` | Перед отправкой отчета USB HID Gamepad хосту (`gamepad.c`) | Фильтрация мертвых зон стиков, маппинг кнопок, калибровка аналоговых осей                                  |
| `void hook_midi_send(const uint8_t *msg, uint8_t len)`                                                                           | При отправке MIDI-сообщения (`midi.c`)                     | Вывод в аппаратный DIN-5 / TRS MIDI Jack по UART, передача по BLE MIDI или CV/Gate                         |
| `void hook_midi_receive(const uint8_t packet[4])`                                                                                | При получении USB MIDI пакета от хоста (`midi.c`)          | Обратная связь на светодиодах, MIDI Thru, синхронизация с хостом                                           |

### Пример реализации хуков в модуле:

```c
#include "hooks.h"
#include "rgb.h"
#include "hal_gpio.h"
#include <stdint.h>
#include <stdbool.h>

#define LAYER_LED_INDEX 0 // Первый светодиод — индикатор слоя
#define CAPS_LED_INDEX  1 // Второй светодиод — индикатор CapsLock

static void on_layer_change(uint8_t active_layer) {
    const uint32_t colors[] = { 0x00FF00, 0x0000FF, 0xFF00FF, 0xFFFF00 };
    uint32_t color = (active_layer < 4) ? colors[active_layer] : 0xFFFFFF;
    rgb_set_pixel_raw(LAYER_LED_INDEX, color);
    rgb_show();
}

static void on_hid_led_change(uint8_t led_mask) {
    bool caps_on = (led_mask & 0x02) != 0;
    rgb_set_pixel_raw(CAPS_LED_INDEX, caps_on ? 0xFF0000 : 0x000000);
    rgb_show();
}
DMK_HOOK_SUBSCRIBER(indicator_hooks,
    .layer_change = on_layer_change,
    .hid_led_change = on_hid_led_change);
```

---

## 4. Аппаратная абстракция и сервисы ядра для модулей

Модули имеют прямой доступ ко всем подсистемам ядра DMK и API операционной системы реального времени FreeRTOS:

### 4.1. Кроссплатформенный GPIO HAL (`hal_gpio.h`)

Единый аппаратно-независимый слой управления выводами микроконтроллера (Миландр, RP2040, RP2350, nRF52840, Байкал):

- `void hal_gpio_init(pin_t gpio)` — Инициализирует пин для работы в режиме GPIO.
- `void hal_gpio_set_dir(pin_t gpio, bool out)` — Задает направление (`true` — выход, `false` — вход).
- `void hal_gpio_put(pin_t gpio, bool value)` — Устанавливает высокий (`true`) или низкий (`false`) уровень напряжения.
- `bool hal_gpio_get(pin_t gpio)` — Считывает текущее логическое состояние пина.

### 4.2. Кроссплатформенный АЦП HAL (`hal_adc.h`)

Единый аппаратно-независимый слой для работы с аналоговыми датчиками, датчиками Холла, джойстиками, стиками и слайдерами:

- `void hal_adc_init(pin_t pin)` — Инициализирует пин как аналоговый вход АЦП.
- `uint16_t hal_adc_read(pin_t pin)` — Считывает нормализованное 12-битное значение напряжения (`0..4095`).

### 4.3. Кроссплатформенный I2C HAL (`hal_i2c.h`)

Универсальный аппаратно-независимый слой для подключения датчиков (IMU, трекболы, гироскопы), внешних АЦП/ЦАП и OLED-дисплеев:

- `bool hal_i2c_init(pin_t sda, pin_t scl, uint32_t freq_hz)` — Инициализирует шину I2C (частота `HAL_I2C_FREQ_STANDARD` 100 кГц или `HAL_I2C_FREQ_FAST` 400 кГц). Операции на шине сериализованы; повторная инициализация возможна только с теми же выводами и частотой. Проверяйте результат.
- `bool hal_i2c_write(uint8_t addr, const uint8_t *data, size_t len)` — Передача пакета данных ведомому устройству по 7-битному адресу.
- `bool hal_i2c_read(uint8_t addr, uint8_t *data, size_t len)` — Чтение пакета данных с ведомого устройства.
- `bool hal_i2c_write_reg(uint8_t addr, uint8_t reg, const uint8_t *data, size_t len)` — Запись одного или нескольких байт в указанный регистр устройства.
- `bool hal_i2c_read_reg(uint8_t addr, uint8_t reg, uint8_t *data, size_t len)` — Чтение данных из регистра с использованием повторного старта (repeated start).

### 4.4. Кроссплатформенный SPI HAL (`hal_spi.h`)

Аппаратный и побитовый (bit-bang) слой для скоростного обмена с дисплеями (Sharp Memory LCD, ST7789), датчиками и Flash-памятью:

- `bool hal_spi_init(pin_t sck, pin_t mosi, pin_t miso, uint32_t freq_hz, uint8_t mode)` — Инициализирует шину SPI в режимах `HAL_SPI_MODE_0` .. `HAL_SPI_MODE_3` с частотами до 10 МГц.
- `bool hal_spi_acquire(void)` / `void hal_spi_release(void)` — Удерживайте шину SPI от активации до деактивации chip select, включая все передачи. Повторная инициализация с другими параметрами возвращает ошибку.
- `bool hal_spi_write(const uint8_t *tx, size_t len)` — Передача данных без чтения.
- `bool hal_spi_read(uint8_t rx_fill, uint8_t *rx, size_t len)` — Чтение данных с отправкой байта-заполнителя.
- `bool hal_spi_transfer(const uint8_t *tx, uint8_t *rx, size_t len)` — Полнодуплексный одновременный прием и передача данных.

### 4.5. Фоновые задачи FreeRTOS (`task.h`, `queue.h`)

Модуль может запускать собственные задачи при ранней инициализации. Предпочтительна статическая память: стек и управляющая структура учитываются линкером и не расходуют динамическую кучу FreeRTOS.

```c
static void my_background_task(void *pvParameters) {
    (void)pvParameters;
    while (1) {
        // Неблокирующая периодическая обработка
        vTaskDelay(pdMS_TO_TICKS(50));
    }
}

static StaticTask_t background_tcb;
static StackType_t background_stack[512]; // глубина стека в словах StackType_t
static void my_early_init(void) {
    if (xTaskCreateStatic(my_background_task, "bg_task", 512, NULL, tskIDLE_PRIORITY + 1,
                          background_stack, &background_tcb) == NULL) {
        return; // необязательный модуль не запустился
    }
}
DMK_HOOK_SUBSCRIBER(display_hooks, .early_init = my_early_init);
```

Динамическая куча FreeRTOS по умолчанию составляет 8 КБ (3 КБ на Baikal); размер можно переопределить при сборке, например `-d 'configTOTAL_HEAP_SIZE=4096'`. Линкер отклоняет конфигурации, не помещающиеся в отведённые области памяти. При неудачном динамическом выделении FreeRTOS возвращает `NULL`/`pdFAIL` и увеличивает `dmk_malloc_failure_count` вместо зависания; проверяйте результат каждого выделения. Переполнение стека вызывает перезагрузку MCU. На Baikal куча FreeRTOS, стек прерываний и отдельная ограниченная куча newlib размером 2 КБ находятся в TCM, а обычные статические данные — в SRAM.

### 4.6. Прямое управление адресной RGB-подсветкой (`rgb.h`)

Низкоуровневые функции позволяют модулю управлять отдельными пикселями без сбоя стандартных эффектов подсветки:

- `void rgb_set_pixel_raw(uint32_t index, uint32_t color_hex)` — Устанавливает цвет светодиода по индексу в формате `0xRRGGBB`.
- `void rgb_clear_pixel_raw(uint32_t index)` — Убирает постоянное наложение и возвращает светодиод под управление анимации.
- `void rgb_show(void)` — Передает буфер кадров на физические светодиоды (WS2812 / SK6812).
- `void rgb_set_color(uint8_t hue, uint8_t sat)` — Устанавливает глобальный цвет подсветки в пространстве HSV.
- `void rgb_set_mode(uint8_t mode)` — Переключает режим анимации подсветки.

### 4.7. Эмуляция мыши и прямое управление трекболом (`mouse.h`)

DMK включает полноценную подсистему USB HID мыши с поддержкой одновременного движения, колесика прокрутки (вертикального и горизонтального через AC Pan) и 5 кнопок:

- `void mouse_move(int8_t dx, int8_t dy)` — Относительное перемещение курсора мыши. Вызывает `hook_mouse_move(&dx, &dy)`, позволяя модулям перехватить смещение (например, перенаправить движение трекбола на скролл) или масштабировать чувствительность.
- `void mouse_scroll(int8_t wheel, int8_t pan)` — Прокрутка колесиком (`wheel` — вертикальная, `pan` — горизонтальная). Вызывает `hook_mouse_scroll(&wheel, &pan)`.
- `void mouse_button_set(uint8_t button_mask, bool pressed)` — Установка битовой маски кнопок (`MOUSE_BTN_LEFT`, `MOUSE_BTN_RIGHT`, `MOUSE_BTN_MIDDLE`, `MOUSE_BTN_BACK`, `MOUSE_BTN_FORWARD`).
- `void mouse_button_press(uint8_t button_mask)` / `mouse_button_release(uint8_t button_mask)` — Мгновенное нажатие и отпускание кнопок мыши.

**Клавиши управления мышью в раскладке (Mousekeys):**

- **Кнопки:** `MS_BTN1`..`MS_BTN5` (псевдонимы `K_BTN1`..`K_BTN5`).
- **Движение курсора:** `MS_UP`, `MS_DOWN`, `MS_LEFT`, `MS_RIGHT` (с плавной физикой разгона, настраиваемой параметрами `MOUSEKEY_BASE_SPEED`, `MOUSEKEY_MAX_SPEED`, `MOUSEKEY_TIME_TO_MAX`).
- **Колесико:** `MS_WH_UP`, `MS_WH_DOWN`, `MS_WH_LEFT`, `MS_WH_RIGHT`.
- **Режимы скорости:** `MS_ACCEL0` (Slow / прецизионный режим для пиксельной точности), `MS_ACCEL1` (Normal), `MS_ACCEL2` (Fast / турбо).

### 4.8. Стандартный USB HID Gamepad (DirectInput) (`gamepad.h`)

DMK предоставляет полную поддержку стандартного контроллера DirectInput с 6 аналоговыми осями, 8-позиционным Hat Switch (D-Pad) и 32 физическими кнопками:

- `void gamepad_set_axis_left(int8_t x, int8_t y)` — Установка положения левого аналогового стика (`-127..127`).
- `void gamepad_set_axis_right(int8_t z, int8_t rz)` — Установка положения правого аналогового стика (`-127..127`).
- `void gamepad_set_triggers(int8_t rx, int8_t ry)` — Установка аналоговых триггеров (`-127..127`).
- `void gamepad_set_dpad(uint8_t hat)` — Установка положения D-Pad (`GAMEPAD_HAT_CENTER`, `UP`, `UP_RIGHT`, `RIGHT`, `DOWN_RIGHT`, `DOWN`, `DOWN_LEFT`, `LEFT`, `UP_LEFT`).
- `void gamepad_set_button(uint8_t button_num, bool pressed)` — Установка состояния кнопки (1..32).
- `void gamepad_press_button(uint8_t button_num)` / `gamepad_release_button(uint8_t button_num)` — Нажатие и отпускание кнопки.
- `void gamepad_send(void)` — Принудительная отправка отчета геймпада хосту (вызывает `hook_gamepad_report(...)`).

**Клавиши управления геймпадом в раскладке:**

- **Кнопки:** `GP_BTN1`..`GP_BTN32`, стандартные псевдонимы `GP_A`, `GP_B`, `GP_X`, `GP_Y`, `GP_LB`, `GP_RB`, `GP_SELECT`, `GP_START`, `GP_L3`, `GP_R3`.
- **D-Pad:** `GP_DPAD_UP`, `GP_DPAD_DOWN`, `GP_DPAD_LEFT`, `GP_DPAD_RIGHT` (автоматический расчет диагоналей).
- **Стики (цифровая симуляция):** `GP_LX_L`, `GP_LX_R`, `GP_LY_U`, `GP_LY_D`, `GP_RX_L`, `GP_RX_R`, `GP_RY_U`, `GP_RY_D`.
- **Триггеры:** `GP_LT`, `GP_RT`.

---

## 5. Кастомные матрицы (Датчики Холла, Rapid Trigger, MUX, Трекболы)

Если ваша клавиатура использует нестандартный механизм опроса клавиш (аналоговые датчики Холла, мультиплексоры, оптические сенсоры):

1. Задайте `#define CUSTOM_MATRIX 1` в `config.h` клавиатуры или передайте `-DCUSTOM_MATRIX=ON` в CMake. При этом стандартный драйвер `dmk_core/drivers/matrix.c` исключается из сборки.
2. Модуль реализует задачи `matrix_task(void *pvParameters)` и проверку `bool matrix_is_pressed(uint8_t row, uint8_t col)`.
3. Модуль отправляет события в системную очередь `matrix_queue` в формате `matrix_event_t`:
   ```c
   #include "matrix.h"
   #include "queue.h"

   extern QueueHandle_t matrix_queue;

   void send_key_event(uint8_t row, uint8_t col, bool pressed) {
       matrix_event_t event = {
           .split = 0,
           .row = row,
           .col = col,
           .pressed = pressed ? 1 : 0
       };
       xQueueSend(matrix_queue, &event, portMAX_DELAY);
   }
   ```

### Модуль калибровки датчиков Холла (`tests/modules/hall_calibration`)

Встроенный эталонный модуль предоставляет:

- **Автоматическую калибровку конечных точек:** `rest_adc` (нулевая зона покоя) и `bottom_adc` (полное нажатие).
- **Настраиваемую точку срабатывания:** Динамический порог хода от 5% до 95%.
- **Continuous Rapid Trigger:** Мгновенный сброс нажатия при начале обратного движения вверх (например, на 0.1 мм) и мгновенное повторное срабатывание при возобновлении хода вниз.
- **Сохранение во Flash-память:** Профили калибровки сохраняются в энергонезависимой Flash-памяти RP2040/RP2350.

---

## 6. Дисплеи (U8g2 и Sharp Memory LCD)

Библиотека `lib/u8g2` подключена сабмодулем DMK и доступна модулям для вывода графики и шрифтов на любые монохромные и градационные экраны.

- **Sharp Memory LCD (`LS011B7DH03` 160x68):**
  - Использует оптимизированный буфер драйвера `u8g2_Setup_ls011b7dh03_160x68_f`.
  - Фоновая задача FreeRTOS генерирует стробирование полярности `EXTCOMIN` 1 Гц для защиты кристаллов от деградации.
  - Расчет скорости набора текста WPM (Words Per Minute) в реальном времени со стрелочным/полосковым спидометром.
  - Индикаторы активного слоя, статусы CapsLock, NumLock и состояние USB соединения.

---

## 7. Программируемый ввод-вывод (PIO) на RP2040 и RP2350

Любые ассемблерные файлы `*.pio`, помещенные в директорию модуля, **автоматически компилируются** с помощью утилиты `pioasm` через функцию Pico SDK `pico_generate_pio_header()`.

- Сгенерированные заголовочные файлы `*.pio.h` сразу готовы к подключению: `#include "my_driver.pio.h"`.
- Все низкоуровневые аппаратные библиотеки Pico SDK (`hardware_pio`, `hardware_dma`, `hardware_timer`) уже слинкованы с целевым таргетом.

---

## 8. Примеры готовых эталонных модулей

В директории `tests/modules/` находятся полнофункциональные примеры:

| Путь к модулю                                  | Описание                                                                                                 |
| :--------------------------------------------- | :------------------------------------------------------------------------------------------------------- |
| `tests/modules/led_layer_indicator`            | Управление отдельными GPIO светодиодами в зависимости от активного слоя.                                 |
| `tests/modules/rgb_layer_indicator`            | Динамическая смена цветовой палитры RGB-подсветки/индикатора по номеру слоя.                             |
| `tests/modules/debug_indicator`                | Маршрутизация событий USB-подключения и нажатий клавиш на GPIO или RGB диоды.                            |
| `tests/modules/hall_calibration`               | Калибровка аналоговых датчиков Холла, Continuous Rapid Trigger и сохранение во Flash.                    |
| `tests/modules/sharp_memory_lcd`               | Панель приборов на экране Sharp Memory LCD с расчетом WPM, слоями и бейджами.                            |
| `tests/modules/u8g2_display`                   | Универсальный графический движок вывода на экраны на базе библиотеки U8g2.                               |
| `tests/modules/trackball_example`              | Интеграция трекбола/оптического сенсора с хуком `hook_mouse_move` для drag-scroll на слое.               |
| `tests/modules/bmi270_airmouse`                | Аэромышь на базе 6-осевого IMU гироскопа BMI270 через универсальный `hal_i2c.h` и `mouse_move()`.        |
| `keyboards/omsk/modules/midi_jack`             | Физический транспорт DIN-5 / TRS MIDI Jack через аппаратный UART (31250 бод) через хук `hook_midi_send`. |
| `keyboards/magneteno/modules/matrix_magneteno` | Кастомный драйвер сканирования матрицы Hall-Effect через мультиплексор SN74LV4052A.                      |

## 9. Сборка модулей в изолированном репозитории и CI/CD

Пользовательские модули не обязательно хранить внутри дерева исходных кодов DMK. Вы можете расположить их в своем отдельном репозитории конфигурации (например, в папке `modules/my_module`) и передавать относительный или абсолютный путь в CMake через аргумент `-DDMK_MODULES`.

Полный пример организации репозитория конфигурации и готовый шаблон автоматической матричной сборки через **GitHub Actions CI/CD** описан в [Руководстве по сборке (build.md)](build.md#автоматическая-сборка-в-своем-репозитории-github-actions).

## Модули на Rust, Zig и Go через FFI

FFI (Foreign Function Interface) позволяет DMK и модулю вызывать функции друг друга через C ABI. Соберите модуль для того же MCU и ABI, что и прошивку, и подключите статическую библиотеку через `module.cmake`. Библиотека войдёт в образ прошивки.

### Пример на Rust для RP2040

[Пример для RP2040](../../tests/modules/rust_ffi) экспортирует `keyboard_platform_init` и `hook_process_key` прямо из Rust с `#![no_std]`. Rust объявляет `hal_i2c_init`, `hal_i2c_read_reg` и `keyboard_send_key` в блоке `unsafe extern "C"` и вызывает их без C-обёртки. DMK инициализирует шину через Rust-хук. При нажатии F24 модуль читает регистр 0 по адресу I²C `0x68` и посылает F23, если устройство вернуло `0x42`. Решение сохраняется до отпускания. В хостовом тесте ответы задают C-заглушки. Пример использует GPIO20/21 на Nizkoteno. Для проверки на плате нужна назначенная F24 и устройство с ожидаемым ответом.

Сверяйте сигнатуры с заголовками C. На RP2040 `pin_t` соответствует `u8`, `size_t` — `usize`, а C `bool` — Rust `bool`. Буфер должен оставаться действительным до завершения вызова I²C. Код проверяет возвращаемый статус. Эти вызовы I²C рассчитаны на контекст задачи, а отправка клавиш в примере происходит из задачи клавиатуры. Уникальный символ, заданный компоновщику, извлекает объект Rust из статического архива. Без явной ссылки компоновщику может хватить слабых реализаций хуков DMK. CI запускает хостовый тест и собирает пример под RP2040.

Выполните команды из корня DMK. Нужны ARM-тулчейн и установленный через rustup Rust с поддержкой редакции 2024.

```sh
rustup target add thumbv6m-none-eabi
cmake -S . -B build-rust-ffi -DKEYBOARD=nizkoteno -DMCU=rp2040 \
  -DDMK_MODULES=tests/modules/rust_ffi -DDMK_RUSTC="$(rustup which rustc)"
cmake --build build-rust-ffi
```

Для Zig подходит тот же подход с экспортом функций через C ABI и статической библиотекой под целевой MCU. Для Go на микроконтроллере потребуется отдельный эксперимент с TinyGo, чтобы проверить запуск его среды выполнения рядом с FreeRTOS. Этот пример покрывает Rust на RP2040.

---

## Внешние платформы MCU

Новый микроконтроллер можно поддерживать вне DMK, в том числе в отдельном репозитории конфигов. **Платформенный пакет** загружается до CMake `project()` и выбирает компилятор, SDK, startup и порт FreeRTOS. Обычный `module.cmake` подключается позже, когда цель прошивки уже создана, и предназначен для функций клавиатуры.

### Что положить в репозиторий

```text
my-configs/
├── keyboards/my_keyboard/
│   ├── config.h
│   ├── matrix_custom.c                 # при необходимости
│   └── modules/my_feature/module.cmake # обычные модули
└── platforms/my_mcu/
    ├── platform.cmake                  # обязательный манифест платформы
    ├── platform.c                      # тактирование/init/reset/bootloader
    ├── startup.S
    ├── memory.ld
    ├── freertos_port/                  # порт для выбранного CPU/компилятора
    ├── include/
    │   ├── pin_defs.h                  # pin_t и имена пинов
    │   ├── FreeRTOSConfig.h
    │   └── tusb_config.h               # если используется TinyUSB
    ├── drivers/
    │   ├── gpio.c
    │   ├── adc.c                       # если нужен АЦП
    │   ├── i2c.c                       # если используется I2C
    │   └── spi.c                       # если используется SPI
    └── sdk/                            # SDK или подмодуль
```

В `keyboards/my_keyboard/config.h`:

```c
#define DEFAULT_MCU my_mcu
#define DMK_PLATFORM_DIR "../../platforms/my_mcu"
```

Для выбора MCU/платформы используйте одно безусловное литеральное определение: этот этап поиска не вычисляет условные ветки препроцессора. Путь в кавычках считается от каталога этого `config.h`, а не от DMK или каталога сборки. Его читает CMake; загрузчика платформ во время работы нет. Идентификатор MCU должен быть допустимым идентификатором C, например `my_mcu`.

Приоритет выбора:

1. Явный `DMK_PLATFORM_DIR` в CMake или `--platform-dir` в CLI.
2. Литеральная строка `#define DMK_PLATFORM_DIR "..."` в выбранном конфиге.
3. `<каталог клавиатуры>/platforms/<MCU>`, затем `<каталог клавиатуры>/platform`.
4. `<корень Git-репозитория конфигов>/platforms/<MCU>`.
5. Встроенная платформа DMK.

Если явно выбранный пакет не содержит `platform.cmake`, конфигурация завершается ошибкой, без незаметного перехода на другую платформу. Поиск от корня Git работает в checkout; для архива без `.git` задайте путь в конфиге или явно. Если клавиатур несколько, указывайте каталог нужной клавиатуры.

### Контракт `platform.cmake`

Файл выполняется **до** `project()`: здесь задаются toolchain/компилятор и SDK. Используйте абсолютные пути от `${PLATFORM_DIR}`, `${DMK_ROOT}` или `${CMAKE_CURRENT_LIST_DIR}`. Вторую цель прошивки создавать не нужно.

Основные переменные:

- `PLATFORM_SRC` — startup, инициализация, SDK, порт FreeRTOS, USB-стек/DCD и транспорт. `${FREERTOS_COMMON_SRC}` содержит общие исходники FreeRTOS из DMK; добавляйте их один раз, если используете это ядро.
- `PLATFORM_INC` — каталоги заголовков SDK, порта и конфигурации. Они идут перед общими include-путями DMK, позволяя предоставить `pin_defs.h`, `FreeRTOSConfig.h` и настройки USB-стека.
- `PLATFORM_DEFS` — определения препроцессора цели.
- `PLATFORM_LIBS` — библиотеки SDK и параметры линковки, включая linker script при необходимости.

Одного манифеста недостаточно: порт реализует API выбранных функций. GPIO и точки входа платформы объявлены в `dmk_core/include/hal_gpio.h`: `platform_init`, reset/bootloader, GPIO, задержки и snapshot. Контракты шин находятся в `hal_adc.h`, `hal_i2c.h`, `hal_spi.h`. Сигнатуры и типы общего API должны совпадать. Платформа предоставляет векторы/обработчики прерываний, тактирование и USB DCD. Конфигурация FreeRTOS должна соответствовать порту CPU, частоте, приоритетам IRQ, памяти и используемым DMK hooks/способам выделения памяти; встроенные настройки известных MCU не заменяют конфигурацию нового порта.

При использовании транспорта TinyUSB из DMK включите в `PLATFORM_SRC` файлы `dmk_core/drivers/app_usb_tinyusb.c`, `usb_descriptors.c` и необходимые исходники TinyUSB/MCU. При замене транспорта реализуйте API `app_usb_hid.h` и поддержку включённых VIA/консоли самостоятельно.

Дополнительные функции манифеста:

```cmake
# Вызывается после настройки цели и обычных модулей.
function(platform_configure_target target)
    target_compile_definitions(${target} PRIVATE MY_PORT_OPTION=1)
endfunction()

# Формирование артефактов остаётся задачей платформы.
function(platform_post_build target)
    add_custom_command(TARGET ${target} POST_BUILD
        COMMAND ${CMAKE_OBJCOPY} -O binary
                $<TARGET_FILE:${target}> ${CMAKE_BINARY_DIR}/${target}.bin)
endfunction()
```

### Замена аппаратных драйверов

У внешней платформы автоматически используется каталог `drivers/`. Файл с совпадающим именем заменяет выбранный исходник в списке ядра или в `PLATFORM_SRC`. Например, `drivers/gpio.c` реализует GPIO платформы, а `drivers/app_usb_tinyusb.c` может заменить транспорт. Программные функции вроде слоёв и HT таким способом не заменяются. Опциональные драйверы шин выбираются только при их использовании конфигом/модулями.

Другой каталог задаётся переменной `DMK_PLATFORM_DRIVER_DIR` в манифесте: путь абсолютный или относительно платформы. Если несколько реализаций объединены в одном файле/библиотеке, исключите стандартные драйверы по именам и добавьте свои реализации:

```cmake
set(DMK_PLATFORM_EXCLUDE_DRIVERS gpio.c adc.c)
list(APPEND PLATFORM_SRC "${PLATFORM_DIR}/hal_combined.c")
```

Исключение файла не отключает функцию: её API всё равно должен быть реализован. Хранение настроек, RGB и split также требуют поддержки платформой, если они включены. Зависимости SDK и функций выбирает платформенный пакет. Сохраняйте лицензии SDK, RTOS и заимствованных частей порта.

### Дополнительные переопределения платформы

Платформа может добавить следующие файлы в путь включения через `PLATFORM_INC`. Рабочие примеры есть в пакетах клавиатур.

- `dmk_platform_gpio.h` предоставляет inline-функции GPIO и снимков состояния для внешней платформы. Соответствующий GPIO-драйвер выбирается через `DMK_PLATFORM_DRIVER_DIR`.
- `dmk_platform_freertos.h` задаёт параметры FreeRTOS до применения общих значений по умолчанию. Ядро FreeRTOS и вызывающий код должны использовать одинаковые значения.
- `dmk_platform_usb.h` предоставляет настройки и вспомогательные функции общему транспорту TinyUSB. Например, `DMK_USB_ENUMERATION_WAIT_MS` задаёт интервал опроса при USB-инициализации.
- Для хранилища Vial добавьте исходник в `PLATFORM_SRC` и реализуйте `vial_platform_storage_load` и `vial_platform_storage_save_now`. Можно также определить обе функции в `dmk_platform_vial_storage.inc` в пути включения. Vial подключает этот файл напрямую и пропускает слабые реализации загрузки и сохранения. При `VIA_FULL_SETTINGS_RESET` файл `dmk_platform_vial_reset.inc` может реализовать `vial_platform_settings_reset`.

### Локальная сборка и удалённые репозитории конфигов

Копировать файлы в `dmk/keyboards/` и `dmk/platforms/` не требуется:

```bash
./build_all.sh -b /path/to/my-configs/keyboards/my_keyboard \
  --build-dir /path/to/build-my-mcu

./build_all.sh -b /path/to/my-configs/keyboards/my_keyboard \
  --platform-dir /path/to/my-platform --build-dir /path/to/build-my-mcu

cmake -S /path/to/dmk -B /path/to/build-my-mcu \
  -DKEYBOARD_DIR=/path/to/my-configs/keyboards/my_keyboard -DMCU=my_mcu
cmake --build /path/to/build-my-mcu --parallel
```

При смене toolchain используйте отдельный или чистый каталог сборки. Форматы выходных файлов определяет `platform_post_build`. Встроенные команды прошивки через USB/программатор в `build_all.sh` не получают поддержку нового MCU автоматически: используйте процедуру своего порта.

В workflow репозитория конфигов достаточно checkout двух репозиториев и сборки непосредственно из конфигурационного дерева:

```yaml
- uses: actions/checkout@v7
  with:
    path: configs
    submodules: recursive
- uses: actions/checkout@v7
  with:
    repository: aroum/dmk
    ref: dev # для воспроизводимости закрепите проверенный коммит
    path: dmk
    submodules: recursive
# Установите необходимые вашему порту toolchain/SDK.
- uses: astral-sh/setup-uv@v10.3.3
- run: |
    bash dmk/build_all.sh \
      -b "$GITHUB_WORKSPACE/configs/keyboards/my_keyboard" \
      --build-dir "$GITHUB_WORKSPACE/build-my-mcu"
```

Саму платформу также можно checkout отдельно или подключить подмодулем и выбрать через `--platform-dir`. DMK не скачивает SDK и не выполняет удалённые манифесты по URL автоматически.

Пример `tests/platform_repo_example/` использует новый идентификатор `external_demo`, для интеграционного теста сборки. Не прошивайте его в реальную клавиатуру. CI клонирует пример как независимый репозиторий и собирает ARM ELF, `.bin` и `.hex`, проверяя замену HAL и обычный модуль. Локальный запуск:

```bash
DMK_TEST_EXTERNAL_ARM=1 uv run python3 -m unittest tests.test_external_platform
```

Нужны Arm GCC/newlib и инициализированные SDK-подмодули DMK. Без ARM-компилятора host-тесты проверяют выбор путей, приоритет, замену драйверов и ошибки отсутствующего манифеста. Успешная сборка не подтверждает электрическую совместимость нового MCU или тайминги USB/Flash/тактирования.
