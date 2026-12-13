# dlph — l'host Download Play di 3DS Link Delivery

Copia **senza modifiche** di `DlpLink/host/` (DlpLink 1.4.2, copiata il 2026-10-21; `dlph.c` ripreso lo stesso giorno dopo la correzione della parte DlpLink: offsets delle sezioni del CIA in 64 bit e controllati contro la dimensione del file, e rifiuto della variante emulatore del figlio, NCCH NoCrypto): `dlph.c`, `dlph.h`, `dlph_wire.c`, `dlph_wire.h`. La libreria fa da host
Download Play su nwm::UDS grezzo (libctru): una console con il solo Download Play di sistema (e Luma3DS) elenca «3DS Link», lo scarica da qui, lo installa e lo
avvia da sola. Le regole del protocollo, la storia e le prove su hardware sono nella parte DlpLink (`DlpLink/docs/3DSLINK-DELIVERY.md`,
`DlpLink/docs/DLP-HOST.md`, `DlpLink/test/`); qui c'è solo ciò che serve a costruirla e a usarla.

**Regola:** questi quattro file non si toccano da questa parte. Se serve una modifica si scrive alla parte DlpLink (che cosa e perché) e si riprende la
copia: `cp DlpLink/host/dlph*.[ch] ConfigApp/dlph/` e poi `cd ConfigApp/dlph && md5sum dlph.c dlph.h dlph_wire.c dlph_wire.h > MANIFEST.md5`.
`Tests/dlph_vendor_check.sh` (chiamato da `Tests/policy_check.sh`) controlla che i file siano quelli di `MANIFEST.md5`, che la cartella non contenga altro
(oltre a questo file) e, quando `../DlpLink/host` esiste, avverte se la libreria originale è andata avanti.

**Come si usa nell'app** (`ConfigApp/source/pages_dlp.cpp`): la pagina «3DS Link Delivery» tiene un thread radio (`dlph_open` → `dlph_start` → `dlph_poll`
a 100 Hz → `dlph_stop` → `dlph_close`, tutto dallo stesso thread) e legge dalla pagina `dlph_get_stats` e `dlph_history`; `dlph_request_kick` è il tasto «Send
away». La rete locale è `delivery::Wireless` (il chiamante possiede `udsInit`/`udsExit`), il log passa dal log del modulo di consegna (`dl_log_*`), sonno e
HOME dai suoi aiuti di energia (`dl_power_*`). Il pacchetto che si consegna è `<cartella dati>/dlp/child.cia` (`Paths::dlp_child`).

Impostazioni usate: stanza da 2 (`max_nodes = 2`, `persistent = false`: la stanza si rifà dopo ogni console), `gap_us = 3000` (misurato: ~10 s per 2,65 MB; 0 è
più lento), `lang = 0xFF` (lingua della console).

**Dalla 3DS Link 1.0.3:** la libreria non porta più l'IV del checksum: lo dà il chiamante in `dlph_cfg.iv` (l'app lo prende da `titleshare_host/builtin_keys.h`, `bk_get(BK_DLP_CHECKSUM_IV, cfg.iv)`: il valore che Azahar porta come `dlpChecksumModIv`). Con l'IV a zero `dlph_open` rifiuta e lo dice nel log. Per il resto la copia resta quella di `DlpLink/host/`.

**Dalla 3DS Link 1.1.5:** `dlph.c` ripreso dopo la correzione della stanza persistente: `foreign_at` è l'istante in cui un nodo estraneo si risonda (prima
era l'istante in cui era stato segnato, e con l'ora futura che l'espulsione vi mette la sottrazione senza segno andava sotto zero: se l'espulsione non era
immediata, la console mandata via tornava candidata al poll dopo). L'app usa la stanza da 2 e non ne era toccata; il caso è nel banco `DlpLink/host/tests`.
Ripreso ancora, sempre nella 1.1.5, dopo la correzione della stanza tolta dal sistema: se lo stato della rete non dice più «host» (6, con il bit 0
della maschera) per 1 s di fila, o non si riesce a leggerlo, la stanza è data per persa (interruttore del wireless, sonno: 11 e poi 3). Prima la libreria
non se ne accorgeva: a stanza vuota la schermata restava su «Room open» e la stanza non si rifaceva più. Ora la console dentro, se c'era, è persa, la rete
si chiude anche da questa parte, la schermata dice che la stanza si sta rifacendo e la strada di sempre la rifà ogni 2 s. Il caso è nel banco
`DlpLink/host/tests` (con uno stato di passaggio di 300 ms che non deve rifare niente).
Ripreso ancora, sempre nella 1.1.5, per il wireless che non tornava su una Old 3DS (prova del 4/12): un servizio fermato dal sistema (stato 11, 0xC9411002) torna solo chiuso e riaperto (`udsExit` / `udsInit`), che è lavoro del chiamante, e un `udsCreateNetwork` fallito lasciava occupato il posto del bind (dopo quindici, `-1` per sempre). Ora la libreria restituisce il posto di un tentativo fallito e, se il chiamante dà `dlph_cfg.radio_ready`, prima di ogni nuovo tentativo gli chiede se il wireless è pronto, passandogli il risultato del tentativo fallito; l'app risponde con `dl_radio_ready` (il recupero unico di `titleshare_host/radio.c`). I casi sono nel banco `DlpLink/host/tests`.
