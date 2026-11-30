# Specifica funzionale e tecnica — SoundfontMidiPerformer (Expander GM live)

**Stato:** bozza analisi, pronta per l'hand-off al programmatore  
**Destinazione:** Windows 7 SP1 e successivi, applicazione desktop nativa (x64 primario, x86 secondario)  
**Obiettivo del progetto:** sostituire un expander multitimbrico + lettore spartiti in un unico software per esibizioni dal vivo, con latenza percepibile minima e controllo totale da MIDI/tastiera fisica.

---

## 1. Goal

Realizzare un'applicazione Windows che:

1. riceva MIDI da una tastiera come un expander GM a 16 canali e produca audio con latenza da live;
2. organizzi il repertorio in **Registrazioni** (brani), ognuna con **16 scene** richiamabili, e in **playlist**;
3. mostri lo spartito associato al brano e ne consenta il cambio pagina via MIDI/tasto fisico;
4. permetta la configurazione per traccia di split, pan, reverbero e chorus, oltre alla scelta della scheda audio di output.

Il successo è misurabile con: latenza MIDI→audio entro la soglia definita in §5, assenza di note bloccate durante i cambi di scena, e possibilità di eseguire tutte le azioni di controllo senza usare il mouse.

---

## 2. Decisioni e assunzioni (confermate / autonome)

| # | Decisione | Origine |
|---|---|---|
| A1 | Motore **GM standard**: 128 programmi, banco 0, canale 10 = batteria. Nessun SysEx XG/GS. | Confermata dall'utente |
| A2 | Piattaforma **Windows desktop nativo**, non web, non cross-platform. Compatibilità richiesta: **Windows 7 SP1 e successivi**. | Confermata dall'utente |
| A3 | Il termine **"Performance"** usato dall'utente è trattato come sinonimo di **Registrazione/brano** (elemento di playlist). Se in futuro si intenderà un preset di voce Yamaha, sarà una nuova entità separata. | Assunzione documentata |
| A4 | **Split point**: ogni traccia ha due note-limite `splitLeft` e `splitRight` (0–127); la traccia riceve solo le note con `splitLeft ≤ nota ≤ splitRight` (estremi inclusi). `0..127` = campo intero. Più tracce possono ricevere la stessa nota (layer). | Assunzione documentata |
| A5 | UI in **italiano**, con etichette tecniche MIDI standard (CC, bank, program). | Assunzione documentata |
| A6 | Configurazione e dati utente salvati in `%APPDATA%/SoundfontMidiPerformer/`, in JSON con numero di versione. Nessun dato segreto. | Assunzione documentata |
| A7 | Risoluzione minima supportata **1024×600**; UI dettagliata in `docs/UI.md`. | Confermata dall'utente |
| A8 | Spartito **integrato di default e staccabile** in finestra separata con toggle; la pagina è condivisa tra le due modalità ed è associata al **brano**, non alla scena. Il cambio scena non la modifica. | Confermata dall'utente |
| A9 | **Traspose**: globale (preferenza app) e per traccia (snapshot di scena), espressi in semitoni −24..+24 e sommati. Lo split filtra la nota MIDI in ingresso; i binding NOTE e il Note Tracker usano la nota grezza, mentre il synth riceve la nota trasposta (clamp 0..127). Le note già iniziate non vengono risintetizzate, ma vengono rilasciate sulla nota originariamente suonata. | Assunzione documentata |
| A10 | **Filtri di controllo per traccia**: sustain = CC 64, modulazione = CC 1, pitch bend = messaggi `0xE0`. I tre flag sono true di default per retrocompatibilità; CC di reset (120/121/123) e gli altri controlli non vengono filtrati. Quando un flag passa da true a false, lo stato GM del canale viene riportato a riposo. | Assunzione documentata |
| A11 | **Creazione da MIDI**: la voce `Crea brano da midi file` produce una Registrazione con spartito TXT e snapshot di scena; **non** trasforma l'app in un sequencer e non riproduce il file in sequenza. | Confermata dall'utente |
| A12 | **Testi Karaoke**: `.kar` è uno SMF con testi (meta type 1 con separatori `/` e/o type 5), ma gli stessi testi possono comparire in qualsiasi `.mid`; vengono rilevati dal contenuto e le parole unite in frasi leggibili nello spartito generato. Un testo con un solo `/` e senza separatore finale (per esempio `C / G`) resta un accordo, non una lyric; l'ultima sillaba senza `/` viene comunque inclusa quando il brano è già riconosciuto come karaoke. Non viene aggiunto alcun sequencer. | Assunzione documentata |
| A13 | **Riduzione a 16 scene**: le configurazioni con 32 scene conservano le prime 16; i binding delle scene 17–32 vengono rimossi e le azioni corrispondenti non sono più disponibili. | Confermata dall'utente |
| A14 | **Hold per traccia**: come la funzione Hold della parte lower delle tastiere arranger. Con hold attivo le note suonate restano sonore dopo il rilascio; la prima nota successiva al rilascio rilascia il gruppo precedente e ne inizia uno nuovo; le note suonate senza rilascio si aggiungono allo stesso gruppo. Disattivando hold, cambiando scena/impostazioni che interessano le note o premendo Panic le note trattenute vengono rilasciate. Il flag è indipendente per ogni traccia e disattivato di default. | Confermata dall'utente |

---

## 3. Requisiti funzionali

Ogni requisito è scritto in forma verificabile. "Deve" = obbligatorio per la prima versione; "Dovrebbe" = desiderabile.

### F1 — Avvio, stato iniziale e configurazione guidata

- **F1.1** Al primo avvio l'app deve mostrare una procedura guidata con: (a) selezione dispositivo audio di output, (b) sample rate e buffer, (c) selezione dispositivo MIDI di input, (d) selezione/indicazione del SoundFont.
- **F1.2** Se non esiste alcun dispositivo audio o MIDI, l'app deve avviarsi comunque in modalità "nessun dispositivo", mostrare un banner di errore esplicito e consentire la riconfigurazione; non deve chiudersi né generare eccezioni non gestite.
- **F1.3** Le impostazioni devono essere persistite e ripristinate all'avvio successivo.
- **F1.4** La compilazione deve essere disponibile per **entrambe le architetture, x64 e x86 (Win32)**, con MSVC v142 e Qt 5.15.2 (`msvc2019_64` e `msvc2019`). La distribuzione deve includere due bundle auto-estrattenti distinti, che estraggono rispettivamente in `App_x64` e `App_x86` per poter coesistere sulla stessa macchina, condividendo solo i dati utente in `%APPDATA%/SoundfontMidiPerformer/`. README e SPEC devono riportare i comandi di build per entrambe le architetture.

**Accettazione:** disconnettendo tutte le periferiche e riavviando, l'app si apre, mostra il banner e permette di riconfigurare senza reinstallare. Inoltre i due bundle devono risultare rispettivamente PE x64 e PE x86 e, eseguiti in sequenza sulla stessa macchina, devono lasciare intatti entrambi i file `SoundfontMidiPerformer_Core.exe` nelle proprie cartelle.

### F2 — Motore sonoro GM multitimbrico

- **F2.1** Il motore deve essere un synth SoundFont (SF2/SF3) conforme GM: 16 canali simultanei, 128 programmi melodici + canale 10 percussivo, banco 0.
- **F2.2** Deve supportare almeno: Note On/Off con velocity, Aftertouch (channel pressure), Pitch Bend, Program Change, Control Change 7 (volume), 10 (pan), 11 (expression), 64 (sustain), 91 (reverb send), 93 (chorus send), 120/123 (all notes off), 121 (reset controller).
- **F2.3** I messaggi SysEx e i dati XG/GS devono essere **ignorati** e, se opportuno, segnalati nel log; non devono alterare lo stato del synth.
- **F2.4** Deve essere possibile scegliere il file SoundFont da disco e cambiarlo a runtime; il cambio deve applicarsi ai canali che non stanno suonando e deve essere rifiutato con messaggio se il file non è un SF2/SF3 valido.
- **F2.5** Devono essere forniti cinque SoundFont GM con tutti i 128 strumenti e la mappa percussioni completa, scali per RAM disponibile: TimGM6mb (5,7 MB / GPL-2.0), FluidR3 SF3 (20 MB / MIT, predefinito), MuseScore General SF3 (40 MB / MIT), FluidR3 GM SF2 (148 MB / MIT), MuseScore General HQ SF3 (82 MB su disco, circa 470 MB di RAM / MIT). Viene caricato solo il SoundFont attivo; le licenze sono in `assets/`.
- **F2.6** Polifonia configurabile 16–256 voci, default 128; al superamento deve essere applicato voice stealing della voce più vecchia, senza crash.

**Accettazione:** caricato il SoundFont, inviando Program Change 1 su ogni canale 1–16 si ottengono 16 timbri distinti; il canale 10 produce percussioni; l'invio di SysEx arbitrario non modifica il suono.

### F3 — Selezione e gestione della scheda audio

- **F3.1** L'app deve enumerare tutte le schede di output disponibili e permetterne la selezione da UI.
- **F3.2** Deve usare esclusivamente l'API **WASAPI**, senza backend ASIO e senza driver di terze parti; per ciascun dispositivo devono essere mostrati sample rate (44,1 / 48 kHz) e buffer size (64, 128, 256, 512 frame), con imposizione immediata. L'elenco dispositivi è riletto all'avvio; se è vuoto l'app resta utilizzabile e segnala l'assenza di dispositivi. Il backend cambia solo alla conferma esplicita di "Applica audio".
- **F3.2b** La polifonia massima del motore GM deve essere configurabile tra 16 e 256 voci (predefinito 128, passo 16), applicata a caldo tramite `fluid_synth_set_polyphony` senza riavviare lo stream WASAPI e persistente in `library.json` come `audio.polyphony`. Valori fuori intervallo vengono normalizzati al caricamento.
- **F3.3** Il cambio dispositivo durante la riproduzione deve eseguire un *all notes off* prima del passaggio e riprendere l'audio senza note bloccate.
- **F3.4** In caso di dispositivo rimosso o apertura fallita, l'audio deve fermarsi, il motivo deve essere mostrato all'utente e deve essere possibile selezionare un altro dispositivo senza riavviare l'app.
- **F3.5** La configurazione audio scelta deve essere persistita (§ F1.3).

**Accettazione:** con due dispositivi disponibili, il cambio da uno all'altro avviene in < 1 s, senza eccezioni e senza suoni residui; scollegando il dispositivo attivo compare l'errore e l'app resta utilizzabile.

### F4 — Ingresso MIDI come expander

- **F4.1** Deve essere possibile selezionare un dispositivo MIDI di input (o "qualsiasi dispositivo").
- **F4.2** Ogni messaggio MIDI in ingresso deve essere indirizzato alle tracce compatibili per canale e per range di split (§ F9), con routing determinato prima della sintesi. Un `Note On` con velocity 0 e un messaggio con running status devono essere normalizzati a `Note Off`. Il rilascio va alle sole tracce che avevano avviato quella nota (canale MIDI compreso), anche se split, canale di ricezione o flag `enabled` cambiano dopo: nessuna nota può restare appesa. Un binding con "consume" non può impedire il rilascio della nota. Con l'hold attivo su una traccia (§ A14) il Note Off di quella traccia viene trattenuto e la nota resta sonora: il gruppo precedente viene rilasciato solo quando arriva una nuova nota dopo il rilascio, quando l'hold viene disattivato o quando cambiano le impostazioni che interessano la nota. Panic, cambio dispositivo audio, ricreazione del synth e cambio scena azzerano le note attive e quelle trattenute.
- **F4.3** Deve essere mostrato un indicatore di attività MIDI (lampada che lampeggia al messaggio ricevuto) e un contatore messaggi/s per diagnostica.
- **F4.4** I messaggi MIDI che corrispondono a un binding di controllo (§ F7) devono essere consumati dalla logica di controllo e **non** instradati al synth, salvo il flag "passa al synth" del singolo binding.
- **F4.5** I messaggi di clock, transport e SysEx devono essere ignorati dal motore sonoro (GM puro), ma disponibili come sorgente per i binding se implementabili senza SysEx.
- **F4.6** Il traspose globale e quello per traccia devono essere sommati alla nota MIDI in ingresso prima della sintesi (§ A9). Lo split e i binding NOTE devono invece vedere la nota non trasposta. Il `Note Off` deve rilasciare la nota effettiva memorizzata all'Note On, anche se il traspose è stato cambiato nel frattempo; nessuna nota può restare appesa.

**Accettazione:** una nota su canale 1 attiva solo le tracce il cui range contiene la nota e il cui canale è 1/OMNI; un CC mappato a "cambia pagina" non genera suono. Con traspose globale +2 e traccia 1 = −1, suonando Do4 (60) il synth riceve 61; un binding NOTE su 60 si attiva comunque; se il traspose cambia a +12 prima del rilascio, il Note Off spegne comunque la nota 61.

### F5 — Registrazioni, 16 scene e camb-performance

- **F5.1** Una **Registrazione** è un'unità di memoria nominata che contiene esattamente **16 scene** numerate 1–16. Le configurazioni pregresse con 10 scene vengono ampliate a 16 al caricamento, con le scene 11–16 inizializzate ai valori predefiniti; i dati delle prime 10 restano invariati. I file con 32 scene conservano le prime 16 e i binding delle scene 17–32 vengono eliminati in fase di normalizzazione.
- **F5.2** Ogni scena deve memorizzare uno snapshot completo di: 16 configurazioni traccia (incluso il traspose per traccia), effetti globali, programmi/banchi, volumi/pan/send/split. La pagina corrente dello spartito non fa parte della scena: è associata al brano.
- **F5.3** Il cambio scena deve applicare lo snapshot in modo atomico: *all notes off* → applicazione stato → ripresa. Nessuna nota deve rimanere accesa dopo il cambio.
- **F5.4** La scena attiva deve essere visibile in UI e selezionabile sia da UI sia tramite i binding MIDI/tasto (§ F7).
- **F5.5** Deve essere possibile creare, rinominare, duplicare, cancellare e riordinare Registrazioni. La cancellazione deve richiedere conferma.
- **F5.6** Il cambio Registrazione carica la pagina memorizzata per quel brano; se "ricorda ultima scena/pagina" è disattivato (default) scena e pagina tornano a 1, altrimenti vengono mantenute. Il cambio scena, da solo, non modifica mai la pagina.
- **F5.7** Tutte le modifiche devono essere persistite automaticamente (o con salvataggio esplicito, ma con indicazione di "modifiche non salvate").
- **F5.8** La voce **Brano → Crea brano da midi file** deve richiedere un file MIDI SMF (format 0/1/2) o Karaoke `.kar` e un numero massimo di scene 1–16, poi creare una nuova Registrazione senza toccare quelle esistenti. Ogni scena generata deve configurare i 16 canali GM a partire dai program change/control change del MIDI; i canali inattivi devono essere disabilitati e le scene oltre il numero di sezioni devono restare disabilitate.
- **F5.9** Se il MIDI contiene più sezioni del limite richiesto, le sezioni **adiacenti** devono essere fuse mantenendo l'ordine; non è ammesso scartare le sezioni in eccesso né chiedere all'utente di sceglierle.

**Accettazione:** creare 2 Registrazioni, impostare scene diverse (inclusa la 16) e pagine diverse, passare dall'una all'altra via MIDI: i timbri e le pagine cambiano per brano, nessuna nota resta bloccata, lo stato viene ritrovato al riavvio. Cambiando sola scena, la pagina non si muove. Un `library.json` con sole 10 scene viene letto senza errori e le scene mancanti risultano disponibili con i valori predefiniti. Creare un brano da un MIDI con marker `Intro`, `Strofa`, `Ritornello` e limite 2: devono risultare 2 scene, la seconda con etichetta che conserva i due nomi uniti, e le scene 3–16 disabilitate.

### F6 — Spartiti associati e cambio pagina

- **F6.1** Ogni Registrazione deve poter associare **un** file di spartito: PDF, TXT (UTF-8) o JPEG/PNG.
- **F6.2** Il numero di pagine è determinato così: PDF = pagine effettive del documento; JPEG/PNG = 1; TXT = impaginazione automatica configurabile (default: 40 righe per pagina, 100 caratteri per riga come tetto massimo). Le righe lunghe vanno a capo sulle parole in base alla larghezza reale del pannello, senza troncare il testo; il numero di pagine viene ricalcolato quando il pannello cambia dimensione.
- **F6.3** Devono essere supportati i comandi: pagina successiva, precedente, prima, ultima, vai a pagina N. I valori fuori intervallo devono essere saturati a 1 o all'ultima pagina senza generare errori.
- **F6.4** Il visualizzatore deve mostrare numero pagina corrente/totale, zoom "adatta alla larghezza" e "100%", modalità a schermo intero e il toggle "stacca/riaccetta" verso finestra separata (dettagli in `docs/UI.md`).
- **F6.5** Il caricamento del documento deve avvenire fuori dal thread audio; un file mancante/corrotto deve mostrare un placeholder di errore nello spartito **senza interrompere l'audio**.
- **F6.6** Il cambio pagina via MIDI/tasto deve aggiornare la pagina visibile entro 100 ms e deve essere persistito nella Registrazione corrente, indipendentemente dalla scena attiva.
- **F6.7** Lo spartito TXT generato da un MIDI è **un unico file per brano** e contiene **solo testi e accordi della canzone**: nessuna intestazione di sezione, titolo, analisi, programma GM, elenco note o prefisso descrittivo. Gli accordi sono scritti su una riga dedicata immediatamente sopra il testo corrispondente, con spazi di allineamento sulle parole (posizione ricavata dai tick dei meta event; per gli accordi dedotti dalle note senza tick vengono distribuiti sulle parole); non vengono aggiunte righe vuote di riempimento. Il testo estratto non viene mai troncato a 100 caratteri: le righe lunghe restano intere nel file e il visualizzatore le manda a capo sulle parole. I metadati `ScoreRef` restano a 32 righe per pagina e 100 caratteri per riga, ma servono solo al visualizzatore per impaginare il file: la pagina visibile iniziale è 1 e non dipende dalla scena. I testi MIDI (type 1/5) e i marker (type 6/7) devono essere convertiti in righe leggibili senza includere i marker come intestazioni; i nomi traccia (type 3) non fanno parte del testo della canzone; nei file con testi karaoke (`.kar` o `.mid`) le sillabe dei meta event vengono attaccate: la fine della parola è data da `/`, da uno spazio iniziale/finale nel meta event originale o, in mancanza di entrambi, da un intervallo di tick almeno doppio rispetto a quello tipico; i ritorni a capo presenti nei meta event vengono rispettati e le frasi lunghe vengono spezzate in righe di parole intere con intervalli di tick proporzionali; le lyric (anche di una sola lettera) non sono mai accordi e il testo legale (copyright/"all rights reserved", anche senza spazi o dentro le lyric) non fa parte della canzone. Gli accordi devono essere rilevati dal testo di tipo 1 quando presente e altrimenti calcolati dagli attacchi delle note simultanee confrontandoli con template di accordi (almeno tre note corrispondenti, non la nota più bassa come radice): vengono mantenuti al massimo otto accordi ordinati per posizione musicale; vengono inoltre aggiunti accordi alle righe di testo che non ne hanno, leggendo l’accordo sostenuto in corrispondenza della riga.

**Accettazione:** associare un PDF di 12 pagine, sfogliarlo fino alla fine con un CC MIDI; superare l'ultima pagina non produce errori; riavviando l'app la pagina 12 è ancora attiva per quel brano. Cambiando scena la pagina resta 12. Generare un brano da MIDI con 3 sezioni: il TXT contiene solo righe utili, senza intestazioni né righe vuote, e la scena 3 non modifica la pagina 1. Generare un brano da un `.kar` o da un `.mid` con un accordo `Cmaj7` e tre frammenti di testo `La/`, `la/`, `la`: lo spartito deve contenere la riga `Cmaj7` seguita dalla riga `La la la`, senza prefissi. Con due accordi (`Cmaj7` all'inizio, `G` sulla terza parola) e il testo `La la la la`, la riga accordi deve essere `Cmaj7 G` allineata sopra `La la la la`.

### F7 — Binding MIDI e tasti fisici

- **F7.1** Deve esistere una tabella di **azioni** includente almeno: `Scena 1..16`, `Scena successiva`, `Scena precedente`, `Registrazione successiva`, `Registrazione precedente`, `Registrazione N`, `Playlist successiva`, `Playlist precedente`, `Pagina successiva`, `Pagina precedente`, `Pagina N`, `Panic (all notes off)`, `Mostra/Nascondi spartito`, `Hold traccia 1..16` (toggle dell'hold della singola traccia, senza binding predefiniti).
- **F7.2** Ogni azione deve poter essere associata a uno o più trigger tra: Nota MIDI (con filtro canale "qualsiasi" o 1–16), Control Change (con soglia/configurazione valore), Program Change, e tasto fisico Windows.
- **F7.3** Deve essere disponibile una modalità "impara": l'utente seleziona un'azione, preme un tasto o invia un messaggio MIDI e il binding viene registrato automaticamente.
- **F7.4** In caso di binding multipli sulla stessa azione valgono tutti; in caso di conflitto tra azioni diverse, ha priorità il binding con l'ID più basso (ordinamento esplicito in UI) e deve essere mostrato un avviso di conflitto.
- **F7.5** I tasti fisici devono funzionare anche quando l'applicazione non è in primo piano (hotkey globali Win32), con fallback a shortcut locali se la registrazione globale fallisce.
- **F7.6** I binding devono essere persistiti e modificabili senza riavvio.

**Mappa di default richiesta (da poter modificare):**

| Azione | MIDI | Tasto fisico |
|---|---|---|
| Scena 1..16 (selezione diretta) | CC 20..31 e CC 33..36 | F1..F12 / Ctrl+F1..F4 |
| Scena successiva / precedente | CC 81 / CC 80 | — |
| Registrazione succ./prec. | CC 82 / CC 83 | Ctrl+PgDn / Ctrl+PgUp |
| Pagina succ./prec. | CC 84 / CC 85 | PgDn / PgUp |
| Playlist succ./prec. | CC 86 / CC 87 | Ctrl+Shift+PgDn / Ctrl+Shift+PgUp |
| Panic | CC 120 su qualsiasi canale | Esc |

**Accettazione:** con l'app in background, premendo PgDn la pagina avanza; inviando CC 84 da MIDI la pagina avanza; premendo Ctrl+F4 si attiva la scena 16; inviando CC 36 si attiva la scena 16; inviando una nota mappata a "scena 3" non si sente alcuna nota (pass-through disattivato). Le configurazioni con 10 scene ricevono al caricamento i binding mancanti per le scene 11–16 senza perdere le eventuali rimappature dell'utente; i binding delle scene 17–32 vengono rimossi.

### F8 — Playlist configurabili

- **F8.1** Deve essere possibile creare playlist nominate contenenti un elenco ordinato di Registrazioni, con aggiunta, rimozione e riordino tramite i pulsanti `▲`/`▼` della sidebar. Lo spostamento deve essere di una posizione alla volta, la selezione deve seguire il brano spostato e la posizione corrente della playlist deve continuare a riferirsi allo stesso brano.
- **F8.2** Selezionare un elemento deve caricare la Registrazione corrispondente (con le regole di F5.6).
- **F8.3** Deve essere possibile passare all'elemento successivo/precedente tramite UI e tramite i binding di F7; il comportamento a fine lista (stop o wrap) deve essere configurabile, default **stop**.
- **F8.4** La posizione corrente di ogni playlist deve essere persistita.
- **F8.5** Una Registrazione cancellata deve essere rimossa dalle playlist che la contenevano, con avviso all'utente.

**Accettazione:** creare playlist con 3 brani, navigare avanti/indietro via MIDI, chiudere e riaprire: la posizione viene mantenuta. Spostare il secondo brano in prima posizione con `▲`: l'ordine e la selezione si aggiornano, il brano attivo resta lo stesso, `Playlist successiva` passa al brano che era terzo e l'ordine viene ritrovato dopo il riavvio.

### F9 — Configurazione delle 16 tracce

- **F9.1** Per ciascuna delle 16 tracce devono essere configurabili e mostrati:
  - `abilitata` (on/off);
  - `canaleRicezione`: 1–16 oppure OMNI (tutti); default: traccia N → canale N, canale 10 = batteria;
  - `bankMSB`, `bankLSB`, `programma GM` (1–128); default banchi 0 (il SoundFont è globale, scelto in Impostazioni);
  - `volume` 0–127, `pan` L63..C..R63, `espressione` 0–127;
  - `reverbSend` 0–127, `chorusSend` 0–127;
  - `splitLeft` 0–127, `splitRight` 0–127 (default 0 e 127), mostrati nelle colonne `DA`/`A` della griglia;
  - `transpose` −24..+24 semitoni (default 0), sommato al traspose globale.
- **F9.2** Validazione: `splitLeft ≤ splitRight`; se l'utente inserisce valori invertiti, l'app deve correggerli automaticamente (swap) e mostrare un avviso.
- **F9.3** Effetti globali: reverb on/off con almeno 4 tipologie (es. "room small", "room large", "hall", "plate") e chorus on/off con almeno 3 profondità; i send di traccia devono essere indipendenti.
- **F9.4** Le modifiche a pan, send, volume e split devono essere applicate **a caldo**, senza riavviare note o scene, e senza glitch udibili.
- **F9.5** Deve essere possibile copiare la configurazione di una traccia a un'altra e azzerare una traccia ai valori GM di default.
- **F9.6** I valori di traspose globale e per traccia fuori da −24..+24 devono essere normalizzati al caricamento di `library.json` e le configurazioni pregresse senza il campo devono mantenere 0. Il traspose per traccia viaggia nel `.scenepack`; quello globale no.
- **F9.7** Per ogni traccia devono essere configurabili e mostrati direttamente nella griglia tre flag di ricezione: `receiveSustain` (colonna `SUS`, CC 64), `receivePitchBend` (colonna `PB`, messaggi `0xE0`) e `receiveModulation` (colonna `MOD`, CC 1), tutti `true` di default. I flag fanno parte dello snapshot della scena e viaggiano nel `.scenepack`; configurazioni pregresse senza i campi devono mantenere `true`. Quando un flag passa da `true` a `false`, il rispettivo stato GM del canale viene riportato a riposo (sustain/modulazione a 0, pitch bend centrato a 8192) senza riavviare le note. I binding globali e i controlli di reset (CC 120/121/123) non sono filtrati da questi flag.

**Accettazione:** impostare traccia 1 = OMNI con split 0–59 e traccia 2 = OMNI con split 60–127, programmi diversi: suonando Do3 si sente solo il timbro 1, suonando Do4 solo il timbro 2; impostando entrambi i range 0–127 si sentono entrambi (layer). Con traspose globale +12 e traspose traccia −12 la nota suonata torna all'altezza originale senza cambiare gli split. Disabilitando il sustain sulla traccia 1 e premendo il pedale, solo la traccia 2 sostiene le note; se il pedale era già premuto, disabilitare il flag rilascia subito le note sostenute sulla traccia 1.

### F10 — Aspetti non funzionali e stabilità

- **F10.1** Latenza MIDI→audio, misurata con loopback MIDI + registrazione dell'uscita audio, configurazione 48 kHz / 128 frame / WASAPI: **mediana ≤ 6 ms, p95 ≤ 10 ms**, su hardware di riferimento dichiarato nel README.
- **F10.2** Il thread audio non deve eseguire allocazioni dinamiche, I/O su file, logging sincronico né attendere mutex UI; deve usare code lock-free per comandi MIDI e parametri.
- **F10.3** Aggiornamenti UI derivati da eventi MIDI devono essere limitati a 30 Hz per evitare sovraccarico grafico.
- **F10.4** Con 128 voci attive su un PC di riferimento (es. Ryzen 5 3600 / equivalente), uso CPU del processo < 40% e nessun dropout audio in 10 minuti di test.
- **F10.5** L'app deve registrare in un file di log locale (con timestamp) errori audio/MIDI, dispositivi collegati/scollegati e binding attivati; non deve registrare dati sensibili.
- **F10.6** Tutti i file di configurazione devono essere scritti in modo atomico (scrittura temporanea + rename) e lettura deve tollerare JSON corrotto ripristinando i default con avviso.

### F11 — Esportazione/importazione della libreria in un unico file

- **F11.1** L'app deve poter **esportare** in un singolo file tutte le Registrazioni e le Playlist, con le relative scene, parametri delle 16 tracce, effetti globali, pagine correnti e spartiti associati.
- **F11.2** L'app deve poter **importare** lo stesso file ripristinando Registrazioni e Playlist; l'import deve funzionare anche su un profilo utente vuoto.
- **F11.3** Formato del file: archivio **ZIP** con estensione `.scenepack`, contenente `manifest.json`, `library.json` e le risorse incorporate sotto `scores/` (e, se richiesto, `soundfonts/`). Il manifest deve contenere: `formatVersion`, data esportazione, versione app, conteggi e checksum SHA-256 di ogni voce.
- **F11.4** Deve essere possibile scegliere l'ambito di esportazione: **Tutto** oppure **Selezione** (Registrazioni selezionate + Playlist che le contengono). L'esportazione di una Playlist deve includere automaticamente tutte le Registrazioni da essa referenziate.
- **F11.5** Opzioni di esportazione: **Includi spartiti** (default attivo) e **Includi SoundFont** (default disattivo, con avviso di dimensione prima di procedere). Se uno spartito referenziato non è più disponibile, l'export deve segnalarlo e proseguire solo dopo conferma, mantenendo il riferimento originale.
- **F11.6** Prima dell'import l'app deve mostrare un'**anteprima** con: numero Registrazioni, numero Playlist, numero spartiti incorporati, dimensione totale e versione del file. L'utente sceglie la modalità: **Unisci** (default) o **Sostituisci tutto** (con conferma e backup automatico della libreria corrente).
- **F11.7** In caso di conflitto di UUID durante l'Unisci, l'utente deve poter scegliere per ogni collisione: `Crea copia con nuovo UUID` (default), `Sostituisci esistente`, `Mantieni esistente`. Con `Crea copia` gli ID delle Registrazioni importate devono essere riscritti anche nelle Playlist importate che li referenziano (remap old→new).
- **F11.8** L'import deve essere **transazionale**: il file viene validato (ZIP, manifest, versione, checksum) ed estratto in una cartella temporanea; solo al successo la libreria corrente viene aggiornata in modo atomico. In caso di errore non deve essere modificato alcun dato esistente.
- **F11.9** Le risorse incorporate devono essere estratte in `%APPDATA%/SoundfontMidiPerformer/imported/<packId>/` e i riferimenti `ScoreRef.path` aggiornati di conseguenza. I riferimenti non incorporati restano assoluti e, se il file manca, mostrano il placeholder di errore (F6.5).
- **F11.10** Il file `.scenepack` **non** include impostazioni audio/MIDI, binding di controllo, preferenze UI o file di log; queste restano locali alla macchina.
- **F11.11** Versione del formato: `formatVersion = 1`. Un file con versione successiva deve essere rifiutato con messaggio chiaro e senza modifiche; versioni precedenti vengono migrate automaticamente quando possibile.
- **F11.12** Dimensioni: oltre 200 MB l'app deve mostrare un avviso di conferma; oltre 2 GB l'operazione deve essere rifiutata con messaggio.
- **F11.13** L'esportazione e l'importazione devono mostrare avanzamento non bloccante e non devono mai intervenire sul thread audio.

**Accettazione:** esportare una libreria con 3 Registrazioni, 2 Playlist e 3 PDF embeddate; azzerare il profilo; importare il file: le 16 scene per Registrazione, i parametri traccia, le pagine correnti, l'ordine delle Playlist e `currentIndex` risultano identici e gli spartiti si aprono. Ripetendo l'import sullo stesso profilo con `Crea copia`, si ottengono 6 Registrazioni senza UUID duplicati e le Playlist importate puntano alle copie. Un `.scenepack` con checksum alterato viene rifiutato senza modificare la libreria.

---

## 4. Modello dati (entità e validazione)

```text
AppSettings {
  version: int,
  audio: { deviceId, api: WASAPI, sampleRate, bufferFrames, polyphony: 16..256 },
  midi: { inputDeviceId | "any" },
  soundFonts: [ SoundFont ],
  activeSoundFontId: string,
  shortcuts: [ MidiBinding ],
  ui: { language: "it", scoreFullscreen: bool },
  globalTranspose: -24..24     // semitoni applicati a tutte le tracce
}

SoundFont { id: uuid, path: string, displayName: string, valid: bool }

Registration {
  id: uuid, name: string, order: int,
  rememberLastSceneAndPage: bool (default false),
  score: ScoreRef | null,
  currentPage: int >= 1,
  scenes: [ Scene x16 ]
}

Scene {
  index: 1..16, name: string,
  tracks: [ TrackSettings x16 ],
  global: { reverbOn, reverbType, chorusOn, chorusDepth }
}

TrackSettings {
  index: 0..15, enabled: bool,
  receiveChannel: 1..16 | "OMNI",
  bankMSB: 0..127, bankLSB: 0..127, program: 1..128,
  volume: 0..127, expression: 0..127, pan: -63..63,
  reverbSend: 0..127, chorusSend: 0..127,
  splitLeft: 0..127, splitRight: 0..127,  // splitLeft <= splitRight
  transpose: -24..24,                      // semitoni della singola traccia
  receiveSustain: bool (default true),     // CC 64
  receivePitchBend: bool (default true),   // messaggi 0xE0
  receiveModulation: bool (default true),  // CC 1
  hold: bool (default false)               // latch note/acordo come lower arranger
}

ScoreRef {
  path: string,                 // percorso assoluto locale, aggiornato all'import
  embeddedPath: string | null,  // "scores/<scoreId>.<ext>" dentro il .scenepack
  scoreId: uuid,
  kind: PDF|TXT|IMAGE,
  linesPerPage: int, charsPerLine: int,
  sha256: string | null         // checksum del file incorporato
}

Playlist { id: uuid, name: string, items: [ registrationId ], currentIndex: int, wrap: bool }

MidiBinding {
  id: int (priorità), action: Action,
  trigger: { type: NOTE|CC|PROGRAM|KEY, channel: ANY|1..16,
             noteOrCcOrKey: int, valueRule: ANY|EQUALS|MIN, value: int },
  consume: bool (default true)
}

// Contenuto di un file .scenepack (ZIP)
LibraryPackage {
  manifest.json: {
    formatVersion: 1, appVersion: string, exportedAt: ISO8601,
    scope: ALL|SELECTION, options: { includeScores: bool, includeSoundFonts: bool },
    counts: { registrations: int, playlists: int, scores: int, soundFonts: int },
    entries: [ { path: string, bytes: int, sha256: string } ]
  },
  library.json: {
    registrations: [ Registration ],
    playlists: [ Playlist ]
  },
  scores/: [ <scoreId>.pdf | <scoreId>.txt | <scoreId>.jpg ... ],
  soundfonts/: [ <soundFontId>.sf2 | <soundFontId>.sf3 ]   // opzionale
}
```

**Regole di validazione:** UUID univoci; `Scene` sempre 10 elementi indicizzati 1–10; `TrackSettings` sempre 16 elementi indicizzati 0–15; `Playlist.items` può contenere solo ID di Registrazioni esistenti; versione JSON superiore a quella supportata → rifiuto con messaggio, non sovrascrittura. Per i `.scenepack`: ogni voce del manifest deve corrispondere a un file presente con checksum valido; `library.json` deve contenere solo ID di Registrazioni presenti nel pacchetto o già in locale (in quest'ultimo caso solo in modalità Unisci); le Playlist con riferimenti risolti via remap devono essere riscritte prima del salvataggio.

---

## 5. Architettura e tecnologie designate

| Livello | Scelta | Motivo |
|---|---|---|
| Linguaggio | C++20 | Controllo del thread audio e latenza |
| UI | Qt **5.15.2 LTS** Widgets + QtPdf 5.15 (o PDFium diretto) | Ultima versione Qt con supporto Windows 7; PDF, JPEG/PNG e TXT, finestre multiple |
| Sintesi | FluidSynth 2.4+ (SF2/SF3, GM) | Motore SoundFont maturo e leggero |
| Audio I/O | RtAudio 6.0.1 compilato senza ASIO, solo backend WASAPI | Selezione dispositivi e callback di bassa latenza, senza licenze proprietarie |
| MIDI I/O | RtMidi 4.x (Windows Multimedia) | Ingresso MIDI con timestamp |
| JSON | `nlohmann/json` o `QJsonDocument` | Persistenza leggibile e versionabile |
| Archivio `.scenepack` | minizip/zlib + SHA-256 | File unico, compatibile Win7, con verifica integrità |
| Build | CMake + MSVC **2019 (v142)**, Windows 8.1 SDK, `WINVER=_WIN32_WINNT=0x0601`, x64 primario e x86 secondario | Toolchain che supporta Windows 7 SP1; evitare MinCore.lib |
| Hotkey globali | Win32 `RegisterHotKey`, fallback `QShortcut` | Funzionamento in background |
| Dati | `%APPDATA%/SoundfontMidiPerformer/` (JSON + log + SoundFont opzionale) | Convenzione Windows |

**Vincolo architetturale:** FluidSynth deve essere pilotato in modalità *render* (`fluid_synth_process` o equivalente) dentro il callback audio di RtAudio; non deve aprire in autonomia un dispositivo audio. I comandi MIDI e i cambi parametro devono passare da code lock-free verso il thread audio. Le operazioni pesanti (caricamento SF2, PDF, scrittura JSON) restano sul thread UI.

**Vincoli Windows 7:** Qt 6 non supporta Win7; usare Qt 5.15.2 con stile Fusion, Segoe UI e scaling esplicito a 100%. L'installer deve includere l'UCRT redistribuibile. Il modulo QtPdf di Qt 5.15 è *technology preview*: se non disponibile nella toolchain, usare PDFium diretto mantenendo identica la UI descritta in `docs/UI.md`.

**Nota di licenza (distribuzione):** SoundfontMidiPerformer è distribuito sotto GPLv3. RtAudio è compilato senza la feature `asio`: nessun codice, SDK o driver Steinberg è presente nel bundle e non serve alcun accordo con Steinberg. Il bundle contiene `licenses/SoundfontMidiPerformer-GPLv3.txt`, `licenses/SOURCES-NOTICE.txt` e il sorgente corrispondente in `source/SoundfontMidiPerformer-src.zip`. Le condizioni di Qt, FluidSynth e dei SoundFont restano quelle dichiarate nel README.

---

## 6. Fuori scope (prima versione)

- Host VST/AU o effetti terzi; solo internal reverb/chorus del synth.
- Supporto XG/GS completo e SysEx (per scelta esplicita dell'utente).
- Registrazione audio o MIDI, sequencer, loop, metronomo.
- Riconoscimento automatico accordi, trasposizione, quantizzazione.
- UI touch, versione mobile/web, sincronizzazione cloud, download spartiti.
- Routing MIDI in uscita verso dispositivi esterni (oltre al synth interno).
- Multi-output per canale (un solo stereo out per dispositivo selezionato).
- Esportazione di impostazioni audio/MIDI, binding, preferenze UI o log nel `.scenepack` (F11.10).

---

## 7. Sequenza di implementazione consigliata (per il programmatore)

1. **F1 + F3 + F2 + F4**: scheletro audio/MIDI, mettere in piedi il loop a bassa latenza e misurare F10.1 prima di aggiungere il resto.
2. **F9**: motore di routing e configurazione traccia; verificare F9 con test MIDI automatici.
3. **F5 + F8**: modello dati, serializzazione, scene e playlist.
4. **F6**: visualizzatore spartiti e paginazione.
5. **F7**: binding MIDI/tasti e impostazione dei default.
6. **F10.5/F10.6**: log, atomicità, test di stabilità.
7. **F11**: import/export `.scenepack` con anteprima, merge transazionale e test di round-trip.

**Rischio da tenere sotto controllo:** FluidSynth potrebbe non esporre i send di reverb/chorus per canale con la semantica richiesta in F9.3; in quel caso il programmatore deve implementare il mix dei send nel livello audio (bus separati) senza superare la soglia di latenza di F10.1, oppure segnalare il limite prima di procedere.

---

## 8. Criteri di collaudo end-to-end

1. Avviare con WASAPI a 48 kHz/128 frame: il test di loopback riporta p95 ≤ 10 ms.
2. Caricare un SF2 GM, suonare una nota su canale 1: si sente il pianoforte; su canale 10: si sente la batteria.
3. Configurare split a metà tastiera su due tracce OMNI: i due lati producono timbri diversi.
4. Richiamare le 16 scene via F1–F12 / Ctrl+F1–F4 e via CC 20–31 / 33–36, oltre al cambio avanti/indietro con CC 81/80: ogni scena ripristina programmi/pan/send/split; nessuna nota rimane accesa.
5. Associare un PDF a una Registrazione, sfogliarlo con PgDn/CC 84 e verificare che la pagina venga persistita per il brano e resti invariata cambiando scena.
6. Creare una playlist di 3 brani, navigare con Ctrl+PgDn e verificare la persistenza alla riapertura.
7. Cambiare scheda audio e dispositivo MIDI a caldo: nessun crash, errore mostrato se dispositivo assente.
8. Inviare un SysEx XG e verificare che non alteri il suono (GM puro, A1).
9. Corrompere un file JSON di configurazione: l'app ripristina i default, mostra un avviso e non sovrascrive il file corrotto con dati persi.
10. Round-trip `.scenepack`: esporta → azzera profilo → importa → verifica scene, tracce, pagine, playlist e spartiti incorporati; importa di nuovo scegliendo "Crea copia" e verifica remap degli ID; importa un file con checksum alterato e verifica che la libreria resti invariata.

---

## 9. Note aperte per l'hand-off

- Nessuna domanda bloccante rimasta: sono state confermate le scelte su motore (GM standard), piattaforma (Windows 7+ nativo), spartito (integrato + staccabile) e risoluzione minima (1024×600).
- L'interfaccia è specificata separatamente in `docs/UI.md` e ha priorità di discussione prima dell'implementazione.
- Se in seguito l'utente intendesse per "Performance" un preset Yamaha distinto dalla Registrazione, aggiungere una nuova entità e relativo binding senza modificare il modello delle 16 scene (vedi A3).
- Nome del prodotto: **SoundfontMidiPerformer**. L'eseguibile distribuito è un bundle a file unico (`SoundfontMidiPerformer.exe`) che incorpora applicazione, DLL e SoundFont GM predefinito.
