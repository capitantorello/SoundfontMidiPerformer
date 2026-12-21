# SoundfontMidiPerformer

English version: [README_EN.md](README_EN.md).

Expander GM multitimbrico a 16 tracce per Windows 7 SP1 e successivi, pensato per l'uso dal vivo: 16 scene per registrazione, spartiti integrati/staccabili, playlist, controllo MIDI e tastiera, import/export in un unico file `.scenepack`.

A pet project by Concetto Andrea Mezzatesta , camezzatesta@gmail.com

## Download

- **Versione 64 bit** – [SoundfontMidiPerformer.exe](https://github.com/capitantorello/SoundfontMidiPerformer/releases/latest/download/SoundfontMidiPerformer.exe) (circa 362 MB)
- **Versione 32 bit** – [SoundfontMidiPerformer_x86.exe](https://github.com/capitantorello/SoundfontMidiPerformer/releases/latest/download/SoundfontMidiPerformer_x86.exe) (circa 351 MB)

Sono file unici auto-estrattenti: non serve installare Qt né dipendenze. I bundle sono pubblicati come asset delle **GitHub Releases** (non versionati nel repository).

## Distribuzione

`dist/SoundfontMidiPerformer.exe` (64 bit, copia di `build/Release/SoundfontMidiPerformer.exe`) e `dist/SoundfontMidiPerformer_x86.exe` (32 bit, copia di `build/win32/Release/SoundfontMidiPerformer.exe`) sono **file unici**: contengono l'applicazione, tutte le DLL (Qt, FluidSynth, RtAudio, RtMidi, zlib) e cinque SoundFont GM di dimensioni diverse. Non serve installare Qt né le dipendenze. All'avvio estraggono i file rispettivamente in `%LOCALAPPDATA%\SoundfontMidiPerformer\App_x64` e `App_x86` solo se il contenuto è cambiato, così possono coesistere sulla stessa macchina; dati e impostazioni utente restano condivisi in `%APPDATA%\SoundfontMidiPerformer\library.json`. Ogni bundle pesa circa 350–362 MB: sono inclusi banchi per RAM bassa, media, alta, molto alta e molto elevata.

I cinque SoundFont in `assets/soundfonts/` sono tracciati con **Git LFS**, necessario perché superano il limite GitHub di 100 MB per file. Dopo `git clone`, installare Git LFS ed eseguire `git lfs pull`: senza LFS si ottengono solo file puntatore di circa 130 byte. I bundle in `dist/` sono ignorati da Git e pubblicati come asset delle GitHub Releases.

Per lo scenario del tastierista dal vivo con master keyboard, PC anche economico e budget limitato, vedi [`docs/LIVE_GUIDE.md`](docs/LIVE_GUIDE.md).

## Funzionalità

- Motore FluidSynth (GM standard) con RtAudio per l'uscita e RtMidi per l'ingresso MIDI.
- Polifonia massima selezionabile in **Impostazioni → Audio** (16–256 voci, predefinito 128): il cambiamento è immediato, senza riavviare l'audio, e viene salvato in `library.json`.
- 16 tracce con canale di ricezione (OMNI o 1–16), programma GM (nome visibile nella colonna PRG), bank, volume, pan, send riverbero/chorus e split point sinistro/destro inclusivi (colonne **DA**/**A** nella griglia).
- Trasposizione a semitoni globale (**Impostazioni → Trasposizione globale**) e per singola traccia (colonna **TRS**): si sommano, intervallo −24..+24 ciascuna. Lo split e i binding NOTE restano sulla nota grezza in ingresso; i `Note Off` rilasciano sempre la nota effettivamente suonata.
- Per ogni traccia si può abilitare separatamente la ricezione di **sustain (CC 64)**, **modulazione (CC 1)** e **pitch bend**: le opzioni sono le colonne **SUS**, **MOD** e **PB** della griglia **Tracce** e sono attive di default. Disabilitandone una, il canale GM viene riportato a riposo (sustain/modulazione a 0, bend centrato).
- Colonna **HOLD** per traccia: come l'hold della parte lower delle tastiere arranger, le note/acordi restano sonori dopo il rilascio e vengono sostituiti dall'accordo successivo. Le azioni `Hold traccia 1..16` sono bindabili a CC/tasti; il flag è salvato nella scena e nel `.scenepack`.
- 16 scene per ogni registrazione con effetti globali per scena. Le vecchie configurazioni a 10 scene vengono ampliate automaticamente: le scene 11–16 partono dai valori predefiniti. I file con 32 scene conservano le prime 16; i binding delle scene 17–32 vengono rimossi.
- **Brano → Crea brano da midi file**: da un file MIDI SMF o Karaoke (`.mid`, `.midi`, `.smf`, `.kar`) e da un numero massimo di scene (1–16) crea una nuova registrazione con un unico spartito TXT generato contenente solo testi e accordi della canzone (accordi allineati sulla riga sopra le parole del testo, nessuna intestazione o riga vuota; accordi calcolati dagli eventi se mancanti; le parole karaoke, presenti anche nei `.mid`, vengono unite in frasi leggibili) e scene costruite dalla struttura del brano: marker espliciti se presenti, altrimenti euristiche su cambi di accordo, densità, silenzi e program change. Le sezioni eccedenti vengono fuse in ordine fino al limite richiesto; il MIDI non viene riprodotto in sequenza, l'app resta un expander.
- Spartito PDF, TXT o immagine associato al brano, con cambio pagina MIDI/tasto, zoom e finestra staccabile/schermo intero. La pagina è memorizzata per brano: cambiare scena non la modifica.
- Playlist configurabili con navigazione, ciclicità, doppio clic per scegliere un brano e riordino dei brani con i pulsanti **▲**/**▼** della sidebar.
- Binding configurabili per CC, note, program change e tasti della tastiera del computer: con `Tipo = KEY` scegli il tasto da un elenco leggibile (con Ctrl/Alt/Shift) oppure lo apprendi premendolo; MIDI learn e rilevamento conflitti inclusi.
- Salvataggio automatico in `%APPDATA%\SoundfontMidiPerformer\library.json`.
- Export/import transazionale di brani, playlist, spartiti e (opzionalmente) SoundFont in `.scenepack` con checksum SHA-256 e anteprima obbligatoria.

## Requisiti di build

- Windows 7 SP1 o successivo (per eseguire); build verificata con Visual Studio 2019 BuildTools (v142).
- CMake 3.16+ e PowerShell 5+ (per creare il payload del bundle).
- Qt 5.15.2 LTS `msvc2019_64` per x64 o `msvc2019` per Win32, entrambi con `qtwebengine` (fornisce anche i DLL QtPdf; gli header QtPdf sono inclusi in `third_party/QtPdf`).
- vcpkg con i triplet `x64-windows-v142` e `x86-windows-v142` inclusi in `cmake/triplets`.

```powershell
py -m aqt install-qt windows desktop 5.15.2 win64_msvc2019_64 -m qtwebengine --outputdir C:\Qt
git clone --depth 1 https://github.com/microsoft/vcpkg.git C:\tools\vcpkg
C:\tools\vcpkg\bootstrap-vcpkg.bat -disableMetrics
C:\tools\vcpkg\vcpkg.exe install "fluidsynth[sndfile]:x64-windows-v142" rtaudio:x64-windows-v142 rtmidi:x64-windows-v142 zlib:x64-windows-v142 --overlay-triplets=D:\progetti_vscode\sintetizzatore\cmake\triplets --triplet x64-windows-v142 --recurse
```

La feature `sndfile` di FluidSynth è necessaria per leggere il SoundFont compresso `.sf3` incluso nel bundle. RtAudio è compilato con le sole funzionalità essenziali e il test `audio_apis` verifica che WASAPI sia disponibile.

## Configurazione e build

```powershell
& 'C:\Program Files\CMake\bin\cmake.exe' -S . -B build -G 'Visual Studio 16 2019' -A x64 `
  "-DCMAKE_TOOLCHAIN_FILE=C:\tools\vcpkg\scripts\buildsystems\vcpkg.cmake" `
  "-DVCPKG_TARGET_TRIPLET=x64-windows-v142" `
  "-DCMAKE_PREFIX_PATH=C:\Qt\5.15.2\msvc2019_64"
& 'C:\Program Files\CMake\bin\cmake.exe' --build build --config Release
```

Per la versione 32 bit:

```powershell
py -m aqt install-qt windows desktop 5.15.2 win32_msvc2019 -m qtwebengine --outputdir C:\Qt
C:\tools\vcpkg\vcpkg.exe install "fluidsynth[sndfile]:x86-windows-v142" rtaudio:x86-windows-v142 rtmidi:x86-windows-v142 zlib:x86-windows-v142 --overlay-triplets=D:\progetti_vscode\sintetizzatore\cmake\triplets --triplet x86-windows-v142 --recurse
& 'C:\Program Files\CMake\bin\cmake.exe' -S . -B build/win32 -G 'Visual Studio 16 2019' -A Win32 `
  "-DCMAKE_TOOLCHAIN_FILE=C:\tools\vcpkg\scripts\buildsystems\vcpkg.cmake" `
  "-DVCPKG_TARGET_TRIPLET=x86-windows-v142" `
  "-DCMAKE_PREFIX_PATH=C:\Qt\5.15.2\msvc2019"
& 'C:\Program Files\CMake\bin\cmake.exe' --build build/win32 --config Release
```

I test del core:

```powershell
& 'C:\Program Files\CMake\bin\cmake.exe' --build build --config Release --target test_core
.\build\tests\Release\test_core.exe
```

## Controlli predefiniti

| Azione | MIDI | Tastiera |
| --- | --- | --- |
| Scene 1–16, selezione diretta | CC 20–31 / 33–36 | F1–F12, Ctrl+F1–F4 |
| Scena avanti/indietro | CC 81 / CC 80 | — |
| Registrazione avanti/indietro | CC 82 / CC 83 | Ctrl+PgDn / Ctrl+PgUp |
| Pagina avanti/indietro | CC 84 / CC 85 | PgDn / PgUp |
| Playlist avanti/indietro | CC 86 / CC 87 | Ctrl+Alt+PgDn / Ctrl+Alt+PgUp |
| Panic (all notes off) | CC 120 | Esc |

Le mappe sono modificabili nella scheda **Controlli**. I CC per la selezione diretta evitano deliberatamente i controlli GM riservati, in particolare CC 32 (bank LSB) e CC 64 (pedale sustain), che restano quindi liberamente utilizzabili dal synth.

## Note

- SoundFont inclusi, selezionabili in **Impostazioni → SoundFont** in base alla RAM disponibile (viene caricato solo quello attivo):
  - **TimGM6mb** SF2, 5,7 MB — GPL-2.0, `assets/TimGM6mb_COPYRIGHT.txt` e `assets/GPL-2.0.txt`;
  - **FluidR3 SF3**, 20 MB — MIT, `assets/FluidR3-LICENSE.txt` (predefinito);
  - **MuseScore General SF3**, 40 MB — MIT, `assets/MuseScore_General_LICENSE.md`;
  - **FluidR3 GM SF2**, 148 MB — MIT, `assets/FluidR3-LICENSE.txt`;
  - **MuseScore General HQ SF3**, 82 MB su disco (circa 470 MB di RAM una volta caricato) — MIT, `assets/MuseScore_General_LICENSE.md`, per i computer più potenti.
- È possibile aggiungere altri SoundFont (`.sf2`/`.sf3`) sempre dalla scheda **Impostazioni**. Il SoundFont è globale: non viene assegnato alle singole tracce, così il cambio non altera i banchi GM delle scene.
- La frequenza di campionamento scelta in **Impostazioni** viene applicata al motore sonoro; se necessario i SoundFont vengono ricaricati automaticamente.
- **Note On/Off**: `Note On` con velocity 0 e running status sono gestiti come `Note Off`; il rilascio raggiunge solo le tracce che avevano avviato la nota, anche dopo cambi di split/canale/stato traccia, e i binding con "consume" non possono lasciare note appese. Panic, cambio scena e cambio dispositivo audio spengono le voci residue. Il MIDI learn usa una coda separata, quindi funziona anche ad audio attivo.
- **Audio WASAPI**: in **Impostazioni → Audio** si sceglie il dispositivo di output, il sample rate (44,1 / 48 kHz) e il buffer (64–512 frame). Il backend è sempre WASAPI, non serve alcun driver esterno e la configurazione diventa attiva dopo **Applica audio**. Se non ci sono dispositivi l'app resta utilizzabile e permette di rileggere l'elenco.
- La latenza dipende da dispositivo e buffer: 48 kHz con 128 frame è il punto di partenza consigliato.
- La polifonia massima (16–256 voci, predefinito 128) si cambia in **Impostazioni → Audio** e viene applicata subito, senza riavviare il stream: ridurla a 64 o 32 alleggerisce la CPU sui PC meno potenti.
- Il traspose globale e quello di traccia (−24..+24 semitoni) si sommano e vengono applicati alle nuove note; le note già iniziate mantengono l'altezza precedente fino al rilascio. Il traspose globale è una preferenza dell'app e non viene incluso nel `.scenepack`; quello per traccia fa parte dello snapshot della scena.
- I filtri sustain/modulazione/pitch bend per traccia agiscono solo sul synth: i binding globali e il MIDI learn continuano a vedere tutti i messaggi in ingresso. I flag sono salvati nello snapshot della scena e viaggiano nel `.scenepack`.
- Per Windows 7 è necessario il redistributable VC++ 2015–2019 x64 (UCRT inclusa).
- QtPdf in Qt 5.15 è una technology preview: il rendering di PDF complessi può presentare limitazioni.

## Licenza

Copyright (C) 2026 SoundfontMidiPerformer contributors.

Il codice di SoundfontMidiPerformer è distribuito sotto **GNU GPLv3** (`LICENSE`; nel bundle come `licenses/SoundfontMidiPerformer-GPLv3.txt`). Il bundle include il sorgente corrispondente in `source/SoundfontMidiPerformer-src.zip` e l'avviso `licenses/SOURCES-NOTICE.txt`.

Dipendenze (usate senza modifiche): Qt 5.15.2 LGPLv3, FluidSynth e libsndfile LGPL-2.1-or-later, RtAudio 6.0.1 MIT, RtMidi MIT, zlib. I SoundFont inclusi mantengono le proprie licenze, documentate nelle sezioni soprastanti e nei file in `assets/`; TimGM6mb è GPL-2.0, gli altri sono MIT.

L'unico backend audio è WASAPI e non richiede driver aggiuntivi.

## Rigenerazione dell'icona

`resources/soundfontmidiperformer.ico` (tastierina multi-risoluzione) è generata da `tools/MakeIcon.ps1`:

```powershell
powershell -ExecutionPolicy Bypass -File tools\MakeIcon.ps1
```
