#!/bin/bash

set -euo pipefail

echo "========================================"
echo "TRNG Build Script (MinGW)"
echo "========================================"

OUTPUT_EXE="build/TRNG.exe"
SAMPLE_EXPORT_FLAGS=()
SAMPLE_EXPORT_SOURCES=()

for argument in "$@"; do
    case "$argument" in
        --sample-export)
            OUTPUT_EXE="build/TRNG_samples.exe"
            SAMPLE_EXPORT_FLAGS=(-DTRNG_SAMPLE_EXPORT)
            SAMPLE_EXPORT_SOURCES=(src/entropy/sample_recorder.cpp src/gui/sample_export.cpp)
            echo "Test build with Sample Export (not for release)"
            ;;
        *)
            echo "ERROR: unknown option $argument (supported: --sample-export)"
            exit 1
            ;;
    esac
done

if ! command -v g++ &> /dev/null; then
    echo "ERROR: g++ not found"
    exit 1
fi

if [ ! -d "external/imgui" ]; then
    echo "ERROR: external/imgui is missing. Restore it with: git checkout -- external/imgui"
    exit 1
fi

mkdir -p build

echo "Compiling resources..."
windres src/resource.rc -O coff -o build/resource.res

echo "Compiling..."

BUILD_VERSION="${VERSION:-dev}"

if ! g++ -std=c++17 -O2 -s -mwindows \
    -fstack-protector-strong -D_FORTIFY_SOURCE=2 \
    -DAPP_VERSION="\"${BUILD_VERSION}\"" \
    -D_WIN32_WINNT=0x0A00 \
    -DIMGUI_USE_WCHAR32 \
    -DIMGUI_IMPL_WIN32_DISABLE_GAMEPAD \
    "${SAMPLE_EXPORT_FLAGS[@]}" \
    -I"src" -I"src/core" -I"src/gui" -I"src/logic" -I"src/platform" -I"src/entropy" \
    -I"src/entropy/clock_drift" -I"src/entropy/cpu_jitter" -I"src/entropy/microphone" -I"src/crypto" \
    -I"external/imgui" -I"external/imgui/backends" \
    -o "$OUTPUT_EXE" \
    src/main.cpp \
    src/gui/gui.cpp \
    src/gui/widgets.cpp \
    src/gui/sources/source_widgets.cpp \
    src/gui/sources/input_tab.cpp \
    src/gui/sources/collection_pad.cpp \
    src/gui/output/output_types.cpp \
    src/gui/output/output_config.cpp \
    src/gui/output/number_options.cpp \
    src/gui/output/text_options.cpp \
    src/gui/output/raw_data_options.cpp \
    src/gui/output/uuid_options.cpp \
    src/gui/output/key_options.cpp \
    src/gui/output/game_options.cpp \
    src/gui/output/identifier_options.cpp \
    src/gui/output/date_color_options.cpp \
    src/gui/output/one_time_pad_options.cpp \
    src/gui/output/list_options.cpp \
    src/gui/output/generation_task.cpp \
    src/gui/output/output_result.cpp \
    src/gui/output/one_time_pad_result.cpp \
    src/gui/output/qr_code_view.cpp \
    src/logic/logic.cpp \
    src/logic/csprng.cpp \
    src/logic/output_generator.cpp \
    src/logic/output_export.cpp \
    src/logic/list_input.cpp \
    src/logic/word_lists.cpp \
    src/logic/formats/number_formats.cpp \
    src/logic/formats/text_formats.cpp \
    src/logic/formats/character_minimums.cpp \
    src/logic/formats/raw_data_format.cpp \
    src/logic/formats/uuid_formats.cpp \
    src/logic/formats/key_formats.cpp \
    src/logic/formats/dice_formats.cpp \
    src/logic/formats/identifier_formats.cpp \
    src/logic/formats/card_formats.cpp \
    src/logic/formats/one_time_pad_format.cpp \
    src/logic/formats/list_formats.cpp \
    src/logic/formats/qr_code.cpp \
    src/logic/formats/date_color_formats.cpp \
    src/platform/dx11.cpp \
    src/platform/unicode_path.cpp \
    src/platform/secure_clipboard.cpp \
    src/platform/virtual_machine.cpp \
    src/platform/os_random.cpp \
    src/platform/screen_capture.cpp \
    src/entropy/clock_drift/clock_drift.cpp \
    src/entropy/cpu_jitter/cpu_jitter.cpp \
    src/entropy/raw_input_thread.cpp \
    src/entropy/keystroke/keystroke.cpp \
    src/entropy/mouse/mouse.cpp \
    src/entropy/microphone/microphone.cpp \
    src/entropy/pool.cpp \
    src/entropy/source_credit.cpp \
    src/crypto/sha512.cpp \
    src/crypto/hmac_drbg.cpp \
    src/crypto/toeplitz.cpp \
    src/crypto/self_test.cpp \
    "${SAMPLE_EXPORT_SOURCES[@]}" \
    external/imgui/imgui.cpp \
    external/imgui/imgui_draw.cpp \
    external/imgui/imgui_tables.cpp \
    external/imgui/imgui_widgets.cpp \
    external/imgui/backends/imgui_impl_win32.cpp \
    external/imgui/backends/imgui_impl_dx11.cpp \
    build/resource.res \
    -static \
    -Wl,--dynamicbase,--nxcompat,--high-entropy-va \
    -ldxgi -lshcore -luser32 -lgdi32 -limm32 -lcomdlg32 -lole32 -loleaut32 -luuid -lmmdevapi -lksuser; then
    echo "========================================"
    echo "Build FAILED!"
    echo "========================================"
    exit 1
fi

echo "========================================"
echo "Build successful!"
echo "Executable: $OUTPUT_EXE"
echo "========================================"
