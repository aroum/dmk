# Документация DMK Firmware

Добро пожаловать в документацию по прошивке **DMK**.

**Язык / Language:** [Русский](README.md) | [English](../en/README.md)

---

## Разделы документации

1. **[Конфигурация (`config.h`)](config.md)**\
   Настройка клавиатуры, USB VID/PID, кроссплатформенная конфигурация для RP2040, RP2350, Миландр, nRF52840, Байкал, параметры подсветки RGB, энкодеров и индикаторов.

2. **[Пины и порты (`pins.md`)](pins.md)**\
   Правила указания пинов, форматы именования портов для всех поддерживаемых микроконтроллеров, матричное и прямое подключение.

3. ⌨**[Коды клавиш (`keycodes.md`)](keycodes.md)**\
   Полный справочник кодов клавиш: базовые символы, модификаторы, системные клавиши, мультимедиа и расширенные функции.

4. **[Раскладка и слои (`keymap.md`)](keymap.md)**\
   Управление слоями (`MO`, `TO`, `TG`, `DF`, `OS`), [Hold-Tap](keymap.md#удержание-тап-hold-tap), макросы и аккорды (Chords / Combos).

5. **[Модули (`modules.md`)](modules.md)**\
   Внешние модули, хуки жизненного цикла (`hooks.h`), API HAL (GPIO, SPI, I2C, Analog, USB), дисплеи (U8g2 OLED, Sharp Memory LCD) и драйверы сенсоров/ввода.

6. **[MIDI (`midi.md`)](midi.md)**\
   Настройка MIDI-устройства через USB: отправка нот, контроллеров (CC), Pitch Bend и переключение каналов.

7. **[Сборка прошивки (`build.md`)](build.md)**\
   Инструкция по сборке прошивки через `build_all.sh` / `build_all.ps1`, локальная среда (CMake, Ninja, GCC ARM) и сборка через GitHub Actions.

8. **[Интеграция с Vial / VIA (`vial.md`)](vial.md)**\
   Генерация `vial.json`, настройка динамической раскладки в EEPROM/Flash, разблокировка и безопасность Vial.

9. **[DMK Interactive Assistant (`dia.md`)](dia.md)**\
   Браузерный WebHID-конфигуратор (`tools/dia.html`) для [VIA/Vial](vial.md), просмотра хода клавиш, пошаговой калибровки и настройки [Rapid Trigger](modules.md#5-кастомные-матрицы-датчики-холла-rapid-trigger-mux-трекболы).

---

## Документация по клавиатурам

Для некоторых клавиатур, использующих комплексные модули, имеется отдельная документация в `keyboards/<name>/docs/ru/` (например, для `hhkb_pro` или `hhkb_studio`). Она также рекомендуется к ознакомлению.

- **HHKB Professional (`hhkb_pro`):** [Обзор](../../keyboards/hhkb_pro/README_ru.md) · [Установка](../../keyboards/hhkb_pro/docs/ru/install.md) · [Модели](../../keyboards/hhkb_pro/docs/ru/models.md) · [Железо](../../keyboards/hhkb_pro/docs/ru/hw.md) · [Сборка](../../keyboards/hhkb_pro/docs/ru/build.md) · [Конфигурация](../../keyboards/hhkb_pro/docs/ru/config.md) · [VIA/DIA](../../keyboards/hhkb_pro/docs/ru/via.md) · [Отладка](../../keyboards/hhkb_pro/docs/ru/debug.md) · [Бэкап и восстановление](../../keyboards/hhkb_pro/docs/ru/backup-restore.md)
- **HHKB Studio (`hhkb_studio`):** [Обзор](../../keyboards/hhkb_studio/README_ru.md) · [Документация (EN)](../../keyboards/hhkb_studio/docs/en/install.md)
- **Kabarga (`kabarga`):** [Обзор](../../keyboards/kabarga/README_ru.md)
- **Le Capybara (`le_capybara`):** [Обзор](../../keyboards/le_capybara/README_ru.md)
- **Magneteno (`magneteno`):** [Обзор](../../keyboards/magneteno/README_ru.md)

---

**[DMK Config Wizard (Веб-конфигуратор)](https://htmlpreview.github.io/?https://github.com/aroum/dmk/blob/main/tools/editor/wizard.html)**
