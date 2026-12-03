[CmdletBinding()]
param(
    [Alias("c")][switch]$Clean,
    [Alias("f")][switch]$Flash,
    [Alias("u")][switch]$UsbFlash,
    [switch]$Dfu,
    [switch]$Uf2,
    [Alias("h")][switch]$Help,
    [Alias("b")][string]$Keyboard = "corne",
    [string]$Mcu = "",
    [Alias("p")][string]$Probe = "j-link",
    [string]$Memory = "",
    [string]$NrfPort = "",
    [Alias("d")][string]$Define = "",
    [Alias("m")][string]$Modules = "",
    [string]$Lang = ""
)

$ErrorActionPreference = "Stop"

# --- LANGUAGE CONFIG ---
$CURRENT_LANG = "ru"
# -----------------------

$ScriptDir = $PSScriptRoot

# Обработка смены языка (перезапись самого файла)
if ($Lang) {
    if ($Lang -notin @("ru", "en")) {
        Write-Host "Invalid language / Неверный язык: $Lang. Use 'ru' or 'en'." -ForegroundColor Red
        exit 1
    }
    
    $scriptPath = $MyInvocation.MyCommand.Path
    $content = Get-Content -Path $scriptPath -Raw
    $content = $content -replace '(?m)^\$CURRENT_LANG\s*=\s*".*"', "`$CURRENT_LANG = `"$Lang`""
    Set-Content -Path $scriptPath -Value $content
    
    if ($Lang -eq "en") {
        Write-Host "Language successfully changed to English." -ForegroundColor Green
    } else {
        Write-Host "Язык успешно изменен на русский." -ForegroundColor Green
    }
    exit 0
}

# --- LOCALIZATION STRINGS ---
if ($CURRENT_LANG -eq "en") {
    $MSG_ERR_KBD_NOT_FOUND = "Keyboard not found in"
    $MSG_AVAIL_KBD = "Available keyboards:"
    $MSG_CLEAN_DIR = "=== Cleaning build directory ==="
    $MSG_INIT_CMAKE = "=== Initializing CMake ==="
    $MSG_BUILD = "=== Building"
    $MSG_BUILD_SUCCESS = "=== Build successful:"
    $MSG_BIN = "Binary:"
    $MSG_UF2_READY_CMAKE = "UF2 is ready (generated via CMake):"
    $MSG_ERR_ELF2UF2 = "elf2uf2 not found! Please install pico-sdk."
    $MSG_ERR_ELF_NOT_FOUND = "ELF not found:"
    $MSG_GEN_UF2 = "=== Generating UF2 ==="
    $MSG_UF2_READY = "UF2 is ready:"
    $MSG_ERR_UF2_NOT_FOUND = "UF2 not found:"
    $MSG_UF2_UNSUPPORTED = "UF2 is not supported for"
    $MSG_ERR_PROBE_CONF = "Probe config not found:"
    $MSG_FLASH_DEBUG = "=== Flashing via debugger ==="
    $MSG_FLASH_SUCCESS = "=== Flash successful ==="
    $MSG_ERR_HEX_NOT_FOUND = "HEX not found:"
    $MSG_ERR_NRF_SCRIPT = "Flash script not found:"
    $MSG_FLASH_USB_NRF = "=== Flashing via USB (adafruit-nrfutil) ==="
    $MSG_NRF_DFU_HINT = "Make sure the board is in DFU mode (double click Reset button)."
    $MSG_FLASH_FAILED = "=== Flash failed ==="
    $MSG_ERR_PICOTOOL = "picotool not found! Please install it."
    $MSG_ERR_DFU_UTIL = "dfu-util not found! Please install it."
    $MSG_FLASH_USB = "=== Flashing via USB ==="
    $MSG_FLASH_USB_DFU = "=== Flashing via USB (dfu-util) ==="
    $MSG_MILANDR_DFU_HINT = "Make sure the board is in DFU mode (hold PB6/button, press Reset, then release PB6)."
    $MSG_MILANDR_UF2_HINT = "Waiting for Milandr UF2 drive (K1986VE92FI)... Double-reset or hold PB6 on reset."
    $MSG_PICO_BOOTSEL_ERR = "Device not found in BOOTSEL mode or USB-ready mode."
    $MSG_PICO_BOOTSEL_ACT = "Action Required: Hold BOOTSEL, press Reset, then release BOOTSEL."
    $MSG_PICO_PRESS_KEY = "Press any key when device is ready..."
    $MSG_PICO_CONT = "Continuing..."
    $MSG_PICO_UPLOAD = "Uploading"
    $MSG_PICO_SUCCESS = "Flash Successful! Program started."
    $MSG_PICO_FAIL = "Flash failed! Check connection."
    $MSG_USB_UNSUPPORTED = "USB-flash is not supported for"
} else {
    $MSG_ERR_KBD_NOT_FOUND = "Клавиатура не найдена в"
    $MSG_AVAIL_KBD = "Доступные клавиатуры:"
    $MSG_CLEAN_DIR = "=== Очистка директории сборки ==="
    $MSG_INIT_CMAKE = "=== Инициализация CMake ==="
    $MSG_BUILD = "=== Сборка"
    $MSG_BUILD_SUCCESS = "=== Сборка успешна:"
    $MSG_BIN = "Бинарник:"
    $MSG_UF2_READY_CMAKE = "UF2 готов (сгенерирован через CMake):"
    $MSG_ERR_ELF2UF2 = "elf2uf2 не найден! Установите pico-sdk."
    $MSG_ERR_ELF_NOT_FOUND = "ELF не найден:"
    $MSG_GEN_UF2 = "=== Генерация UF2 ==="
    $MSG_UF2_READY = "UF2 готов:"
    $MSG_ERR_UF2_NOT_FOUND = "UF2 не найден:"
    $MSG_UF2_UNSUPPORTED = "UF2 не поддерживается для"
    $MSG_ERR_PROBE_CONF = "Конфиг отладчика не найден:"
    $MSG_FLASH_DEBUG = "=== Прошивка через отладчик ==="
    $MSG_FLASH_SUCCESS = "=== Прошивка успешна ==="
    $MSG_ERR_HEX_NOT_FOUND = "HEX не найден:"
    $MSG_ERR_NRF_SCRIPT = "Скрипт прошивки не найден:"
    $MSG_FLASH_USB_NRF = "=== Прошивка через USB (adafruit-nrfutil) ==="
    $MSG_NRF_DFU_HINT = "Убедитесь, что плата переведена в режим DFU (двойное нажатие кнопки Reset)."
    $MSG_FLASH_FAILED = "=== Прошивка не удалась ==="
    $MSG_ERR_PICOTOOL = "picotool не найден! Установите его."
    $MSG_ERR_DFU_UTIL = "dfu-util не найден! Установите его."
    $MSG_FLASH_USB = "=== Прошивка через USB ==="
    $MSG_FLASH_USB_DFU = "=== Прошивка через USB (dfu-util) ==="
    $MSG_MILANDR_DFU_HINT = "Убедитесь, что плата переведена в режим DFU (зажав кнопку PB6 при сбросе)."
    $MSG_MILANDR_UF2_HINT = "Ожидание диска Milandr UF2 (K1986VE92FI)... Дважды нажмите Reset или зажмите PB6 при сбросе."
    $MSG_PICO_BOOTSEL_ERR = "Устройство не найдено в режиме BOOTSEL или режиме USB."
    $MSG_PICO_BOOTSEL_ACT = "Необходимое действие: Удерживайте BOOTSEL, нажмите Reset, затем отпустите BOOTSEL."
    $MSG_PICO_PRESS_KEY = "Нажмите любую клавишу, когда устройство будет готово..."
    $MSG_PICO_CONT = "Продолжаем..."
    $MSG_PICO_UPLOAD = "Загрузка"
    $MSG_PICO_SUCCESS = "Прошивка успешна! Программа запущена."
    $MSG_PICO_FAIL = "Прошивка не удалась! Проверьте подключение."
    $MSG_USB_UNSUPPORTED = "USB-flash не поддерживается для"
}

# Print RAM/FLASH usage table (same format as Milandr CMake output)
function Show-MemoryUsage {
    param([string]$ElfFile, [string]$Mcu, [string]$MemoryOverride)

    if (-not (Get-Command arm-none-eabi-size -ErrorAction SilentlyContinue)) { return }
    if (-not (Test-Path $ElfFile)) { return }

    $sizeOut = & arm-none-eabi-size $ElfFile 2>$null | Select-Object -Last 1
    $parts = ($sizeOut -split '\s+').Where({ $_ -ne '' })
    if ($parts.Count -lt 3 -or $parts[0] -eq 'text') { return }

    $text = [int64]$parts[0]
    $data = [int64]$parts[1]
    $bss  = [int64]$parts[2]
    $flashUsed = $text + $data
    $ramUsed   = $data + $bss

    # Default sizes per MCU
    switch ($Mcu) {
        "rp2040"   { $flashSize = 2 * 1024 * 1024; $ramSize = 264 * 1024 }
        "rp2350"   { $flashSize = 4 * 1024 * 1024; $ramSize = 520 * 1024 }
        "nrf52840" { $flashSize = 1 * 1024 * 1024; $ramSize = 256 * 1024 }
        "baikal"   { $flashSize = 240 * 1024; $ramSize = 192 * 1024 }
        default    { return } # milandr already printed by CMake
    }

    # Override flash size if --Memory was given (e.g. "2MB", "512KB")
    if ($MemoryOverride -match '^(\d+)(KB|MB)$') {
        $num = [int64]$Matches[1]
        if ($Matches[2] -eq 'KB') { $flashSize = $num * 1024 }
        else                      { $flashSize = $num * 1024 * 1024 }
    }

    function Format-Size([int64]$b) {
        if ($b -ge 1MB)   { return "$([int]($b/1MB)) MB" }
        elseif ($b -ge 1KB) { return "$([int]($b/1KB)) KB" }
        else              { return "$b B" }
    }

    $flashPct = [math]::Round($flashUsed * 100.0 / $flashSize, 2)
    $ramPct   = [math]::Round($ramUsed   * 100.0 / $ramSize,   2)

    Write-Host ("Memory region         Used Size  Region Size  %age Used")
    Write-Host ("           FLASH: {0,11}  {1,11}  {2,8:F2}%" -f "$flashUsed B", (Format-Size $flashSize), $flashPct)
    Write-Host ("             RAM: {0,11}  {1,11}  {2,8:F2}%" -f "$ramUsed B",   (Format-Size $ramSize),   $ramPct)
}

function Show-Help {
    if ($CURRENT_LANG -eq "en") {
        Write-Host "Usage: .\build_all.ps1 [OPTIONS]"
        Write-Host "`nMain parameters:"
        Write-Host "  -b, -Keyboard [NAME]     Keyboard selection (default: corne)"
        Write-Host "  -Mcu [MCU]               MCU selection (milandr/rp2040/rp2350/nrf52840/baikal, default: from config.h or milandr)"
        Write-Host "  -p, -Probe [PROBE]       Debugger selection (j-link, default: j-link)"
        Write-Host "  -Memory [SIZE]           Memory size selection (e.g., 256KB, 512KB, 2MB, 4MB, 16MB)"
        Write-Host "  -NrfPort [PORT]          Port for flashing nRF52840 (e.g., COM3)"
        Write-Host "  -d, -Define [DEF]        Define custom macro during compilation (e.g. SPLIT_LEFT)"
        Write-Host "  -m, -Modules [MODS]      Include user modules (semicolon-separated paths)"
        Write-Host "  -Lang [LANG]             Set script language (ru or en) and save it"
        Write-Host "`nCombined flags (use spaces in PS!):"
        Write-Host "  -c, -Clean               Perform a clean build"
        Write-Host "  -f, -Flash               Flash via debugger"
        Write-Host "  -u, -UsbFlash            Flash via USB (UF2/DFU for RP2040/RP2350/nRF52840/milandr/baikal)"
        Write-Host "  -Dfu                     Force DFU mode when flashing Milandr via USB (default is UF2)"
        Write-Host "  -Uf2                     Generate UF2 file (for RP2040/RP2350/nRF52840/milandr/baikal)"
        Write-Host "  -h, -Help                Show this help"
        Write-Host "`nExamples:"
        Write-Host "  .\build_all.ps1 -Keyboard corne -Clean -Flash"
        Write-Host "  .\build_all.ps1 -Keyboard corne -Clean -UsbFlash -Uf2 -Mcu rp2040"
        Write-Host "  .\build_all.ps1 -Lang en"
    } else {
        Write-Host "Usage: .\build_all.ps1 [OPTIONS]"
        Write-Host "`nОсновные параметры:"
        Write-Host "  -b, -Keyboard [NAME]     Выбор клавиатуры (по умолчанию: corne)"
        Write-Host "  -Mcu [MCU]               Выбор микроконтроллера (milandr/rp2040/rp2350/nrf52840/baikal, по умолчанию: из config.h или milandr)"
        Write-Host "  -p, -Probe [PROBE]       Выбор отладчика (j-link, по умолчанию: j-link)"
        Write-Host "  -Memory [SIZE]           Выбор размера памяти (e.g., 256KB, 512KB, 2MB, 4MB, 16MB)"
        Write-Host "  -NrfPort [PORT]          Порт для прошивки nRF52840 (например COM3)"
        Write-Host "  -d, -Define [DEF]        Определить пользовательский макрос при сборке (напр. SPLIT_LEFT)"
        Write-Host "  -m, -Modules [MODS]      Подключить модули (пути, разделенные точкой с запятой)"
        Write-Host "  -Lang [LANG]             Установить язык скрипта (ru или en) и сохранить"
        Write-Host "`nКомбинированные флаги (в PS пишутся через пробел!):"
        Write-Host "  -c, -Clean               Выполнить чистую сборку"
        Write-Host "  -f, -Flash               Прошить через отладчик"
        Write-Host "  -u, -UsbFlash            Прошить через USB (UF2/DFU для RP2040/RP2350/nRF52840/milandr/baikal)"
        Write-Host "  -Dfu                     Принудительный режим DFU для Миландра (по умолчанию UF2)"
        Write-Host "  -Uf2                     Сгенерировать UF2-файл (для RP2040/RP2350/nRF52840/milandr/baikal)"
        Write-Host "  -h, -Help                Показать справку"
        Write-Host "`nПримеры:"
        Write-Host "  .\build_all.ps1 -Keyboard corne -Clean -Flash"
        Write-Host "  .\build_all.ps1 -Keyboard corne -Clean -UsbFlash -Uf2 -Mcu rp2040"
        Write-Host "  .\build_all.ps1 -Lang ru"
    }
}

if ($Help) {
    Show-Help
    exit 0
}

# Проверка существования клавиатуры (встроенной или по внешнему пути)
$KeyboardDir = ""
$KbdBase = ""

if (Test-Path $Keyboard -PathType Container) {
    $KeyboardDir = (Resolve-Path $Keyboard).Path
    if (-not (Test-Path (Join-Path $KeyboardDir "config.h")) -and (Test-Path (Join-Path $KeyboardDir "keyboards"))) {
        $subDirs = Get-ChildItem -Path (Join-Path $KeyboardDir "keyboards") -Directory
        foreach ($sub in $subDirs) {
            if (Test-Path (Join-Path $sub.FullName "config.h")) {
                $KeyboardDir = $sub.FullName
                break
            }
        }
    }
    $KbdBase = Split-Path -Leaf $KeyboardDir
} elseif (Test-Path (Join-Path $ScriptDir "keyboards" $Keyboard)) {
    $KeyboardDir = Join-Path $ScriptDir "keyboards" $Keyboard
    $KbdBase = $Keyboard
} else {
    Write-Host "$MSG_ERR_KBD_NOT_FOUND $(Join-Path $ScriptDir "keyboards" $Keyboard)" -ForegroundColor Red
    Write-Host $MSG_AVAIL_KBD
    Get-ChildItem -Path (Join-Path $ScriptDir "keyboards") -Directory | Select-Object -ExpandProperty Name
    exit 1
}

if (-not (Test-Path (Join-Path $KeyboardDir "config.h") -PathType Leaf)) {
    [Console]::Error.WriteLine("Keyboard configuration not found: " + (Join-Path $KeyboardDir "config.h"))
    exit 1
}

# Определение целевого MCU (из config.h по умолчанию, либо переопределение через параметр -Mcu)
if (-not $PSBoundParameters.ContainsKey('Mcu') -or [string]::IsNullOrWhiteSpace($Mcu)) {
    if (Test-Path (Join-Path $KeyboardDir "config.h")) {
        $cfgContent = Get-Content -Path (Join-Path $KeyboardDir "config.h") -Raw
        if ($cfgContent -match '(?m)^\s*#\s*define\s+(?:DEFAULT_MCU|MCU_DEFAULT|MCU)\s+["'']?([a-zA-Z0-9_]+)["'']?') {
            $Mcu = $Matches[1].ToLower()
        } elseif ($cfgContent -match '(?m)^\s*#\s*define\s+MCU_(RP2040|RP2350|NRF52840|MILANDR|BAIKAL)\b') {
            $Mcu = $Matches[1].ToLower()
        }
    }
}
if ([string]::IsNullOrWhiteSpace($Mcu)) {
    $Mcu = "milandr"
}

# Настройка целевого имени
$Suffix = ""
if ($Define -and $KbdBase -ne "hhkb_pro") {
    $defLower = $Define.ToLower()
    if ($defLower.Contains("left")) {
        $Suffix = "_left"
    } elseif ($defLower.Contains("right")) {
        $Suffix = "_right"
    } else {
        $cleanDef = (($defLower -replace ',', '-') -replace '[^a-z0-9_-]', '')
        if ($cleanDef) { $Suffix = "_$cleanDef" }
    }
}
$TargetName = "dmk_${KbdBase}_${Mcu}${Suffix}"
$BuildDir = Join-Path $ScriptDir "build"
if ($KbdBase -eq "hhkb_pro" -and $Mcu -eq "stm32l072") { $BuildDir = Join-Path $BuildDir "hhkb-pro-script" }
$HrdProbe = Join-Path $ScriptDir "platforms\milandr\dep\probe\jlink4swd.cfg"

if ($Clean) {
    Write-Host $MSG_CLEAN_DIR -ForegroundColor Yellow
    if (Test-Path $BuildDir) { Remove-Item -Path $BuildDir -Recurse -Force }
}

if (-not (Test-Path $BuildDir)) { New-Item -ItemType Directory -Path $BuildDir -Force | Out-Null }
& {
    Write-Host $MSG_INIT_CMAKE -ForegroundColor Yellow

    
    $CmakeArgs = @("-S", $ScriptDir, "-B", $BuildDir, "-DKEYBOARD=$KbdBase", "-DKEYBOARD_DIR=$KeyboardDir", "-DMCU=$Mcu")
    if ($Mcu -eq "rp2350") { $CmakeArgs += "-DPICO_PLATFORM=rp2350" }
    if ($Memory) { $CmakeArgs += "-DMEMORY=$Memory" }
    if ($Define) { $CmakeArgs += "-DDEFINE=$Define" }
    if ($KbdBase -eq "hhkb_pro" -and -not $Define) { $CmakeArgs += "-DDEFINE=" }
    if ($Modules) { $CmakeArgs += "-DDMK_MODULES=$Modules" }
    if ($Mcu -eq "milandr") {
        if ($Dfu) {
            $CmakeArgs += "-DBOOTLOADER_TYPE=DFU"
        } elseif ($UsbFlash -or $Uf2) {
            $CmakeArgs += "-DBOOTLOADER_TYPE=UF2"
        }
    }
    
    # В Windows CMake по умолчанию использует Visual Studio, если он установлен. 
    # Если вы хотите принудительно использовать Unix Makefiles (MinGW) или Ninja, 
    # раскомментируйте одну из строк ниже:
    # $CmakeArgs = @("-G", "Ninja") + $CmakeArgs
    # $CmakeArgs = @("-G", "MinGW Makefiles") + $CmakeArgs

    & cmake $CmakeArgs
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
}

Write-Host "$MSG_BUILD $TargetName ===" -ForegroundColor Yellow
$Jobs = $env:NUMBER_OF_PROCESSORS
if (-not $Jobs) { $Jobs = 4 }

& cmake --build $BuildDir -j $Jobs

if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

Write-Host "$MSG_BUILD_SUCCESS $TargetName ===" -ForegroundColor Green
Write-Host "$MSG_BIN $BuildDir\$TargetName"

# Print memory usage for platforms that don't get it from CMake linker output
if ($Mcu -ne "milandr") {
    $ElfEarly = Join-Path $BuildDir $TargetName
    if (-not (Test-Path $ElfEarly)) { $ElfEarly = Join-Path $BuildDir "${TargetName}.elf" }
    Show-MemoryUsage -ElfFile $ElfEarly -Mcu $Mcu -MemoryOverride $Memory
}

$ElfFile = Join-Path $BuildDir $TargetName
if (-not (Test-Path $ElfFile)) { $ElfFile = Join-Path $BuildDir "${TargetName}.elf" }
$BinFile = Join-Path $BuildDir "${TargetName}.bin"
$Uf2File = Join-Path $BuildDir "${TargetName}.uf2"

# Проверка и генерация UF2-файла
switch ($Mcu) {
    { $_ -in "rp2040", "rp2350" } {
        if (Test-Path $Uf2File) {
            Write-Host "$MSG_UF2_READY_CMAKE $Uf2File" -ForegroundColor Green
        } elseif ((Get-Command elf2uf2 -ErrorAction SilentlyContinue) -and (Test-Path $ElfFile)) {
            Write-Host $MSG_GEN_UF2 -ForegroundColor Yellow
            & elf2uf2 $ElfFile $Uf2File
            Write-Host "$MSG_UF2_READY $Uf2File" -ForegroundColor Green
        } elseif ($Uf2) {
            if (-not (Get-Command elf2uf2 -ErrorAction SilentlyContinue)) {
                Write-Host $MSG_ERR_ELF2UF2 -ForegroundColor Red
            } elseif (-not (Test-Path $ElfFile)) {
                Write-Host "$MSG_ERR_ELF_NOT_FOUND $ElfFile" -ForegroundColor Red
            }
        }
    }
    { $_ -in "nrf52840", "baikal", "milandr" } {
        if (Test-Path $Uf2File) {
            Write-Host "$MSG_UF2_READY_CMAKE $Uf2File" -ForegroundColor Green
        } elseif ($Uf2) {
            Write-Host "$MSG_ERR_UF2_NOT_FOUND $Uf2File" -ForegroundColor Red
        }
    }
    default {
        if ($Uf2) {
            Write-Host "$MSG_UF2_UNSUPPORTED ${Mcu}." -ForegroundColor Yellow
        }
    }
}

# Прошивка через отладчик (OpenOCD)
if ($Flash) {
    if (-not (Test-Path $ElfFile)) {
        Write-Host "$MSG_ERR_ELF_NOT_FOUND $ElfFile" -ForegroundColor Red
        exit 1
    }

    if (-not (Test-Path $BinFile)) {
        & arm-none-eabi-objcopy -O binary $ElfFile $BinFile
    }

    if (-not (Test-Path $HrdProbe)) {
        Write-Host "$MSG_ERR_PROBE_CONF $HrdProbe" -ForegroundColor Red
        exit 1
    }

    Write-Host "$MSG_FLASH_DEBUG ($TargetName)" -ForegroundColor Yellow
    & openocd -f $HrdProbe -c "init" -c "halt" -c "program ${BinFile} verify reset 0x08000000" -c "exit"
    Write-Host $MSG_FLASH_SUCCESS -ForegroundColor Green
}

# Прошивка через USB
if ($UsbFlash) {
    switch ($Mcu) {
        "nrf52840" {
            $NrfFlashScript = Join-Path $ScriptDir "tools\nrfutil\flash_nrf.py"
            $HexFile = Join-Path $BuildDir "${TargetName}.hex"

            if (-not (Test-Path $HexFile)) {
                Write-Host "$MSG_ERR_HEX_NOT_FOUND $HexFile" -ForegroundColor Red
                exit 1
            }

            if (-not (Test-Path $NrfFlashScript)) {
                Write-Host "$MSG_ERR_NRF_SCRIPT $NrfFlashScript" -ForegroundColor Red
                exit 1
            }

            Write-Host "$MSG_FLASH_USB_NRF ($TargetName)" -ForegroundColor Yellow
            Write-Host $MSG_NRF_DFU_HINT -ForegroundColor Yellow
            
            $uvArgs = @("run", "--project", $ScriptDir, $NrfFlashScript, "--hex", $HexFile)
            if ($NrfPort) {
                $uvArgs += "--port"
                $uvArgs += $NrfPort
            }

            & uv $uvArgs
            if ($LASTEXITCODE -ne 0) {
                Write-Host $MSG_FLASH_FAILED -ForegroundColor Red
                exit 1
            }
            Write-Host $MSG_FLASH_SUCCESS -ForegroundColor Green
        }
        { $_ -in "rp2040", "rp2350" } {
            if (-not (Get-Command picotool -ErrorAction SilentlyContinue)) {
                Write-Host $MSG_ERR_PICOTOOL -ForegroundColor Red
                exit 1
            }

            if (-not (Test-Path $BinFile)) {
                & arm-none-eabi-objcopy -O binary $ElfFile $BinFile
            }

            Write-Host "$MSG_FLASH_USB ($TargetName)" -ForegroundColor Yellow
            
            $picotoolInfo = & picotool info 2>&1
            if ($LASTEXITCODE -ne 0) {
                Write-Host $MSG_PICO_BOOTSEL_ERR -ForegroundColor Red
                Write-Host $MSG_PICO_BOOTSEL_ACT -ForegroundColor Yellow
                Write-Host $MSG_PICO_PRESS_KEY -NoNewline
                $null = $Host.UI.RawUI.ReadKey("NoEcho,IncludeKeyDown")
                Write-Host "`n$MSG_PICO_CONT"
            }

            Write-Host "$MSG_PICO_UPLOAD ${BinFile}..."
            & picotool load $BinFile -x
            if ($LASTEXITCODE -eq 0) {
                Write-Host $MSG_PICO_SUCCESS -ForegroundColor Green
            } else {
                Write-Host $MSG_PICO_FAIL -ForegroundColor Red
                exit 1
            }
        }
        "milandr" {
            if ($Dfu) {
                if (-not (Get-Command dfu-util -ErrorAction SilentlyContinue)) {
                    Write-Host $MSG_ERR_DFU_UTIL -ForegroundColor Red
                    exit 1
                }

                if (-not (Test-Path $BinFile)) {
                    & arm-none-eabi-objcopy -O binary $ElfFile $BinFile
                }

                Write-Host "$MSG_FLASH_USB_DFU ($TargetName)" -ForegroundColor Yellow
                Write-Host $MSG_MILANDR_DFU_HINT -ForegroundColor Yellow

                & dfu-util -a 0 -d 1209:be92 -D $BinFile
                if ($LASTEXITCODE -ne 0) {
                    Write-Host $MSG_FLASH_FAILED -ForegroundColor Red
                    exit 1
                }
                Write-Host $MSG_FLASH_SUCCESS -ForegroundColor Green
            } else {
                Write-Host "$MSG_FLASH_USB ($TargetName)" -ForegroundColor Yellow
                $flashSuccess = $false

                if (-not (Test-Path $Uf2File)) {
                    Write-Host "$MSG_ERR_UF2_NOT_FOUND $Uf2File" -ForegroundColor Red
                    exit 1
                }

                # Search mounted drives with label K1986VE92FI or UF2
                $drives = Get-Volume | Where-Object { $_.FileSystemLabel -in "K1986VE92FI", "UF2" }
                if ($drives) {
                    foreach ($drive in $drives) {
                        $destPath = $drive.DriveLetter + ":\"
                        Write-Host "Found mounted Milandr UF2 drive: $destPath. Copying UF2..."
                        Copy-Item -Path $Uf2File -Destination $destPath -Force
                        $flashSuccess = $true
                        break
                    }
                }

                if (-not $flashSuccess) {
                    Write-Host $MSG_MILANDR_UF2_HINT -ForegroundColor Yellow
                    for ($i = 0; $i -lt 10; $i++) {
                        Start-Sleep -Seconds 1
                        $drives = Get-Volume | Where-Object { $_.FileSystemLabel -in "K1986VE92FI", "UF2" }
                        if ($drives) {
                            foreach ($drive in $drives) {
                                $destPath = $drive.DriveLetter + ":\"
                                Write-Host "Found mounted Milandr UF2 drive: $destPath. Copying UF2..."
                                Copy-Item -Path $Uf2File -Destination $destPath -Force
                                $flashSuccess = $true
                                break
                            }
                        }
                        if ($flashSuccess) { break }
                    }
                }

                if ($flashSuccess) {
                    Write-Host $MSG_FLASH_SUCCESS -ForegroundColor Green
                } else {
                    Write-Host $MSG_FLASH_FAILED -ForegroundColor Red
                    exit 1
                }
            }
        }
        "baikal" {
            Write-Host "$MSG_FLASH_USB ($TargetName)" -ForegroundColor Yellow
            $flashSuccess = $false

            if (-not (Test-Path $Uf2File)) {
                Write-Host "$MSG_ERR_UF2_NOT_FOUND $Uf2File" -ForegroundColor Red
                exit 1
            }

            # Search mounted drives with label BAIKAL_LI or UF2
            $drives = Get-Volume | Where-Object { $_.FileSystemLabel -in "BAIKAL_LI", "UF2" }
            if ($drives) {
                foreach ($drive in $drives) {
                    $destPath = $drive.DriveLetter + ":\"
                    Write-Host "Found mounted Baikal UF2 drive: $destPath. Copying UF2..."
                    Copy-Item -Path $Uf2File -Destination $destPath -Force
                    $flashSuccess = $true
                    break
                }
            }

            if (-not $flashSuccess) {
                Write-Host "Waiting for Baikal UF2 drive (BAIKAL_LI / UF2)..." -ForegroundColor Yellow
                Write-Host "Please double-reset the board to enter bootloader mode." -ForegroundColor Yellow
                for ($i = 0; $i -lt 10; $i++) {
                    Start-Sleep -Seconds 1
                    $drives = Get-Volume | Where-Object { $_.FileSystemLabel -in "BAIKAL_LI", "UF2" }
                    if ($drives) {
                        foreach ($drive in $drives) {
                            $destPath = $drive.DriveLetter + ":\"
                            Write-Host "Found mounted Baikal UF2 drive: $destPath. Copying UF2..."
                            Copy-Item -Path $Uf2File -Destination $destPath -Force
                            $flashSuccess = $true
                            break
                        }
                    }
                    if ($flashSuccess) { break }
                }
            }

            if ($flashSuccess) {
                Write-Host $MSG_FLASH_SUCCESS -ForegroundColor Green
            } else {
                Write-Host $MSG_FLASH_FAILED -ForegroundColor Red
                exit 1
            }
        }
        default {
            Write-Host "$MSG_USB_UNSUPPORTED ${Mcu}." -ForegroundColor Red
            exit 1
        }
    }
}
