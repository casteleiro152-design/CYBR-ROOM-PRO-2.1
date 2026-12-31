# CYBER ROOM PRO v2.1 (VST3 + Measure ASIO)

Suite completa de calibracion acustica de sala y audifonos para Windows 64-bit y REAPER.

## Correcciones incluidas en v2.1
- **SDK ASIO limpio para MSVC 2022:** Se corrigieron los errores de compilacion `C2061`, `C4430`, `C2146`, `C2086`, `C2664` y `C2665` en los encabezados ASIO (`ThirdParty/asiosdk/`).
- **Sin SpinLock:** Reemplazado por `juce::CriticalSection` para compilacion y ejecucion estable.
- **Carga segura de perfiles en REAPER:** El plugin VST3 usa `FileChooser::launchAsync`, evitando cierres inesperados de REAPER y aceptando tanto `.cybercal` como `.cybercal.txt`.
- **Cyber Room Pro Measure:** Incluye soporte **ASIO / WASAPI / DirectSound**, rastreador visual con icono de microfono y espera de **5 segundos** antes de iniciar el barrido.

## Como compilar en GitHub Actions
1. Extrae este ZIP completo.
2. Crea un nuevo repositorio en GitHub (por ejemplo `cyber-room-pro-v2.1`).
3. Sube todos los archivos y carpetas (asegurate de incluir la carpeta oculta `.github`, o si GitHub te pide crear un nuevo archivo workflow, copia el YAML exacto).
4. Ve a la pestana **Actions**, verifica que termine en verde y descarga el artifact `CyberRoomPro-v2.1-Windows-x64`.
5. Copia `Cyber Room Pro.vst3` a `C:\Program Files\Common Files\VST3\` y re-escanea plugins en REAPER.
