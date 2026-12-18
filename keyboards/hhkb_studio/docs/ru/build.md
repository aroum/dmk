**Язык:** [English](../en/build.md) | [Русский](build.md)

**Документация:** [Установка](install.md) • [Модели](models.md) • [Железо](hw.md) • [Сборка](build.md) • [Конфигурация](config.md) • [VIA/DIA](via.md) • [Отладка](debug.md) • [Бэкап и восстановление](backup-restore.md)

# Сборка

Запускайте сборку из корня репозитория. DMK поддерживает сборку для HHKB Studio ANSI (`PD-ID100B`) и предварительную для JIS (`PD-ID120`).

## Версия компилятора

Установите CMake, Arm GNU Toolchain, Python 3 и uv. Сборка использует uv для генерации заголовка раскладки Vial. Используйте отдельный каталог сборки.

## Команды сборки

```sh
git submodule update --init --recursive platforms/raspberrypi/pico-sdk
./build_all.sh -b hhkb_studio --build-dir build/hhkb-studio
./build_all.sh -b hhkb_studio -d STUDIO_JIS --build-dir build/hhkb-studio-jis
```

При первой сборке CMake загружает зафиксированный пакет CMSIS для STM32L4 от ST. Для использования существующей локальной копии офлайн передайте в CMake `-DFETCHCONTENT_SOURCE_DIR_STUDIO_CMSIS_L4=/path/to/cmsis-device-l4` с ревизией, указанной в `platform/platform.cmake`.

Сборка создаёт ELF, сырой бинарник приложения `.bin` и упакованный `.main.bin`. Для передачи по PFU HID используйте упакованный образ.

## Опциональная частота 80 МГц

Частота системы по умолчанию — 40 МГц. Чтобы собрать ANSI на 80 МГц:

```sh
./build_all.sh -b hhkb_studio -d STUDIO_CLOCK_80MHZ --build-dir build/hhkb-studio-80mhz
```

Флаг частоты не зависит от автодополнения. Передайте `-d STUDIO_CLOCK_80MHZ,STUDIO_AUTOCOMPLETE`, чтобы включить оба.

## Экспериментальное автодополнение английского

Соберите ANSI с `-d STUDIO_AUTOCOMPLETE` или JIS с `-d STUDIO_JIS,STUDIO_AUTOCOMPLETE`. Используйте отдельный каталог сборки для каждого варианта. Флаг включает модель и добавляет переключатель в VIA/DIA. См. [настройки автодополнения](via.md#автодополнение-английского-по-tab).

## Лицензии автодополнения

- Движок инференса взят из [Halo](https://github.com/narasim-teja/halo/tree/197ccdf4cb75ca472892194ec503da7a52685701/makes_sense/firmware/engine) и использует [лицензию Halo](../../platform/completion/LICENSE), дополняющую Apache 2.0.
- Упакованные [веса модели keyboard-36kb](https://huggingface.co/makes-sense/keyboard-36kb/tree/f0d393261beae7d8d9214c6830b83f1c7a862eb0/packed) распространяются под [Apache 2.0](../../platform/completion/APACHE-2.0.txt).
- Адаптер прошивки DMK использует [лицензию MIT](../../../../LICENSE) репозитория.

При распространении образа прошивки с включённым автодополнением включайте тексты лицензии Halo и Apache 2.0.

## Проверка сборки

Проверьте упакованный образ без открытия USB-устройства и запустите хостовые модульные тесты:

```sh
python3 keyboards/hhkb_studio/tools/firmup.py inspect \
    build/hhkb-studio/dmk_hhkb_studio_stm32l433.main.bin
python3 -m unittest discover -s tests/hhkb_studio
```

## Генерация раскладок VIA/DIA и Vial

Используйте один и тот же `keyboards/hhkb_studio/via.json` для ANSI и JIS в VIA/DIA. Каждая сборка генерирует `vial.json` из этого файла и встраивает его в прошивку, включая меню и кастомные кейкоды для DIA. Флаг `STUDIO_JIS` выбирает физическую матрицу и вариант раскладки JIS. Vial считывает встроенное определение с клавиатуры.

## Сборка настольного прошивальщика

```sh
keyboards/hhkb_studio/tools/build_flasher.sh
```

Собирает автономный прошивальщик (PyInstaller упаковывает Python, hidapi и Tk, поэтому пользователям ничего устанавливать не нужно). На macOS требуется Python с поддержкой Tk (`brew install python-tk`). Сборки PyInstaller привязаны к ОС. На Windows из каталога `keyboards/hhkb_studio/tools` установите зависимости командой `python -m pip install hidapi pyserial pyinstaller` и запустите `python -m PyInstaller --noconfirm hhkb_studio_flasher_desktop.spec`. Результат появится в `keyboards/hhkb_studio/tools/dist/`.

## GitHub Actions и релизы

Откройте [Build Firmware](https://github.com/aroum/dmk/actions/workflows/build_test.yml), выберите завершённый запуск и скачайте артефакт **hhkb-studio-flasher-desktop** для вашей ОС. Распакуйте артефакт, затем распакуйте `.tar.gz`, чтобы сохранить вложенные файлы и права на выполнение. На macOS откройте `HHKB Studio Flasher.app`, а на Windows или Linux запустите исполняемый файл внутри каталога `HHKB Studio Flasher`. Не перемещайте исполняемый файл из этого каталога.

Тот же workflow собирает и проверяет артефакты **dmk-hhkb-studio-ansi** и **dmk-hhkb-studio-jis**. Каждый содержит упакованный `.main.bin` для своей раскладки. Сборка использует только открытые зависимости и не требует стокового образа прошивки PFU.

Готовые релизы публикуются на странице [GitHub Releases](https://github.com/aroum/dmk/releases). Для сборок CI скачивайте артефакт прошивки для вашей раскладки и артефакт прошивальщика для вашей ОС отдельно.
