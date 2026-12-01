# SoundfontMidiPerformer per il tastierista dal vivo

Questa guida descrive come usare SoundfontMidiPerformer in uno scenario reale: una **master keyboard**, un **PC Windows** anche non recente e un budget limitato. L'obiettivo è suonare dal vivo senza acquistare un expander hardware, senza licenze costose e senza installazioni complesse.

## Il punto di partenza

Hai una master keyboard, quindi già controlli il mondo MIDI: note, program change, controller e pulsanti. Ti serve un "expander" che trasformi quei messaggi in suoni GM, cambi timbro e scena al volo, mostri lo spartito e regga l'intero set senza portare altro hardware.

Un setup economico tipico è:

- PC Windows 7 SP1 o successivo, 64 bit, anche con 2–4 GB di RAM se usi i SoundFont più piccoli;
- master keyboard con uscita MIDI standard (DIN a 5 pin con un economico cavo USB‑MIDI, oppure USB‑MIDI nativa);
- uscita audio del PC, o una semplice interfaccia USB con driver WASAPI;
- SoundfontMidiPerformer: un solo `.exe` copiato su disco o chiavetta USB.

Non servono driver ASIO, non serve installare Qt, FluidSynth o altre librerie e non serve una licenza a pagamento.

## Perché SoundfontMidiPerformer risponde a queste esigenze

| Necessità del tastierista | Come la copre SoundfontMidiPerformer |
| --- | --- |
| Suonare senza expander hardware | Il PC diventa un expander GM a 16 tracce pilotato dalla master keyboard. |
| Budget ridotto | Software libero GPLv3, bundled con cinque SoundFont; nessun costo di licenza e nessun acquisto di modulo sonoro. |
| PC poco potente | SoundFont da 5,7 MB (TimGM6mb) o 20 MB (FluidR3 SF3) per partire; viene caricato solo quello attivo. |
| Cambi di timbro rapidi | 16 scene per registrazione richiamabili con F1–F12 / Ctrl+F1–F4 o CC MIDI. |
| Split e layer | Ogni traccia ha split sinistro/destro inclusivi e canale MIDI dedicato o OMNI. |
| Trasposizione | Globale in **Impostazioni** e per traccia (colonna `TRS`), in semitoni −24..+24, sommati tra loro. |
| Controllo dal vivo | Binding per CC, note, program change e tasti fisici, con MIDI learn. |
| Spartiti e scaletta | PDF, TXT o immagini associati al brano e playlist navigabili MIDI/tasto. |
| Brano da un MIDI | **Brano → Crea brano da midi file** accetta anche `.kar` e importa i testi karaoke presenti nei `.mid`, generando spartito TXT e scene senza sequenziare il file. |
| Trasportabilità | Un eseguibile unico e file `.scenepack` ZIP con SHA‑256: copi e suoni su un altro PC. |
| Affidabilità | Panic, note off robusti e cambio dispositivo senza note appese. |

## Primo avvio: dal PC al suono in pochi minuti

1. **Copia `SoundfontMidiPerformer.exe`** dove vuoi. Non c'è InstallShield: all'avvio estrae i file in `%LOCALAPPDATA%\SoundfontMidiPerformer\App` solo se sono cambiati.
2. **Collega la master keyboard** al PC. Se serve, installa il driver del cavo USB‑MIDI: è l'unico componente hardware eventualmente necessario.
3. Apri **Impostazioni → MIDI In** e scegli la porta della tastiera. Il contatore di attività e il LED confermano che i messaggi arrivano.
4. Apri **Impostazioni → Audio**: scegli il dispositivo di output, `48000` Hz e buffer `128` frame come punto di partenza. Il backend è sempre WASAPI.
5. In **SoundFont** seleziona un banco adatto al PC:
   - **TimGM6mb** (5,7 MB): ideale per PC con poca RAM;
   - **FluidR3 SF3** (20 MB): predefinito, buon compromesso;
   - i banci da 40, 82 e 148 MB solo se il PC ha memoria sufficiente.
6. Suona una nota: sulla traccia 1 senti il pianoforte GM; sul canale 10 senti la batteria.

Se senti scatti o click, aumenta il buffer a `256` o `512`. Se il PC è veloce e la scheda audio ha un buon driver WASAPI, prova `64` per ridurre la latenza. La latenza reale dipende sempre da PC e dispositivo: verificala con le orecchie, non solo con i numeri.

## Un set dal vivo tipico

Immagina una registrazione chiamata *Set principale*, con 16 tracce già assegnate:

| Traccia | Canale | Split | Uso |
| --- | --- | --- | --- |
| 1 | 1 | 0–59 | Basso, programma GM 38 |
| 2 | 2 | 60–127 | Pianoforte, programma GM 1 |
| 3 | 3 | 60–127 | Fiati o pad in layer con il pianoforte |
| 4 | 10 | 0–127 | Batteria GM |
| 5–16 | 4–9, 11–16 | 0–127 | Timbri extra, effetti o riserve |

Poiché gli estremi dello split sono **inclusivi**, la nota 59 va ancora al basso e la 60 alla mano destra. Impostando due tracce entrambe a `0–127` nelle colonne `DA`/`A` ottieni un layer: suonando una nota senti entrambi i timbri.

Per suonare in un'altra tonalità senza spostare le mani sullo spartito, imposta il **traspose globale** in Impostazioni → Trasposizione globale (per esempio `+2`) e, se una traccia deve restare all'altezza originale, metti il suo `TRS` a `-2`. I due valori si sommano: con `+2` globale e `-2` sulla traccia 1 la nota suonata 60 torna a 60. Lo split continua a filtrare la nota **suonata**, quindi la zona bassa/destra della tastiera non cambia; i binding NOTE e il MIDI learn ricevono anch'essi la nota grezza. Le note già tenute non vengono risintetizzate: cambia traspose tra una frase e l'altra, o premi Esc per un panic.

Se una traccia non deve reagire a un controllo — per esempio il pedale sustain sulle percussioni o il pitch bend su un pad — nella griglia **Tracce**, deseleziona `SUS`, `PB` o `MOD`. Le tre opzioni sono attive di default, sono indipendenti e vengono memorizzate nella scena. Disabilitando un controllo mentre era già attivo, il canale GM torna subito a riposo: non restano note sostenute né bend/modulazione "incollati". I binding globali (cambio scena, pagina, ecc.) continuano a funzionare anche se la traccia non riceve il controllo.

La colonna `HOLD` riproduce, traccia per traccia, l'hold della parte **lower** di una tastiera arranger: suoni un accordo con la mano sinistra, lo rilasci e continua a suonare; appena suoni l'accordo successivo il vecchio si spegne e subentra il nuovo. È utile per bassi/comp di una traccia dedicate "a sinistra". Le note trattenute vengono rilasciate anche se disattivi `HOLD`, cambi scena o premi Esc. Nella scheda **Controlli** puoi associare le azioni `Hold traccia 1..16` a un CC o a un tasto per comandarlo a pedale senza andare nel pannello.

Le **16 scene** della registrazione possono rappresentare i brani del set: ogni scena memorizza programmi, volumi, pan, send di riverbero/chorus, split, traspose e filtri di ricezione di ciascuna traccia. Passi da un brano all'altro con F1–F12, Ctrl+F1–F4 o con i CC dedicati (20–31 e 33–36), senza perdere tempo a richiamare patch. Chi ha un `library.json` vecchio con 10 scene non perde nulla: le scene 11–16 vengono aggiunte con i valori predefiniti; un file con 32 scene conserva le prime 16.

Se hai già un file MIDI o Karaoke (`.mid`, `.midi`, `.smf`, `.kar`) del brano, puoi usare **Brano → Crea brano da midi file**: scegli il file e il numero massimo di scene (1–16). L'app legge testi, marker, accordi e program change, unisce le parole karaoke in frasi leggibili, prepara i timbri GM sui 16 canali e crea un unico spartito TXT con solo testi e accordi: la riga degli accordi è allineata sopra le parole del testo, senza intestazioni di sezione o righe vuote. È un punto di partenza rapido per il set: le scene restano modificabili come tutte le altre e il file non viene suonato in automatico.

## Controlli durante il concerto

| Azione | MIDI | Tastiera |
| --- | --- | --- |
| Scena 1–16, selezione diretta | CC 20–31 / 33–36 | F1–F12 / Ctrl+F1–F4 |
| Scena avanti / indietro | CC 81 / CC 80 | — |
| Registrazione successiva / precedente | CC 82 / CC 83 | Ctrl+PgDn / Ctrl+PgUp |
| Pagina spartito avanti / indietro | CC 84 / CC 85 | PgDn / PgUp |
| Playlist avanti / indietro | CC 86 / CC 87 | Ctrl+Alt+PgDn / Ctrl+PgUp |
| Panic, all notes off | CC 120 | Esc |
| Hold traccia 1–16 (toggle) | da assegnare | da assegnare |

Queste mappe sono predefinite, ma non obbligatorie: nella scheda **Controlli** puoi riscriverle o usare il **MIDI learn** per assegnare i pulsanti fisici della tua master keyboard. Puoi anche scegliere `Tipo = KEY` e selezionare direttamente un tasto della tastiera del computer (con modificatore Ctrl/Alt/Shift) senza digitare codici numerici, oppure premere `Impara` e lasciare che l'app lo rilevi. Il programma segnala anche i conflitti tra due regole sullo stesso trigger.

Se una nota rimane appesa dopo un cambio scena o un cambio dispositivo, premi **Esc** (invia CC 120): il panic azzera le voci attive. Il gestore delle note distingue anche i `Note On` con velocity 0 e il running status, quindi si comporta correttamente con tastiere economiche o controller semplici.

## Spartiti e scaletta

Puoi associare a ogni brano uno spartito PDF, TXT o immagine. Durante il set usi PgDn/PgUp o i CC 84/85 per girare pagina, anche con lo spartito in finestra separata o a schermo intero. La playlist funziona come scaletta: la navigazione è MIDI o da tastiera e la scelta di un brano carica automaticamente scena e pagina memorizzate per quel brano. Cambiando scena durante il brano, la pagina resta dove l'hai lasciata. Se devi cambiare l'ordine del set, seleziona il brano nella sidebar e usa `▲`/`▼`: il brano attivo resta lo stesso e la nuova scaletta viene salvata.

Prima del concerto esporta il lavoro con **File → Esporta** in un file `.scenepack`: è uno ZIP con `manifest.json`, `library.json`, `scores/` e, se vuoi, `soundfonts/`, con checksum SHA‑256. Porta il file su una chiavetta: su un altro PC basta importarlo con **File → Importa** e avere la stessa versione di SoundfontMidiPerformer.

## Consigli pratici per il vivo

- Usa il SoundFont più piccolo che sia accettabile all'orecchio: la RAM liberata fa più differenza della qualità campionaria su un PC datato.
- Lascia il predefinito `48000 Hz / 128 frame`; modifica solo se riscontri click o latenza percepita.
- Se il PC è datato e i suoni si interrompono sotto stress, prova a ridurre **Polifonia massima** da 128 a 64 o 32 voci: il carico della CPU cala e il cambio è immediato, senza riavviare l'audio. Su PC potenti puoi salire fino a 256.
- Tieni sempre a portata di mano il panic (Esc) e verifica che i CC della master keyboard non escano su canali occupati dai timbri.
- Salva una copia di `library.json` e del `.scenepack` prima del concerto: l'applicazione salva in automatico, ma una copia fuori dal PC è sempre utile.
- Ricorda che il canale 10 è riservato alla batteria GM: assegnarci un pianoforte crea suoni incoerenti.
- Se usi più master keyboard o un controller aggiuntivo, assegna ciascuna traccia a un canale diverso o lascia OMNI solo su una traccia alla volta.

## Limiti da conoscere

- L'unico backend audio è **WASAPI**: non richiede driver proprietari, ma su schede audio molto economiche la latenza può essere superiore a quella di un'interfaccia professionale.
- I SoundFont GM inclusi suonano "generici" per scelta: sono compatibili con qualsiasi sequencer o brano GM, non campioni di marchi specifici.
- QtPdf 5.15 è una technology preview: PDF molto complessi possono avere limitazioni di rendering; per il vivo sono sufficienti PDF semplici, TXT o immagini.
- Serve Windows a 64 bit e il redistributable VC++ 2015–2019 x64; la build è verificata con Visual Studio 2019.

## Licenza e costi

SoundfontMidiPerformer è **GPLv3**: puoi usarlo, copiarlo e distribuirlo liberamente, anche dal vivo e senza pagare nulla. Il bundle contiene il sorgente corrispondente e le licenze di tutte le dipendenze. Non sono richiesti accordi con produttori di driver audio e non è necessario acquistare Software o sample aggiuntivi per iniziare a suonare.
