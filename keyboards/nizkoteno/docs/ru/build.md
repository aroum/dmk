# Сборка Nizkoteno

Настройка тулчейна описана в [руководстве по сборке DMK](../../../../docs/ru/build.md).

## Раскладки Nizkoteno

Nizkoteno рассчитана на RP2040 — конфигурация клавиатуры выбирает его автоматически. Используйте отдельный каталог сборки для каждого профиля. Если флаг профиля не указан, собирается раскладка по умолчанию.

| Профиль | Параметр CMake | Необходимые данные |
| --- | --- | --- |
| [Default](layout-default.md) | `-DDEFINE=NIZKOTENO_DEFAULT` | Стандартный тулчейн DMK |
| [PNCATEHO](layout-pncateho.md) | `-DDEFINE=NIZKOTENO_PNCATEHO` | Стандартный тулчейн DMK |
| [T8](layout-t8.md) | `-DDEFINE=NIZKOTENO_T8` | Python 3, русский словарь, русские веса INT8 S1 `.mks1` |

```sh
cmake -S . -B build/nizkoteno-default -DKEYBOARD=nizkoteno \
  -DDEFINE=NIZKOTENO_DEFAULT
cmake --build build/nizkoteno-default

cmake -S . -B build/nizkoteno-pncateho -DKEYBOARD=nizkoteno \
  -DDEFINE=NIZKOTENO_PNCATEHO
cmake --build build/nizkoteno-pncateho

cmake -S . -B build/nizkoteno-t8 -DKEYBOARD=nizkoteno \
  -DDEFINE=NIZKOTENO_T8 \
  -DNIZKOTENO_DICTIONARY=/path/to/ru-400k.combined.gz \
  -DNIZKOTENO_S1_WEIGHTS=/path/to/s1-russian.mks1 \
  -DNIZKOTENO_DICTIONARY_WORDS=400000 -DPICO_FLASH_SIZE_BYTES=16777216
cmake --build build/nizkoteno-t8
```

Задайте `PICO_FLASH_SIZE_BYTES` равным физическому объёму флеш-памяти платы (в примере указана плата на 16 МиБ). Профиль T8 по умолчанию включает 400 000 словоформ и генерирует `nizkoteno_t8_via.json` в каталоге сборки. При необходимости уменьшите лимит слов, чтобы прошивка поместилась во флеш-память. Перед публикацией сборки ознакомьтесь с [лицензированием](t8-licensing.md).

Для экспериментального автодополнения и исправления в PNCATEHO выберите `-DDEFINE=NIZKOTENO_LANGUAGE_MODEL` в отдельном каталоге сборки. Укажите `NIZKOTENO_DICTIONARY` и при необходимости `NIZKOTENO_DICTIONARY_WORDS` (по умолчанию 30 000). Для нейросетевого ранжирования передайте `NIZKOTENO_S1_WEIGHTS` или `NIZKOTENO_S2_WEIGHTS`. Флаг `-DNIZKOTENO_S1_FULL_COMPLETION=ON` требует модель S1. Импортируйте сгенерированный `nizkoteno_language_model_via.json` для настройки автодополнения и исправления.

## Хранение во флеш-памяти

Модули T8 и языковой модели выбирают собственные банки журнала VIA/Vial через `dmk_rp_configure_vial_storage`. Смещения начала банков отсчитываются в секторах по 4 КиБ от конца флеш-памяти. T8 использует смещения 12 и 14. Профиль языковой модели использует смещения 8 и 10, а настройки автодополнения и исправления хранит в отдельном журнале со смещениями 11 и 12. Если журнал пуст, эти профили запускаются со встроенной раскладкой.

## Пьезоизлучатель и USB MIDI

Соберите профиль командой `./build_all.sh -b nizkoteno -d PIEZO`. Подключите пассивный пьезоизлучатель между контактом 2 разъёма J2 (GPIO29) и контактом 10 (GND) через последовательный резистор на выводе GPIO29. [Схема включения Murata](https://www.murata.com/support/faqs/sound/sounder/char/sch0001) Другой вывод с поддержкой ШИМ можно выбрать через `PIEZO_PIN`. Максимальный коэффициент заполнения по умолчанию равен 50% и задаётся параметром `PIEZO_DUTY_PERCENT`.

Клавиши 1–8 отправляют по MIDI C3, D3, E3, F3, G3, A3, B3 и C4. Удерживайте клавишу 9 для понижения на октаву или клавишу 10 для повышения. При удержании обеих клавиш действует повышение. При нажатии и отпускании клавиш устройство отправляет USB MIDI Note On и Note Off. Входящие ноты USB MIDI также звучат на пьезоизлучателе. Он воспроизводит одну ноту за раз и после отпускания возвращается к последней удерживаемой ноте. RGB подсвечивает звучащую ноту, если она соответствует клавише на текущем слое, и показывает активный сдвиг октавы.

Резонансная частота PKM11-4A0 близка к 4 кГц. При `PIEZO_OCTAVE_SHIFT=0` высота звука пьезо совпадает с нотой MIDI. Большее значение повышает звук пьезо, сохраняя номера нот USB MIDI. Измеренный порядок светодиодов задаётся в `RGB_MAP`.

Профиль использует отдельное хранилище VIA/Vial по смещениям 16 и 18 секторов.
