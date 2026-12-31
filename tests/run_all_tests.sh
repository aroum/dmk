#!/bin/bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"

RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
BOLD='\033[1m'
NC='\033[0m'

RUN_MATRIX=false
for arg in "$@"; do
    if [[ "$arg" == "--all" || "$arg" == "--matrix" ]]; then
        RUN_MATRIX=true
    fi
done

echo -e "${BOLD}====================================================${NC}"
echo -e "${BOLD}              DMK Comprehensive Test Suite          ${NC}"
echo -e "${BOLD}====================================================${NC}\n"

clang -std=c11 -Wall -Wextra -Werror -O2 -I "${SCRIPT_DIR}/dmk_core/include" \
    "${SCRIPT_DIR}/tests/test_ht_source_compat.c" -o /tmp/dmk-ht-source-compat
/tmp/dmk-ht-source-compat

clang -std=c11 -Wall -Wextra -Werror -O2 -I "${SCRIPT_DIR}/dmk_core/include" \
    "${SCRIPT_DIR}/tests/test_flash_journal.c" -o /tmp/dmk-flash-journal-test
/tmp/dmk-flash-journal-test

# Runtime integration tests can also run independently, with sanitizers.
bash "${SCRIPT_DIR}/tests/run_runtime_tests.sh"

# 1. C Core Unit Tests
echo -e "${BOLD}[1/3] Running Host-Based C Core Unit Tests...${NC}"
clang -Wall -Wextra -DMATRIX_REPORT_BATCH \
    -I "${SCRIPT_DIR}/tests" \
    -I "${SCRIPT_DIR}/tests/mocks" \
    -I "${SCRIPT_DIR}/dmk_core/include" \
    -I "${SCRIPT_DIR}/dmk_core/config" \
    -I "${SCRIPT_DIR}/dmk_core/features" \
    -I "${SCRIPT_DIR}/dmk_core/core" \
    -I "${SCRIPT_DIR}/dmk_core/drivers" \
    "${SCRIPT_DIR}/tests/test_core.c" -o "${SCRIPT_DIR}/tests/test_core"
"${SCRIPT_DIR}/tests/test_core"
rm -f "${SCRIPT_DIR}/tests/test_core"
clang -Wall -Wextra -I "${SCRIPT_DIR}/tests/mocks" \
    "${SCRIPT_DIR}/tests/test_memory_hooks.c" "${SCRIPT_DIR}/dmk_core/core/memory.c" \
    -o "${SCRIPT_DIR}/tests/test_memory_hooks"
"${SCRIPT_DIR}/tests/test_memory_hooks"
rm -f "${SCRIPT_DIR}/tests/test_memory_hooks"
clang -Wall -Wextra -I "${SCRIPT_DIR}/dmk_core/include" \
    "${SCRIPT_DIR}/tests/test_bounded_heap.c" -o "${SCRIPT_DIR}/tests/test_bounded_heap"
"${SCRIPT_DIR}/tests/test_bounded_heap"
rm -f "${SCRIPT_DIR}/tests/test_bounded_heap"
for heap_size in 3072 8192; do
    clang -Wall -Wextra -DconfigTOTAL_HEAP_SIZE="$heap_size" -I "${SCRIPT_DIR}/tests/heap_mocks" \
        "${SCRIPT_DIR}/tests/test_heap4_failure.c" "${SCRIPT_DIR}/dmk_core/core/memory.c" \
        "${SCRIPT_DIR}/lib/freertos/heap_4.c" -o "${SCRIPT_DIR}/tests/test_heap4_failure"
    "${SCRIPT_DIR}/tests/test_heap4_failure"
done
rm -f "${SCRIPT_DIR}/tests/test_heap4_failure"
clang -Wall -Wextra -I "${SCRIPT_DIR}/tests/mocks" -I "${SCRIPT_DIR}/dmk_core/include" \
    -I "${SCRIPT_DIR}/dmk_core/config" -I "${SCRIPT_DIR}/dmk_core/drivers" \
    "${SCRIPT_DIR}/tests/test_split_packet.c" -o "${SCRIPT_DIR}/tests/test_split_packet"
"${SCRIPT_DIR}/tests/test_split_packet"
rm -f "${SCRIPT_DIR}/tests/test_split_packet"
clang -Wall -Wextra -DDMK_SPLIT_TEST -DNUM_ROWS_SPLIT=2 -DNUM_COLS_SPLIT=3 -DRGB_NUM=3 -DLED_PIN=1 \
    -I "${SCRIPT_DIR}/tests/split_mocks" -I "${SCRIPT_DIR}/tests/mocks" \
    -I "${SCRIPT_DIR}/dmk_core/include" -I "${SCRIPT_DIR}/dmk_core/config" \
    -I "${SCRIPT_DIR}/dmk_core/features" -I "${SCRIPT_DIR}/dmk_core/drivers" \
    "${SCRIPT_DIR}/tests/test_split_protocol.c" "${SCRIPT_DIR}/dmk_core/drivers/split.c" \
    -o "${SCRIPT_DIR}/tests/test_split_protocol"
"${SCRIPT_DIR}/tests/test_split_protocol"
rm -f "${SCRIPT_DIR}/tests/test_split_protocol"
clang -Wall -Wextra -DDMK_SPLIT_TEST -DSPLIT_RIGHT -DNUM_ROWS_SPLIT=2 -DNUM_COLS_SPLIT=3 -DRGB_NUM=3 -DLED_PIN=1 \
    -I "${SCRIPT_DIR}/tests/split_mocks" -I "${SCRIPT_DIR}/tests/mocks" \
    -I "${SCRIPT_DIR}/dmk_core/include" -I "${SCRIPT_DIR}/dmk_core/config" \
    -I "${SCRIPT_DIR}/dmk_core/features" -I "${SCRIPT_DIR}/dmk_core/drivers" \
    "${SCRIPT_DIR}/tests/test_split_protocol.c" "${SCRIPT_DIR}/dmk_core/drivers/split.c" \
    -o "${SCRIPT_DIR}/tests/test_split_protocol"
"${SCRIPT_DIR}/tests/test_split_protocol"
rm -f "${SCRIPT_DIR}/tests/test_split_protocol"
clang -Wall -Wextra -DNUM_ROWS_SPLIT=2 -DNUM_COLS_SPLIT=3 '-DLED_PINS={1,2,3}' \
    -DLED_DEBUG=0 -DLED_HID_CAPS_LOCK=1 -DLED_ACTIVITY_PIN=0 -I "${SCRIPT_DIR}/tests/split_mocks" \
    -I "${SCRIPT_DIR}/tests/mocks" -I "${SCRIPT_DIR}/dmk_core/include" \
    -I "${SCRIPT_DIR}/dmk_core/config" -I "${SCRIPT_DIR}/dmk_core/features" \
    -I "${SCRIPT_DIR}/dmk_core/drivers" "${SCRIPT_DIR}/tests/test_split_led.c" \
    "${SCRIPT_DIR}/dmk_core/drivers/led.c" -o "${SCRIPT_DIR}/tests/test_split_led"
"${SCRIPT_DIR}/tests/test_split_led"
rm -f "${SCRIPT_DIR}/tests/test_split_led"
for rx_pin in 1 2; do
    clang -Wall -Wextra -DDMK_SPLIT_TEST -DMCU_nrf52840 -DSPLIT_UART_HARDWARE \
        -DSPLIT_TX_PIN=1 -DSPLIT_RX_PIN="$rx_pin" -DNUM_ROWS_SPLIT=2 -DNUM_COLS_SPLIT=3 \
        -I "${SCRIPT_DIR}/tests/split_mocks" -I "${SCRIPT_DIR}/tests/mocks" \
        -I "${SCRIPT_DIR}/dmk_core/include" -I "${SCRIPT_DIR}/dmk_core/config" \
        -I "${SCRIPT_DIR}/dmk_core/features" -I "${SCRIPT_DIR}/dmk_core/drivers" \
        "${SCRIPT_DIR}/tests/test_split_nrf.c" "${SCRIPT_DIR}/platforms/nrf52840/split.c" \
        -o "${SCRIPT_DIR}/tests/test_split_nrf"
    "${SCRIPT_DIR}/tests/test_split_nrf"
done
rm -f "${SCRIPT_DIR}/tests/test_split_nrf"
for rx_pin in 1 2; do
    connection=2
    if [[ "$rx_pin" == 2 ]]; then connection=3; fi
    clang -Wall -Wextra -DDMK_SPLIT_TEST -DMCU_rp2040 -DSPLIT_TX_PIN=1 \
        -DSPLIT_RX_PIN="$rx_pin" -DSPLIT_CONNECTION_TYPE="$connection" \
        -DNUM_ROWS_SPLIT=2 -DNUM_COLS_SPLIT=3 -I "${SCRIPT_DIR}/tests/split_mocks" \
        -I "${SCRIPT_DIR}/tests/mocks" -I "${SCRIPT_DIR}/dmk_core/include" \
        -I "${SCRIPT_DIR}/dmk_core/config" -I "${SCRIPT_DIR}/dmk_core/features" \
        -I "${SCRIPT_DIR}/dmk_core/drivers" "${SCRIPT_DIR}/tests/test_split_pio.c" \
        "${SCRIPT_DIR}/platforms/raspberrypi/split.c" -o "${SCRIPT_DIR}/tests/test_split_pio"
    "${SCRIPT_DIR}/tests/test_split_pio"
done
rm -f "${SCRIPT_DIR}/tests/test_split_pio"
for matrix_mode in direct direct-high row col; do
    if [[ "$matrix_mode" == direct ]]; then
        matrix_flags=(-DMATRIX_TYPE_DIRECT_PIN '-DDIRECT_PINS={0,1,2}')
    elif [[ "$matrix_mode" == direct-high ]]; then
        matrix_flags=(-DMATRIX_TYPE_DIRECT_PIN -DDIRECT_PINS_ACTIVE_HIGH '-DDIRECT_PINS={0,1,2}')
    elif [[ "$matrix_mode" == row ]]; then
        matrix_flags=(-DMATRIX_TYPE_ROW2COL -DMATRIX_ACTIVE_LOW '-DROW_PINS={3}' '-DCOL_PINS={0,1,2}')
    else
        matrix_flags=(-DTEST_COL2ROW -DMATRIX_TYPE_COL2ROW -DMATRIX_ACTIVE_LOW '-DROW_PINS={0,1}' '-DCOL_PINS={3}')
    fi
    for scan_mode in poll irq; do
        irq_flags=()
        if [[ "$scan_mode" == irq ]]; then
            irq_flags=(-DMATRIX_SCAN_IRQ -DMATRIX_SCAN_IRQ_DEBOUNCE_PRESS_MS=2 -DMATRIX_SCAN_IRQ_DEBOUNCE_RELEASE_MS=3)
        fi
        clang -Wall -Wextra -Wno-unused-function "${matrix_flags[@]}" ${irq_flags[@]+"${irq_flags[@]}"} \
            -DNUM_ROWS_SPLIT=2 -DNUM_COLS_SPLIT=3 -I "${SCRIPT_DIR}/tests/split_mocks" \
            -I "${SCRIPT_DIR}/tests/mocks" -I "${SCRIPT_DIR}/dmk_core/include" \
            -I "${SCRIPT_DIR}/dmk_core/config" -I "${SCRIPT_DIR}/dmk_core/features" \
            -I "${SCRIPT_DIR}/dmk_core/drivers" "${SCRIPT_DIR}/tests/test_split_direct_matrix.c" \
            "${SCRIPT_DIR}/dmk_core/drivers/matrix.c" -o "${SCRIPT_DIR}/tests/test_split_matrix"
        "${SCRIPT_DIR}/tests/test_split_matrix"
    done
done
rm -f "${SCRIPT_DIR}/tests/test_split_matrix"
peripheral_tests="$(mktemp -d)"
trap 'rm -rf "$peripheral_tests"' EXIT
peripheral_includes=(-I "${SCRIPT_DIR}/tests/split_mocks" -I "${SCRIPT_DIR}/tests/mocks"
    -I "${SCRIPT_DIR}/dmk_core/include" -I "${SCRIPT_DIR}/dmk_core/drivers"
    -I "${SCRIPT_DIR}/dmk_core/features")
clang -Wall -Wextra -Werror "${peripheral_includes[@]}" -DMIDI_ENABLE \
    "${SCRIPT_DIR}/tests/test_output_reports.c" "${SCRIPT_DIR}/dmk_core/features/gamepad.c" \
    "${SCRIPT_DIR}/dmk_core/features/midi.c" -o "$peripheral_tests/output_reports"
clang -Wall -Wextra -Werror "${peripheral_includes[@]}" -DMIDI_ENABLE -DDMK_MIDI_MATRIX_NOTE_HOLDS \
    "${SCRIPT_DIR}/tests/test_output_reports.c" "${SCRIPT_DIR}/dmk_core/features/gamepad.c" \
    "${SCRIPT_DIR}/dmk_core/features/midi.c" -o "$peripheral_tests/output_reports_matrix_midi"
"$peripheral_tests/output_reports_matrix_midi"
"$peripheral_tests/output_reports"
for velocity_flag in "" -DANALOG_MIDI_FULL_VELOCITY_PM_PER_MS=100u; do
    clang -Wall -Wextra -Werror "${peripheral_includes[@]}" -DMIDI_ENABLE ${velocity_flag:+"$velocity_flag"} \
        -I "${SCRIPT_DIR}/modules/analog/analog_midi" "${SCRIPT_DIR}/tests/test_analog_midi_runtime.c" \
        "${SCRIPT_DIR}/modules/analog/analog_midi/analog_midi_runtime.c" -o "$peripheral_tests/analog_midi"
    "$peripheral_tests/analog_midi"
done
clang -Wall -Wextra -Werror "${peripheral_includes[@]}" -DconfigUSE_MUTEXES=1 -DPIEZO_PITCH_BEND \
    -I "${SCRIPT_DIR}/modules/common/piezo" "${SCRIPT_DIR}/tests/test_piezo_pitch_bend.c" \
    "${SCRIPT_DIR}/modules/common/piezo/piezo.c" -o "$peripheral_tests/piezo_pitch_bend"
"$peripheral_tests/piezo_pitch_bend"
clang -Wall -Wextra -Werror "${peripheral_includes[@]}" \
    -I "${SCRIPT_DIR}/modules/common/layer_leds" "${SCRIPT_DIR}/tests/test_layer_leds.c" \
    -o "$peripheral_tests/layer_leds"
"$peripheral_tests/layer_leds"
clang -Wall -Wextra -Werror -Wno-sign-compare "${peripheral_includes[@]}" \
    '-DENCODER_PINS_A={0}' '-DENCODER_PINS_B={1}' -DconfigTICK_RATE_HZ=1000 \
    "${SCRIPT_DIR}/tests/test_encoder.c" "${SCRIPT_DIR}/dmk_core/drivers/encoder.c" -o "$peripheral_tests/encoder"
"$peripheral_tests/encoder"
clang -Wall -Wextra -Werror -I "${SCRIPT_DIR}/tests/bus_mocks" "${peripheral_includes[@]}" \
    -I "${SCRIPT_DIR}/platforms/raspberrypi" -DMCU_rp2040 "${SCRIPT_DIR}/tests/test_bus_hal.c" \
    "${SCRIPT_DIR}/dmk_core/drivers/i2c.c" "${SCRIPT_DIR}/dmk_core/drivers/spi.c" \
    "${SCRIPT_DIR}/platforms/raspberrypi/i2c_backend.c" "${SCRIPT_DIR}/platforms/raspberrypi/spi_backend.c" \
    -o "$peripheral_tests/bus_hal"
"$peripheral_tests/bus_hal"
clang -Wall -Wextra -I "${SCRIPT_DIR}/tests/mocks" -I "${SCRIPT_DIR}/dmk_core/include" \
    -I "${SCRIPT_DIR}/dmk_core/config" -I "${SCRIPT_DIR}/dmk_core/drivers" -I "${SCRIPT_DIR}/dmk_core/features" \
    "${SCRIPT_DIR}/tests/test_features.c" "${SCRIPT_DIR}/dmk_core/features/oneshot.c" \
    "${SCRIPT_DIR}/dmk_core/features/macros.c" -o "${SCRIPT_DIR}/tests/test_features"
"${SCRIPT_DIR}/tests/test_features"
rm -f "${SCRIPT_DIR}/tests/test_features"

clang -Wall -Wextra -DVIAL -DMCU_stm32l072 -DconfigTICK_RATE_HZ=1000 \
    -I "${SCRIPT_DIR}/tests/mocks" -I "${SCRIPT_DIR}/dmk_core/include" \
    -I "${SCRIPT_DIR}/dmk_core/config" -I "${SCRIPT_DIR}/dmk_core/drivers" -I "${SCRIPT_DIR}/dmk_core/features" \
    "${SCRIPT_DIR}/tests/test_combos.c" "${SCRIPT_DIR}/dmk_core/features/combos.c" \
    -o "${SCRIPT_DIR}/tests/test_combos"
"${SCRIPT_DIR}/tests/test_combos"
rm -f "${SCRIPT_DIR}/tests/test_combos"

clang -Wall -Wextra -Wno-unused-variable -DVIAL -DTEST_WITH_GRAVE_ESCAPE -DDMK_GRAVE_ESCAPE=1 -DMCU_stm32l072 -DconfigTICK_RATE_HZ=1000 \
    -I "${SCRIPT_DIR}/keyboards/hhkb_pro" -I "${SCRIPT_DIR}/keyboards/hhkb_pro/modules/stm32" \
    -I "${SCRIPT_DIR}/keyboards/hhkb_pro/modules/ec" -I "${SCRIPT_DIR}/modules/analog/rapid_trigger" \
    -I "${SCRIPT_DIR}/tests/mocks" -I "${SCRIPT_DIR}/dmk_core/include" \
    -I "${SCRIPT_DIR}/dmk_core/config" -I "${SCRIPT_DIR}/dmk_core/features" \
    -I "${SCRIPT_DIR}/dmk_core/drivers" -I "${SCRIPT_DIR}/dmk_core/core" \
    "${SCRIPT_DIR}/tests/test_vial_keycodes.c" "${SCRIPT_DIR}/dmk_core/features/vial.c" \
    -I "${SCRIPT_DIR}/modules/common/grave_escape" \
    "${SCRIPT_DIR}/keyboards/hhkb_pro/modules/grave_escape/hhkb_grave_escape.c" \
    -o "${SCRIPT_DIR}/tests/test_vial_keycodes"
"${SCRIPT_DIR}/tests/test_vial_keycodes"
rm -f "${SCRIPT_DIR}/tests/test_vial_keycodes"

clang -Wall -Wextra -Wno-unused-variable -DVIAL -DMCU_stm32l072 -DconfigTICK_RATE_HZ=1000 \
    -I "${SCRIPT_DIR}/keyboards/hhkb_pro" -I "${SCRIPT_DIR}/keyboards/hhkb_pro/modules/stm32" \
    -I "${SCRIPT_DIR}/tests/mocks" -I "${SCRIPT_DIR}/dmk_core/include" \
    -I "${SCRIPT_DIR}/dmk_core/config" -I "${SCRIPT_DIR}/dmk_core/features" \
    -I "${SCRIPT_DIR}/dmk_core/drivers" -I "${SCRIPT_DIR}/dmk_core/core" \
    "${SCRIPT_DIR}/tests/test_vial_keycodes.c" "${SCRIPT_DIR}/dmk_core/features/vial.c" \
    -o "${SCRIPT_DIR}/tests/test_vial_keycodes"
"${SCRIPT_DIR}/tests/test_vial_keycodes"
rm -f "${SCRIPT_DIR}/tests/test_vial_keycodes"

for via_version in 9 11 12; do
    clang -Wall -Wextra -Wno-unused-variable -DVIAL -DVIAL_SETTINGS -DVIA_PROTOCOL_VERSION="$via_version" -DconfigTICK_RATE_HZ=1000 \
        -I "${SCRIPT_DIR}/tests/mocks" -I "${SCRIPT_DIR}/keyboards/kabarga" \
        -I "${SCRIPT_DIR}/dmk_core/include" -I "${SCRIPT_DIR}/dmk_core/config" \
        -I "${SCRIPT_DIR}/dmk_core/drivers" -I "${SCRIPT_DIR}/dmk_core/features" \
        "${SCRIPT_DIR}/tests/test_vial_settings.c" "${SCRIPT_DIR}/dmk_core/features/vial.c" \
        -o "${SCRIPT_DIR}/tests/test_vial_settings"
    "${SCRIPT_DIR}/tests/test_vial_settings"
done
rm -f "${SCRIPT_DIR}/tests/test_vial_settings"

if [[ -f "${SCRIPT_DIR}/modules/analog/rapid_trigger/rapid_trigger.c" ]]; then
    # HHKB Classic host-only algorithm and EEPROM guard tests
    HHKB_TEST_DIR="${SCRIPT_DIR}/tests/hhkb_classic"
    HHKB_MODULES_DIR="${SCRIPT_DIR}/keyboards/hhkb_pro/modules"
    clang -std=c11 -Wall -Wextra -Werror -O2 -I "${HHKB_MODULES_DIR}/ec" -I "${SCRIPT_DIR}/modules/analog/rapid_trigger" -I "${SCRIPT_DIR}/dmk_core/include" \
        "${SCRIPT_DIR}/modules/analog/rapid_trigger/rapid_trigger.c" "${HHKB_TEST_DIR}/test_rapid_trigger.c" \
        -o "${HHKB_TEST_DIR}/test_rapid_trigger"
    "${HHKB_TEST_DIR}/test_rapid_trigger"
    rm -f "${HHKB_TEST_DIR}/test_rapid_trigger"
    clang -std=c11 -Wall -Wextra -Werror -O2 -I "${HHKB_MODULES_DIR}/ec" -I "${SCRIPT_DIR}/modules/analog/rapid_trigger" -I "${SCRIPT_DIR}/dmk_core/include" \
        "${SCRIPT_DIR}/modules/analog/rapid_trigger/rapid_trigger.c" "${HHKB_TEST_DIR}/rapid_trigger_reference.c" \
        "${HHKB_TEST_DIR}/test_scan_processing.c" -o /tmp/dmk-scan-processing-test
    /tmp/dmk-scan-processing-test
    clang -std=c11 -Wall -Wextra -Werror -O2 -I "${SCRIPT_DIR}/tests/split_mocks" \
        -I "${SCRIPT_DIR}/dmk_core/include" "${SCRIPT_DIR}/dmk_core/features/ec_curve.c" \
        "${HHKB_TEST_DIR}/test_ec_curve.c" -o "${HHKB_TEST_DIR}/test_ec_curve"
    "${HHKB_TEST_DIR}/test_ec_curve"
    rm -f "${HHKB_TEST_DIR}/test_ec_curve"
    clang -std=c11 -Wall -Wextra -Werror -I "${HHKB_MODULES_DIR}/via_settings" \
        "${HHKB_TEST_DIR}/test_settings_storage_guard.c" -o "${HHKB_TEST_DIR}/test_settings_storage_guard"
    "${HHKB_TEST_DIR}/test_settings_storage_guard"
    rm -f "${HHKB_TEST_DIR}/test_settings_storage_guard"
    clang -std=c11 -Wall -Wextra -Werror -I "${SCRIPT_DIR}/modules/analog/calibration" \
        "${HHKB_TEST_DIR}/test_cal_request.c" -o "${HHKB_TEST_DIR}/test_cal_request"
    "${HHKB_TEST_DIR}/test_cal_request"
    rm -f "${HHKB_TEST_DIR}/test_cal_request"
    clang -std=c11 -Wall -Wextra -Werror -O2 -DSOF_LOCK_HOST_TEST -I "${HHKB_MODULES_DIR}/ec" \
        "${HHKB_TEST_DIR}/test_sof_lock.c" -o "${HHKB_TEST_DIR}/test_sof_lock"
    "${HHKB_TEST_DIR}/test_sof_lock"
    rm -f "${HHKB_TEST_DIR}/test_sof_lock"
    for hhkb_test in test_keymap_storage test_indicators_system; do
        clang -std=c11 -Wall -Wextra -Werror -I "${HHKB_TEST_DIR}/mocks" \
            "${HHKB_TEST_DIR}/${hhkb_test}.c" -o "${HHKB_TEST_DIR}/${hhkb_test}"
        "${HHKB_TEST_DIR}/${hhkb_test}"
        rm -f "${HHKB_TEST_DIR}/${hhkb_test}"
    done

else
    echo "HHKB Classic sources absent; skipping HHKB firmware tests."
fi

if [[ -f "${SCRIPT_DIR}/modules/analog/calibration/cal_request.h" ]]; then
    # le_capybara cross-task calibration request slot
    CAPYBARA_TEST_DIR="${SCRIPT_DIR}/tests/le_capybara"
    clang -std=c11 -Wall -Wextra -Werror -I "${SCRIPT_DIR}/modules/analog/calibration" \
        "${CAPYBARA_TEST_DIR}/test_cal_request.c" -o "${CAPYBARA_TEST_DIR}/test_cal_request"
    "${CAPYBARA_TEST_DIR}/test_cal_request"
    rm -f "${CAPYBARA_TEST_DIR}/test_cal_request"
fi

# 2. Python Tool Tests
echo -e "${BOLD}[2/3] Running Python Tool Unit Tests...${NC}"
uv run python3 -m unittest discover -s "${SCRIPT_DIR}/tests" -p "test_*.py"

# 3. JavaScript Editor / Web Wizard Tests
echo -e "\n${BOLD}[3/3] Running Web Wizard & Editor Tests (Node.js)...${NC}"
node --test "${SCRIPT_DIR}/tests/test_editor.js" "${SCRIPT_DIR}/tests/test_dia.js"

# 4. Optional: Multi-Platform Build Matrix
if [[ "$RUN_MATRIX" == true ]]; then
    echo -e "\n${BOLD}[Optional] Running Multi-Platform CI Build Matrix...${NC}"
    "${SCRIPT_DIR}/tests/test_build_matrix.sh"
fi

echo -e "\n${GREEN}${BOLD}🎉 All test suites completed successfully!${NC}\n"
