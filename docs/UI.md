# Specifica interfaccia grafica — SoundfontMidiPerformer (expander GM live)

**Complemento di `SPEC.md`.** Questa sezione definisce UI, layout, flussi e stati dell'interfaccia.  
**Vincoli confermati:** Windows 7 SP1, risoluzione minima **1024×600**, spartito integrato **e** staccabile con toggle.

---

## 1. Principi di interazione

1. **Live-first**: nessuna azione live deve richiedere più di 2 click o l'uso del mouse (tutte le azioni hanno MIDI/tasto).
2. **Sempre visibili**: nome brano, scena attiva, stato audio/MIDI, pulsante PANIC e 16 scene (su una riga).
3. **Progressive disclosure**: la vista "Tracce" mostra solo i parametri live (volume, pan, send) e un riepilogo dello split; banchi, espressione e limiti di split sono in "Avanzate" espandibile; il SoundFont è globale e si sceglie in Impostazioni.
4. **Nessun dialogo modale durante il live**: salvataggio automatico; solo conferme per operazioni distruttive (cancellazione brano/playlist) fuori dal contesto live.
5. **Feedback immediato**: ogni comando MIDI/tasto produce un cambiamento visibile entro 100 ms (LED, evidenziazione, pagina).
6. **Coerenza Win7**: stile Fusion, nessun effetto di trasparenza/acrylic, font di sistema disponibili su Win7.

---

## 2. Sistema visivo

| Elemento | Valore |
|---|---|
| Tema | Scuro di default: sfondo `#1E1E1E`, pannelli `#2B2B2B`, testo `#EDEDED`, bordi `#3C3C3C` |
| Accento | Blu `#2D7FF9` per selezione/scena attiva; verde `#4CAF50` per MIDI/audio OK; rosso `#E53935` per errori |
| Font | Segoe UI 9 pt (ui), 10 pt (titoli), Consolas 9 pt (valori numerici) |
| Pulsanti live | Altezza minima 32 px, larghezza minima 40 px (scene: 60 px) |
| Spaziatura | 4 / 8 / 12 px;_no_ padding 16 px nei pannelli |
| Icone | Icone semplici + etichetta testuale; mai solo colore come segnale |
| Tooltip | Obbligatorio su ogni campo tecnico (CC, banco, split) |
| Ridimensionamento | Layout responsive: da 1024×600 in su nessuna barra di scorrimento orizzontale; sotto 1024×600 compare modalità "compatta" con sidebar ridotta a 190 px |

---

## 3. Layout principale (1024×600)

```
+------------------------------------------------------------------------------------------+
| SoundfontMidiPerformer Brano: Intro Theme  MIDI ● AUDIO ● [PANIC] [Impostazioni]          | 44
+-----------+------------------------------------------------------------------------------+
| PLAYLIST  | [ Spartito ][ Tracce ][ Controlli ][ Impostazioni ]                          | 32
| Set A   v |                                                                              |
|-----------|  +----------------------------------------------------------------------+   |
| 1 Intro * |  | Pagina 3/12      [-] [100% v] [Adatta] [Schermo intero] [Stacca >]    |   |
| 2 Bolla   |  |                                                                      |   |
| 3 Finale  |  |              (spartito / placeholder / errore)                       |   |
|           |  |                                                                      |   |
| [Cerca...]|  +----------------------------------------------------------------------+   |
| [+ Nuovo] |                                                                              |
+-----------+------------------------------------------------------------------------------+
| [< Prec]  [1][2][3][4][5][6][7][8][9][10][11][12][13][14][15][16]  [Succ >]  SCENA 3/16  | 40
+------------------------------------------------------------------------------------------+
```

**Dimensioni:** top bar 44 px · sidebar 240 px (190 in compatta) · tab bar 32 px · bottom bar 40 px (una riga di 16 pulsanti scena da 44×28 px).

Area centrale a 1024×600: ~784×450 px, sufficiente per viewer di ~400 px di altezza.

**Regole di layout:**
- La barra inferiore con le 16 scene (una riga) **non** è mai coperta da dialoghi o pannelli.
- La sidebar è a tab. **Playlist**: mostra la playlist attiva (selezionabile anche dal combo in alto) con elenco brani numerato, indicatore di scena attiva `*` e nome; sotto l'elenco `+` aggiunge il brano corrente, `-` rimuove quello selezionato, `▲`/`▼` lo spostano di una posizione. **File MIDI**: treeview del filesystem filtrata su `.mid/.midi/.smf/.kar`; il file selezionato può essere aperto nel **Lettore Karaoke** oppure importato come brano/spartito con **Importa brano MIDI**.
- Il titolo della finestra include brano e scena: `Intro Theme — Scena 3 — SoundfontMidiPerformer`.
- Ridimensionando la finestra, le colonne delle tabelle si adattano; i pulsanti scena rimangono 16 e non si comprimono sotto 44 px.

---

## 4. Viste a schede

### 4.1 Spartito (default)
- Toolbar: `Pagina x/y` (campo editabile), `◀`, `▶`, zoom `− / 100% / +`, `Adatta larghezza`, `Schermo intero (F11)`, **`Stacca >`**.
- Area di visualizzazione: PDF/TXT/JPEG renderizzati su sfondo bianco con ombreggiatura; navigazione con rotellina quando ingrandito.
- Footer del pannello: percorso file e tipo (PDF/TXT/Immagine) in testo secondario.
- Stato "staccato" (§5) sostituisce l'area con un placeholder: *"Spartito in finestra separata — [Riaccetta]"*.

### 4.2 Tracce
Tabella compatta a 16 righe con colonne:

| Colonna | Controllo | Note |
|---|---|---|
| `#` | testo 1–16 | Canale 10 etichettato `10 (DRUM)` |
| ON | checkbox | Disattiva la traccia senza cancellarne i parametri |
| CH | combo `1..16 / OMNI` | OMNI evidenziato in blu |
| TRS | spin −24..+24 | Semitoni della traccia, sommati al traspose globale; `0` = nessuno |
| PRG | combo con nome GM | Nome dello strumento visibile; numero GM nel tooltip (es. `Acoustic Grand Piano — GM 1`) |
| VOL | slider 0–127 | Valore numerico a destra |
| PAN | slider L63..R63 | Centro marcato |
| REV | spin 0–127 | Send reverbero |
| CHR | spin 0–127 | Send chorus |
| DA | combo note MIDI `C-1`…`G9` | Split inferiore, inclusivo |
| A | combo note MIDI `C-1`…`G9` | Split superiore, inclusivo; se minore di `DA` viene riordinato automaticamente |
| SUS | checkbox | Ricevi sustain (CC 64); attiva di default |
| PB | checkbox | Ricevi pitch bend; attiva di default |
| MOD | checkbox | Ricevi modulazione (CC 1); attiva di default |
| HOLD | checkbox | Hold tipo lower: la nota/acordo resta sonoro dopo il rilascio; il nuovo accordo lo sostituisce; disattivata di default |
| DETT | pulsante | Apre/chiude "Avanzate" |

**Avanzate (traccia selezionata):** `bankMSB`, `bankLSB`, `expression`; il pulsante `Tutta la tastiera` riporta a `0–127` le colonne `DA`/`A` della riga selezionata e mostra l'anteprima dell'intervallo. Lo split filtra la nota **suonata**: il traspose non sposta la zona della tastiera.

Le colonne `SUS`, `PB`, `MOD` e `HOLD` sono indipendenti per ogni traccia e vengono salvate con la scena. Con `HOLD` attivo puoi anche usare le azioni `Hold traccia 1..16` dalla tabella Controlli per attivarlo/disattivarlo via MIDI o tasto. Se disabiliti un controllo mentre era attivo, il canale GM di quella traccia torna a riposo (pedale e modulazione a 0, bend centrato); i binding globali continuano a ricevere i messaggi MIDI normalmente.

In basso: `Reverbero: on/off + tipo [Small room|Large room|Hall|Plate]` e `Chorus: on/off + profondità [1|2|3]`.

### 4.3 Controlli
Tabella `Azione | Tipo | Canale/Modificatore | Valore/Tasto | Regola | Passa al synth | Impara`.
- Il `Tipo` può essere `NOTE`, `CC`, `PROGRAM` oppure `KEY`: scegliendo **KEY** le colonne `Canale` e `Valore` diventano rispettivamente un selettore di **modificatore** (`—`, Ctrl, Alt, Shift, combinazioni) e un elenco di **tasti della tastiera del computer** (lettere, numeri, F1–F24, frecce, PgUp/PgDn, barra spazio, ecc.). Non serve più conoscere il codice numerico del tasto.
- Il pulsante `Impara` compila comunque i campi premendo il tasto reale; la scelta manuale e quella appresa producono lo stesso binding.
- Per `KEY` le colonne `Regola` e `Passa al synth` vengono disattivate perché non si applicano ai tasti.
- Pulsante `+ Nuova regola` apre una riga vuota in modalità impara.
- In caso di conflitto (due azioni sullo stesso trigger) compare un banner giallo: *"Conflitto: CC 84 assegnato a Pagina successiva e Scena successiva. Verrà eseguita la regola con priorità più bassa."*
- Pulsante `Ripristina mappa di default` con conferma.

### 4.4 Impostazioni
Gruppi disposti in verticale, con salvataggio automatico tranne "Applica" audio:
1. **Audio**: dispositivo di output (WASAPI), sample rate, buffer, `[Applica audio]`. Non c'è più il selettore di API: l'unico backend è WASAPI e non richiede driver aggiuntivi. Se l'elenco dispositivi è vuoto compare un messaggio che invita a rileggere i dispositivi; la nuova configurazione diventa attiva solo dopo `[Applica audio]`.
   - **Polifonia massima** (16–256 voci, predefinito 128, passo 16): si applica subito alla modifica, senza riavviare lo stream audio, e viene salvata con le altre impostazioni. Valori bassi riducono il carico della CPU sui PC meno potenti.
2. **MIDI**: elenco porte MIDI in ingresso con selezione multipla (checkbox), `[Applica MIDI]`. Nessuna selezione = tutte le porte disponibili.
3. **Trasposizione globale**: spin −24..+24 semitoni, applicata a tutte le tracce e sommata al valore `TRS` di ciascuna. Valori fuori intervallo vengono normalizzati. Le note già iniziate non cambiano altezza fino al rilascio.
4. **SoundFont**: elenco dei cinque banchi inclusi (5,7 / 20 / 40 / 148 / 82 MB, con RAM consigliata), selezione dell'attivo, `[Aggiungi .sf2/.sf3]`, `[Rimuovi]`, validità. Viene caricato solo il banco attivo.
5. **Spartito TXT**: righe per pagina (default 40), caratteri per riga (default 100).
6. **Generali**: ricorda scena e pagina per brano (se disattivato, al cambio brano si riparte da scena/pagina 1), wrap playlist, tema scuro/chiaro.
7. **Libreria**: pulsanti `[Esporta libreria...]` e `[Importa libreria...]`, con richiamo degli ultimi percorsi usati. Gli stessi comandi sono disponibili anche nel menu `File`.

---

## 5. Finestra spartito staccata

- Titolo: `Spartito — <nome brano>`; geometria e stato fullscreen memorizzati per brano.
- Toolbar identica a quella integrata, più pulsante `< Riaccetta`.
- `F11` = fullscreen; doppio clic sull'area = fullscreen; `Esc` esce dal fullscreen.
- Chiudere la finestra staccata **riaggancia** lo spartito alla finestra principale (nessuna perdita della pagina corrente).
- I comandi MIDI/tasto di cambio pagina aggiornano sempre la pagina, sia che lo spartito sia integrato sia staccato.
- Su due monitor, la finestra staccata ricorda il monitor su cui era stata posizionata.

---

## 6. Flussi principali

**Cambio scena (F1–F12 / Ctrl+F1–F4 / CC 20–31 e 33–36 / CC 81/80 / click):**
1. evidenziazione immediata del pulsante scena; il pulsante mostra il numero, il nome completo è nel tooltip e nella barra in basso a sinistra;
2. *all notes off* → applicazione snapshot 16 tracce + effetti; la pagina dello spartito resta invariata;
3. aggiornamento titolo finestra e LED;
4. log dell'evento.

**Cambio pagina (PgUp/PgDn / CC 85/84 / click):**
1. trigger consumato (non inviato al synth, salvo flag pass-through);
2. clamp a `[1, pagineTotali]`;
3. render pagina e aggiornamento indicatore `x/y`;
4. persistenza nel brano corrente, indipendentemente dalla scena attiva.

**MIDI learn:**
1. utente seleziona riga azione → `[Impara]`;
2. banner: *"Premi un tasto o invia un messaggio MIDI... (Esc annulla, 10 s)"*;
3. primo evento catturato → anteprima (es. `CC 84, canale 1`);
4. `[Assegna]` → salvataggio; se il trigger è già usato, avviso di conflitto con opzione "Sostituisci".

**Nuova registrazione con spartito:**
1. `[+ Nuovo]` nella sidebar → campo nome inline (Enter conferma, Esc annulla);
2. scheda Spartito → `[Scegli file...]` → filtro `*.pdf;*.txt;*.jpg;*.jpeg;*.png`;
3. validazione file → anteprima pagina 1 → salvataggio automatico.

**Crea brano da midi file:**
1. menu **Brano → Crea brano da midi file** → selettore `*.mid;*.midi;*.smf;*.kar`;
2. dialogo `Numero massimo di scene da generare (1-16)` (default 8);
3. analisi SMF/Karaoke: marker/testo → sezioni; in assenza di marker, euristiche su accordi, densità, silenzi e program change; le parole karaoke (anche nei `.mid`) vengono unite in frasi leggibili; eventuali sezioni eccedenti vengono fuse in ordine;
4. viene creata una nuova Registrazione selezionata, con un unico spartito TXT contenente solo testi e accordi (riga accordi allineata sopra le parole del testo, senza intestazioni né righe vuote); il visualizzatore impagina a `32` righe/pagina (con a capo automatico sulle parole in base alla larghezza, al massimo `100` caratteri/riga), la pagina visibile parte da 1 e le scene disponibili mostrano i programmi GM dei canali attivi;
5. conferma con nome brano, numero scene generate e percorso dello spartito; salvataggio automatico in `library.json`.
6. il file MIDI **non** viene riprodotto: l'azione serve solo a costruire il brano per l'expander.

**Errore dispositivo audio rimosso:**
1. LED audio diventa rosso, banner non modale in cima all'area centrale;
2. pulsante `[Riconfigura audio]` apre Impostazioni → Audio;
3. nessun dialogo bloccante, nessun suono residuo, MIDI continua a funzionare.

**Esportazione libreria:**
1. `[Esporta libreria...]` → dialogo con: ambito `Tutto / Selezione`, checkbox `Includi spartiti` (attiva) e `Includi SoundFont` (disattiva), stima dimensione;
2. se manca uno spartito referenziato o la dimensione supera 200 MB → avviso con `[Esporta comunque]` / `[Annulla]`;
3. dialogo "Salva con nome" con estensione predefinita `.scenepack`;
4. barra di avanzamento non bloccante → conferma: *"3 registrazioni, 2 playlist, 3 spartiti esportati"*.

**Importazione libreria:**
1. `[Importa libreria...]` → scelta file `.scenepack`;
2. validazione → anteprima con conteggi, dimensione, versione e note su eventuali file mancanti;
3. scelta modalità `Unisci` (default) / `Sostituisci tutto` (con conferma e menzione del backup automatico);
4. se in Unisci ci sono UUID duplicati → piccola tabella per collisione con scelta `Crea copia` / `Sostituisci` / `Mantieni`, applicabile a tutte con un pulsante;
5. import transazionale con barra di avanzamento → esito: *"Importate 3 registrazioni e 2 playlist. Avviare il brano per caricare gli spartiti."*
6. errore (ZIP corrotto, versione futura, checksum non valido) → messaggio esplicito, libreria invariata.

> Tutti i dialoghi devono entrare in 1024×600 con eventuale scorrimento verticale interno; mai finestre più alte dello schermo.

---

## 7. Stati vuoti e di errore

| Stato | Comportamento UI |
|---|---|
| Nessuna registrazione | Sidebar mostra *"Nessun brano. [Crea il primo]"*; scene disabilitate |
| Nessuno spartito | Area spartito: *"Nessuno spartito associato — [Scegli file]"* |
| File spartito mancante/corrotto | Placeholder rosso con nome file e motivo; audio continua |
| Nessun dispositivo audio/MIDI | LED rossi + banner; app utilizzabile per configurare |
| SoundFont non valido | Messaggio inline in Impostazioni; viene mantenuto il SoundFont precedente |
| Modifiche non salvate | Asterisco nel titolo; salvataggio automatico lo rimuove entro 1 s |
| Caricamento PDF/SF2 | Indicatore di progresso non bloccante; operazione annullabile |
| Export/import in corso | Barra di avanzamento non modale; audio e MIDI restano attivi |
| `.scenepack` corrotto o versione futura | Dialogo di errore con motivo; nessuna modifica alla libreria |
| Spartito referenziato ma non incluso | Avviso in anteprima; dopo l'import il placeholder "File mancante" |
| SoundFont non incluso nel pacchetto | Avviso in anteprima; dopo l'import resta attivo il SoundFont locale disponibile |

---

## 8. Accessibilità e validazione

- Tutti i controlli raggiungibili via Tab, attivabili con Invio/Spazio; ordine di tab definito (top bar → sidebar → tab → contenuto → scene).
- Indicatori di stato testuali oltre che colorati (es. `MIDI OK`, `AUDIO ERRORE`).
- Contrasto minimo 4.5:1 per testo normale; focus rectangle sempre visibile.
- Tooltip e `AccessibleName` per ogni controllo tecnico.
- **Criteri di accettazione UI:**
  1. a 1024×600 non compare alcuna barra di scorrimento orizzontale nella finestra principale;
  2. le 16 scene e il pulsante PANIC sono visibili in ogni vista;
  3. ogni azione di F7 è eseguibile senza mouse;
  4. il toggle Stacca/Riaccetta conserva pagina, zoom e fullscreen;
  5. dopo un cambio scena via MIDI non resta alcuna nota attiva e l'evidenziazione è corretta;
  6. in caso di conflitto di binding l'avviso viene mostrato prima dell'esecuzione dell'azione prioritaria;
  7. i comandi Esporta/Importa sono raggiungibili dal menu `File` e da Impostazioni → Libreria;
  8. l'anteprima di import mostra sempre conteggi, dimensione e versione prima di qualsiasi modifica;
  9. durante export/import l'audio continua senza interruzioni e la finestra resta utilizzabile.

---

## 9. Impatto sui vincoli tecnici

- **Qt 5.15.2 LTS** (ultima versione con supporto Windows 7); evitare Qt 6.
- Stile Fusion + Segoe UI; niente High-DPI scaling automatico non supportato su Win7 (impostare `QT_AUTO_SCREEN_SCALE_FACTOR=0`, scaling esplicito a 100%).
- Visualizzatore PDF: QtPdf 5.15 è *technology preview*: se il modulo non è disponibile nella toolchain, usare **PDFium** diretto con un `QScrollArea` custom (la UI resta identica).
- Build MSVC 2019 (v142) con Windows 8.1 SDK impostato per backward compatibility; `_WIN32_WINNT=0x0601`, `WINVER=0x0601`; **non collegare MinCore.lib**.
- Redistribuibile UCRT necessario su Win7; l'installer deve includerlo.
