@echo off
setlocal
echo ========================================================
echo Building EPIC Synth Standalone WebAssembly Engine
echo ========================================================

call "C:\SYNTH_CODE\BP_Synth_Emulator\emsdk\emsdk_env.bat"

cd /d "C:\SYNTH_CODE\EPIC2\emulator\dsp"

emcc wasm_bridge.c audio_engine.c synth_params.c delay.c reverb.c chorus.c phaser.c ringmod.c gater.c arp.c seq.c ModWheel.c midi_sysex.c sinetable.c ^
    -DFM1_HOST_TEST ^
    -O3 ^
    -s WASM=1 ^
    -s ALLOW_MEMORY_GROWTH=1 ^
    -s EXPORTED_FUNCTIONS="['_wasm_synth_init','_wasm_render_audio','_wasm_midi_receive','_wasm_sysex_receive','_wasm_get_left_buffer','_wasm_get_right_buffer','_wasm_get_sysex_input_buffer','_wasm_get_eeprom_pointer','_wasm_clear_audio_buffer','_wasm_get_seq_step','_wasm_get_gater_step']" ^
    -s EXPORTED_RUNTIME_METHODS="['cwrap','getValue','setValue','HEAPF32','HEAPU8']" ^
    -o epic_synth.js

if errorlevel 1 (
    echo [ERROR] Emscripten compilation failed!
    exit /b 1
)

echo Deploying artifacts to emulator\web and web_editor...
copy /Y epic_synth.js "..\web\epic_synth.js"
copy /Y epic_synth.wasm "..\web\epic_synth.wasm"
copy /Y epic_synth.js "..\..\web_editor\epic_synth.js"
copy /Y epic_synth.wasm "..\..\web_editor\epic_synth.wasm"

echo ========================================================
echo EPIC Synth WASM Build Completed Successfully!
echo ========================================================
