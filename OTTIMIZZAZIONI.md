# Ottimizzazioni: prestazioni e fluidità

Proposte per rendere Lectio più reattivo sul Kindle 4 / 5ª gen (i.MX508 Cortex-A8 a 800 MHz,
256 MB, eMMC con la partizione utente in FAT32, pannello e-ink 600×800).
Ognuna indica il punto del codice, il guadagno atteso e il rischio.

**Già applicati** (2026-11-29, vedi `CHANGELOG.md`, «Unreleased»): 2.1 (pausa di
`COUNT_IDLE_MS` prima di contare), 3.1 (posizione ogni `POS_SAVE_PAGES` pagine o `POS_SAVE_MS`,
più `reader_flush()` alla chiusura, prima dello screensaver e dell'USB), 3.3 (log aperto una
volta, `log_close()` prima di smontare il drive), la seconda metà di 4.2 (lista riordinata solo
quando cambiano scheda, verso o libri), 4.6 (ultimo libro letto in memoria) e il primo punto di
7 (`usb_online()` al massimo ogni `USB_CHECK_MS`). Provati sul Kindle il 2026-11-29: pagine
più veloci e posizione giusta dopo lo screensaver.

Poi 1.1 e 1.2 (2026-11-29): `refresh.c` tiene una copia di ciò che il pannello mostra e
`disp_update()` aggiorna solo il rettangolo cambiato, con l'onda veloce a 1 bit (righe, menu
della Home) o a grigi se è pieno di immagini (`UPDATE_GRAY_PCT`, griglia delle copertine);
oltre `UPDATE_AREA_MAX_PCT` dello schermo aggiorna tutto. Provato sul Kindle il 2026-11-29:
niente lampeggio spostando la selezione, testo delle righe a posto, nessun errore del driver.

Terzo giro (2026-11-29), provato con la build PC, i test e sul Kindle (indietro, ritorno alla
Libreria e screensaver più veloci; copertine grandi salvate; nessun errore nel log):
- **2.2** tre pagine pronte (precedente, corrente, successiva): andare indietro è immediato come
  avanti; un test e2e controlla che la pagina mostrata fosse già pronta prima del tasto.
- **2.3** dopo il refresh: prima la pagina successiva, poi la posizione, poi la precedente.
- **2.4** margini Standard ↔ Larghi senza riaprire il libro (il margine Stretto cambia il CSS e
  riapre ancora).
- **4.1** le copertine della griglia restano in memoria (tre pagine di griglia).
- **4.3 / 4.4** tornando da un libro si rileggono solo i progressi, in un passaggio per file
  (`lib_apply_progress`, provata con 512 libri); la scansione completa resta per avvio, USB e
  cancellazione.
- **4.7** la copertina a schermo intero (screensaver, spegnimento, Home) si salva in
  `covers/*-full.pgm` la prima volta e poi si usa senza MuPDF.
- **5.1 / 5.3** una sola pixmap MuPDF per lo schermo; il taglio dei titoli lunghi cerca la
  lunghezza a metà invece di un carattere alla volta.
- **6** inversione verso fb0 a 32 bit (resta da fare: scrivere solo le righe cambiate).
- **8** `-O2` per il codice di Lectio (MuPDF era già `-O2`), con `-s`: +100 KB.
- Trovato e corretto un difetto vecchio: cancellando un libro la sua copertina restava nella
  cache, perché il nome si calcolava dopo aver tolto il file.

Quarto giro (2026-11-29), provato con la build PC, i test e sul Kindle:
- **7** i giri di pagina arrivati mentre il pannello era occupato si sommano: un solo refresh,
  sull'ultima pagina; un altro tasto in coda non si perde. Il filtro delle ripetizioni ora usa
  l'ora in cui il tasto è stato premuto (`input_time_ms`, dal kernel), non quella di lettura,
  altrimenti i tasti in coda sembravano ripetizioni e si perdevano.
- **10** `.lectio/library` tiene l'ultima scansione: all'accensione la Home compare subito da
  lì, poi il disco si controlla comunque e la schermata si rifà solo se qualcosa è cambiato.

Quinto giro (2026-11-29), provato con la build PC, i test e sul Kindle (pagine e menu sempre
interi, avvio più rapido, nessun errore nel log):
- **4.5** la scansione prende titolo e autore dall'indice per i file con stesso nome e data,
  senza aprire la loro copertina; se la cache delle copertine si svuota, la griglia le rifà
  quando servono (una volta: un libro senza copertina possibile non si riprova a ogni disegno).
- **6** verso fb0 si scrivono solo le righe cambiate (dopo la prima scrittura completa).
- **5.4** la modalità notte in un passaggio solo; un test controlla che i pixel siano
  identici a quelli dei due passaggi di prima.
- **9** già a posto: i giochi mostrano la mossa del giocatore con «Kindle is thinking…» prima
  che l'IA pensi, e gli scacchi ordinano già le mosse; resterebbe solo un'IA più forte.

**2.6, prima parte: la misura** (2026-11-29). Il log scrive una riga `mem` all'avvio, dopo
l'apertura di un libro e alla sua chiusura:

```
mem book closed: available 165 MB of 249 (free 117, cache 48), lectio 40 MB, peak 60 MB
```

*available* è la memoria libera più la cache del sistema (il kernel 2.6.31 non ha
`MemAvailable`), *lectio* quanto usa ora, *peak* il massimo dall'avvio. Come decidere, dopo
qualche sessione di lettura (EPUB con immagini e un PDF grande):
- se *available* alla chiusura resta sopra ~100 MB, si può portare `MUPDF_STORE` a 64 MB;
- se resta tra 50 e 100 MB, 48 MB;
- sotto 50 MB, lasciare 32 MB.

**2.6, decisione** (2026-11-29): sul Kindle, aprendo e chiudendo un EPUB e un PDF, restano
disponibili ~190 MB e Lectio arriva al massimo a 22 MB. `MUPDF_STORE` passa da 32 a 64 MB:
anche piena, la cache lascia liberi più di 120 MB. Nello stesso giro, la riga «slow turn» dopo
il menu del libro non conta più il tempo passato nel menu (dava 5,8 s per un «Vai a %»).

Restano fuori, perché vanno decisi o misurati sul pannello: **1.4** (flash in modalità notte),
**1.5** (forme d'onda MXCFB), **2.1** con un thread, **2.5** (con tre pagine pronte la cache dei
riquadri PDF serve poco), **4.8** nella forma completa (copertine nuove preparate in pausa).

Sesto giro (2026-12-01), le piccole; provato con la build PC, i test unitari ed e2e e la
build ARM, poi installato sul Kindle 4 NT (misure sotto):
- **7** le frecce del 5-way si ripetono ogni 140 ms (`KEY_REPEAT_NAV_MS`), i tasti pagina
  restano a 180 ms (`KEY_REPEAT_MS`): la regola è per tasto, non per schermata, così vale
  anche nei giochi e nella scelta dei link.
- **Come misurare, punto 1**: `TIMED("nome", istruzione)` in `lectio.h`. Con
  `.lectio/profile` sul disco (letto all'avvio e a ogni nuova scansione, quindi anche dopo
  l'USB) il log scrive `time nome: N ms` per `prepare`, `prepare next/prev`, `count_step`,
  `save_position`, `lib_scan`, `lib_sorted`, `lib_draw_grid`, `cover_make`; e per ogni
  refresh (`eink.c`) una riga `time eink full|page|area fast|area gray: copy N ms (R rows),
  ioctl M ms, after K ms`: la copia verso fb0, l'ioctl e il tempo dall'ioctl precedente (non
  il refresh del pannello, che continua dopo). Le misure qui sotto, prima di questa
  divisione, hanno `disp_flush` = copia + ioctl.
- **8, `-flto`**: con zig 0.13 il binario esce identico byte per byte, con o senza; un
  guadagno vero vorrebbe anche MuPDF ricompilato con LTO, e il binario (13 MB) è fatto
  soprattutto di font. Lasciato.
- **8, font di MuPDF**: lasciati. `TOFU_NOTO` toglie anche Noto Sans Symbols2 (i pezzi degli
  scacchi diventerebbero lettere) e il Noto Serif usato per greco e cirillico; `TOFU_SIL`
  toglie Charis SIL, il font del testo degli EPUB.
- Restano **5.5** (guadagno ~1 ms, solo se si tocca già `show()`) e un'IA degli scacchi più
  forte (tabella di trasposizione: non è un lavoro piccolo).

**Prime misure sul Kindle** (2026-12-01, Kindle 4 NT, build del sesto giro installata con
`DO_INSTALL`: `flash.log` «install done», nessun rifiuto di `guard()`, nessun errore nel
log). Una sessione con `.lectio/profile`: avvio, un EPUB aperto, ~18 pagine avanti e
indietro, ritorno alla Libreria e giro nella griglia delle copertine. Tempi in ms:

| Passaggio | Tempo | Note |
|---|---|---|
| `prepare` (apertura del libro) | 403 | una volta, la prima pagina |
| `prepare next` | 8–120, media ~55 (11 volte) | dopo il refresh, mentre si legge: non si aspetta |
| `prepare prev` | 7–70, media ~33 (7 volte) | idem |
| `disp_flush` (pagina) | ~60 o ~122, quasi mai in mezzo | quasi tutto ioctl: le righe copiate sono poche |
| `disp_flush full` | 19–126 | |
| `save_position` | 0–2 | la scrittura ogni 10 pagine (3.1) basta |
| `lib_scan` | 36 | avvio, libreria di pochi libri |
| `lib_sorted` | 2–3 | |
| `lib_draw_grid` | 419 la prima volta; 25–204 su una pagina nuova; 5–7 con le copertine in memoria | 4.1 funziona |

`count_step` non compare: le pagine del libro erano già contate in `.lectio/pages`.
Nessuna riga `slow turn`.

Cosa se ne ricava:
- girare pagina costa soprattutto l'ioctl del refresh (~120 ms); la pagina successiva è già
  pronta. I due valori ~60 / ~122 fanno pensare che l'ioctl aspetti la fine
  dell'aggiornamento precedente: prossimo passo, misurare a parte `put_rows` e l'ioctl in
  `eink.c` prima di toccare le forme d'onda (**1.5**; righe `time eink`, sopra);
- la griglia è lenta solo leggendo le copertine dal disco la prima volta (419 ms);
- da ripetere con un libro mai aperto (per `count_step`), con un PDF e con una libreria grande.

**Seconda misura: copia e ioctl separate** (2026-12-01, stesso Kindle, righe `time eink`).
Pagine girate con calma (una ogni 3–4 s) e poi di fila (una ogni 0,3–0,5 s), poi la griglia:

| Refresh | Dopo una pausa (3–4 s) | Di fila (0,3–0,5 s) |
|---|---|---|
| pagina, ~630 righe | copia 33 ms, ioctl 93 ms (a volte 162) | copia 18–24 ms, ioctl 44–68 ms |
| completo | copia 30–37 ms, ioctl 90 ms | all'avvio e all'apertura: copia 5 ms (800 righe), ioctl 12–16 ms |
| riquadro grigio, 209 righe (una copertina) | — | copia 3–6 ms, ioctl 65–67 ms |
| riquadro grigio, 418 righe (due copertine) | — | copia 10–12 ms, ioctl 195–204 ms |
| riquadro veloce 1 bit, 88–209 righe | ioctl 64–80 ms | |

Cosa se ne ricava:
- l'ioctl **non** aspetta l'aggiornamento precedente: è lungo proprio dopo una pausa di secondi;
- lo stesso lavoro costa circa il **doppio dopo una pausa** (copia 33 contro 18 ms, ioctl 93
  contro 45 ms), e all'avvio, con la CPU già al massimo, una copia di 800 righe prende 5 ms.
  È quasi certamente il governatore `ondemand` (rc.local, 1b): in pausa la CPU scende alla
  frequenza minima e non risale in tempo per un lavoro di ~100 ms. Girare una pagina dopo una
  pausa, il caso normale della lettura, è quindi il più lento;
- nei riquadri a grigi l'ioctl cresce con l'area (65 ms per una copertina, ~200 per due):
  il lavoro è del driver.

Prossimo passo proposto: al tasto premuto portare la CPU al massimo (`scaling_min_freq` =
`scaling_max_freq`) e lasciarla scendere dopo ~1 s senza tasti; misurare di nuovo copia e
ioctl dopo una pausa, e il consumo (righe `battery`). In alternativa, regolare `ondemand`
(`sampling_rate`, `up_threshold`) in rc.local.

**Terza misura: CPU al massimo a ogni tasto** (2026-12-01, `cpuboost.c`, stesso Kindle). Il
log conferma `cpufreq: ondemand, 160000-800000 kHz` e il boost si accende al tasto e si spegne
dopo 1 s. **Nessun effetto**: con il boost acceso le pagine costano ancora copia 33 ms + ioctl
93 ms (11 pagine su 13 dopo una pausa, e 6 su 7 anche girandole a 1 s l'una dall'altra, con il
boost sempre acceso). I tempi cadono su tre gradini, gli stessi con e senza boost:

| Gradino | Copia (~630 righe) | ioctl pagina | Quando |
|---|---|---|---|
| veloce | 5–6 ms | 15–23 ms | avvio, apertura del libro, qualche pagina isolata |
| medio | 18 ms | 45–64 ms | pagine di fila, ogni tanto |
| lento | 33 ms | 93 ms (a volte 105–162) | quasi sempre |

Il rapporto tra i gradini (~1 : 3,5 : 6) è quello di un orologio che cambia, ma non quello della
CPU che il boost tiene al massimo. Le ipotesi rimaste: la scrittura di `scaling_min_freq` non
cambia davvero la frequenza, oppure a rallentare è la **memoria** (lo scaling del bus e della
DDR dell'i.MX50 a riposo), e sia la copia verso fb0 sia l'ioctl del driver dipendono dalla
memoria più che dalla CPU. Per distinguerle serve leggere `scaling_cur_freq` (e, se esiste, lo
stato del bus) nella riga `time eink`.

**Quarta misura: la frequenza vera** (2026-12-01, `cpu A/B kHz` nelle righe `time eink`, letta
da `cpuinfo_cur_freq` prima e dopo il refresh). La risposta è netta: **il gradino lento è la CPU
a 160 MHz, quello veloce la CPU a 800 MHz** (copia 5 ms + ioctl 15 ms), anche con il boost acceso,
che quindi non arriva all'orologio. Il Kindle ha `busfreq.0` e `mxc_dvfs_core.0`; la riga
`dvfs_core enable` legge -1 perché il file risponde con una frase, non con un numero.

Spiegazione più probabile: `rc.local` (1b) accende il **DVFS hardware del core**, e finché è
attivo il driver cpufreq di Freescale ignora le richieste del governatore (anche il minimo
alzato dal boost); il DVFS tiene la CPU a 160 MHz con poco carico e la alza solo durante il
lavoro, troppo tardi per un refresh. Prova successiva, senza reinstallare: `.lectio/nodvfs`
spegne il DVFS del core al rientro dall'USB, e restano `ondemand` più il boost.

**Quinta misura: DVFS del core spento** (2026-12-01, `.lectio/nodvfs`, `ondemand` + boost).
Confermato: la CPU è a 800 MHz in **tutti** i refresh, e i tempi scendono di 4–6 volte:

| Passaggio | DVFS acceso | DVFS spento |
|---|---|---|
| pagina dopo una pausa (copia + ioctl) | 33 + 94 ms | 5–6 + 14–15 ms |
| pagine di fila | 18–33 + 45–94 ms | 6 + 15 ms |
| una copertina nella griglia (ioctl) | 65–67 ms | 24–25 ms |
| due copertine (ioctl) | 195–200 ms | 69–71 ms |
| disegno della griglia (media) | 40 ms | 6 ms |
| apertura del libro (`prepare`) | 367 ms | 76 ms |
| pagina successiva (`prepare next`, media) | 37 ms | 36 ms (dopo il refresh, mentre si legge) |

**Decisione** (2026-12-01): `rc.local` spegne il DVFS del core (`echo 0`) invece di
accenderlo; l'interruttore `.lectio/nodvfs` della prova è tolto, il boost resta. Con
`.lectio/profile` il log scrive ancora una riga `power: dvfs_core "…"` con lo stato e la
frequenza, e `cpu A/B kHz` in ogni riga `time eink`.

Resta da vedere il consumo: il DVFS del core serve a risparmiare. Con `ondemand` la CPU
dovrebbe comunque scendere a 160 MHz a riposo (e la sospensione non cambia), ma va
controllato con una lettura lunga.

**4.8, versione scelta** (2026-11-29): durante «Preparo le copertine» Indietro («Più tardi»)
ferma la preparazione dopo il libro in corso. I libri rimasti si vedono con il nome del file
(grigio nella griglia) e l'indice li segna senza titolo, così la scansione seguente (avvio o
USB) li riprende.

Su un e-ink la «fluidità» dipende soprattutto da tre cose, in quest'ordine:

1. **quanta parte del pannello si aggiorna, e con quale forma d'onda** (un aggiornamento a
   16 grigi di tutto lo schermo costa ~400–500 ms, uno a 1 bit su un rettangolo ~120–250 ms);
2. **quanto si aspetta prima di poter ridisegnare** (scritture su FAT con `fsync`, file riletti,
   capitoli impaginati mentre l'utente preme un tasto);
3. **il tempo CPU per comporre lo schermo** (MuPDF, testo, copie di buffer).

I tempi qui sotto sono stime da verificare sul dispositivo (vedi [Come misurare](#come-misurare)).

---

## Priorità in breve

| # | Intervento | Dove | Guadagno atteso | Sforzo | Rischio |
|---|---|---|---|---|---|
| 1 | ✅ Aggiornare solo le righe cambiate nei menu e nelle liste | `browse.c`, `gfx.c` | spostare la selezione: da ~450 ms a ~150 ms | medio | basso |
| 2 | ✅ Non impaginare capitoli mentre un tasto è in attesa | `reader.c:1058` | niente blocchi di 0,5–3 s sui libri lunghi | basso | basso |
| 3 | ✅ Salvare la posizione senza `fsync` a ogni pagina | `reader.c:1047`, `pos.c:46` | −30/−150 ms a ogni pagina girata | basso | basso |
| 4 | ✅ Tenere in memoria copertine, posizioni e stato della libreria | `library.c`, `browse.c` | ritorno dal libro e scorrimento della griglia molto più veloci | medio | basso |
| 5 | ✅ Pre-renderizzare anche la pagina precedente | `reader.c:1049` | girare indietro immediato come in avanti | basso | basso (memoria) |
| 6 | ✅ (inversione veloce) Scrivere su fb0 solo le righe sporche, inversione veloce | `eink.c:46` | −5/−15 ms per refresh, meno banda | basso | basso |
| 7 | ✅ Flag di compilazione `-O2` (o `-O2` sui file caldi) e NEON | `Makefile:39` | 10–30 % sul disegno del testo e degli effetti | basso | basso |
| 8 | ✅ Riutilizzare pixmap e device di MuPDF per il testo | `gfx.c:55` | −1/−3 ms per stringa, molte stringhe per schermata | basso | basso |
| 9 | ✅ `logmsg` senza `stat` + `fopen` a ogni riga | `main.c:26` | evita scritture FAT nei percorsi caldi | basso | basso |
| 10 | Modalità notte senza flash completo a ogni pagina | `reader.c:1039` | pagine notturne da ~1 s a ~300 ms | medio | medio (ghosting) |

---

## 1. Refresh dello schermo (il guadagno più grande)

### 1.1 Liste, Home e menu: aggiornare solo ciò che cambia
Oggi Home ([browse.c:200–240](src/browse.c:200)) e Libreria ([browse.c:376–403](src/browse.c:376))
a **ogni pressione di freccia** ridisegnano tutto lo schermo e chiamano `disp_flush(0)`, cioè un
aggiornamento parziale a 16 grigi di 600×800. I popup fanno già meglio: dopo il primo disegno
usano `disp_area()` solo sul riquadro ([gfx.c, `menu_run_w`](src/gfx.c)).

Proposta:
- tenere `old_sel` e, quando cambia solo la selezione nella stessa pagina, ridisegnare le due
  righe (o le due copertine) e chiamare `disp_area()` sull'unione dei due rettangoli;
- `full`/`disp_flush(0)` resta per cambio pagina, cambio scheda e ritorno da un'altra schermata;
- attenzione: `disp_area` usa `FX_UPDATE_FAST` (1 bit). Va bene per le righe bianco/nero; sulle
  copertine grigie della griglia serve invece un aggiornamento parziale **a grigi limitato al
  rettangolo** (aggiungere `disp_area_gray()` con `which_fx = FX_UPDATE_PARTIAL`).

### 1.2 Il cuore: un tracciamento del «rettangolo sporco»
Aggiungere a `gfx.c` un rettangolo `dirty` che ogni `gfx_fill/gfx_blit/draw_text` allarga, e una
`disp_commit(mode)` che aggiorna solo quel rettangolo e lo azzera. Così ogni schermata ottiene il
refresh minimo senza calcolare a mano le coordinate, e i punti 1.1 e 6 diventano naturali.

### 1.3 Barra di stato del lettore
Il conteggio delle pagine già aggiorna solo la barra con `disp_area` ([reader.c:1062](src/reader.c:1062)).
Lo stesso si può fare per l'orologio/«tempo rimasto» se in futuro si aggiornano da soli.

### 1.4 Modalità notte
Con la notte attiva `every = 1` ([reader.c:1039](src/reader.c:1039)): ogni pagina fa un flash
completo (~1 s con lampeggio nero). Alternative da provare sul dispositivo:
- flash completo ogni 2–3 pagine invece che a ogni pagina, con un parziale tra l'uno e l'altro;
- un'opzione separata «Refresh in notte» nelle impostazioni, che parte da 1 ma si può alzare.

### 1.5 Forme d'onda
Il driver Lab126 (`einkfb`) offre solo `PARTIAL`, `FULL` e `FAST`. Se sul 5ª gen funziona anche
l'ioctl `MXCFB_SEND_UPDATE` (NOTES.md: «eink.c tries the Lab126 struct…»), si potrebbero usare
`A2`/`DU` per i cursori e la selezione nei giochi e nei menu (~120 ms) e `GC16` solo per le
pagine. Da verificare: è il cambiamento con più rischio di questa sezione.

---

## 2. Lettore

### 2.1 Il conteggio delle pagine non deve bloccare i tasti
Mentre non tutti i capitoli sono contati, il ciclo chiama `input_next(0)` e poi `count_step()`
([reader.c:1058–1066](src/reader.c:1058)). `fz_count_chapter_pages` impagina **un capitolo intero**:
su un capitolo lungo può richiedere secondi, e il tasto premuto in quel momento aspetta.

Proposta (in ordine di semplicità):
- contare solo dopo che l'utente è fermo da un po' (es. `input_next(300)` la prima volta dopo
  un refresh, poi 0), così il giro di pagina subito dopo un altro non trova un conteggio in corso;
- non contare se la pagina successiva non è ancora pronta (`ahead.pm == NULL`): prima la
  prossima pagina, poi i conteggi;
- in prospettiva: un thread di conteggio con un secondo `fz_context` clonato
  (`fz_clone_context` + lock) e un **documento separato**, perché un `fz_document` non si usa da
  due thread insieme. È più lavoro, ma elimina del tutto il blocco.

### 2.2 Pre-render della pagina precedente
Oggi si prepara solo la pagina successiva ([reader.c:1049–1055](src/reader.c:1049)); indietro si
recupera solo la pagina appena lasciata. Due pressioni di «indietro» di fila rendono la seconda
lenta. Con un terzo slot `behind` (circa 480 KB per pagina in grigio) anche il ritorno è
istantaneo. Per i PDF a pezzi il guadagno è ancora maggiore.

### 2.3 Prima la pagina, poi il resto
Dopo `disp_flush()` il ciclo salva la posizione e poi prepara la pagina successiva. L'ordine
giusto è: refresh → preparare `ahead` → salvare la posizione (vedi 3.1). Il refresh e-ink
continua da solo dopo l'ioctl, quindi il lavoro CPU successivo si sovrappone all'animazione
del pannello.

### 2.4 Impaginazione dopo un cambio di testo
`relayout(loc, 1)` chiude e riapre il libro per ogni cambio di carattere, margini o interlinea
([reader.c:691](src/reader.c:691)). Si può riaprire solo quando cambia il CSS (carattere,
allineamento, interlinea, stile del libro) e usare `fz_layout_document` per dimensione e
margini medi/larghi. Il margine «stretto» oggi forza la riapertura per il CSS: lo si può
sostituire con un margine di pagina passato al layout.

### 2.5 PDF
- `content_box()` costruisce sia un bbox device sia una `fz_stext_page` per ogni pagina
  ([reader.c:482](src/reader.c:482)): l'estrazione del testo è costosa. Calcolare il box
  una volta e tenerlo in cache per pagina (molti PDF hanno lo stesso riquadro su tutte le
  pagine): una tabella `pagina → rettangolo` nel file delle pagine.
- Renderizzare solo il rettangolo visibile invece della pagina intera scalata: passare a
  `fz_new_pixmap_with_bbox` + `fz_run_display_list` con il clip del pezzo mostrato.

### 2.6 Cache di MuPDF
`MUPDF_STORE` è 32 MB ([config.h](config.h)). Con 256 MB e nessun altro processo si può salire
a 48–64 MB: più glifi, immagini e font restano decodificati tra una pagina e l'altra. Va
controllato `MemAvailable` sul dispositivo con un EPUB pieno di immagini prima di cambiarlo.

---

## 3. Scritture sul disco (FAT su eMMC)

### 3.1 Posizione a ogni pagina
`save_position()` a ogni giro ([reader.c:1047](src/reader.c:1047)) chiama `rec_put`
([pos.c:46](src/pos.c:46)): legge tutto `pos`, lo riscrive in un file temporaneo, `fsync`,
`rename`. Su FAT ogni `fsync` aggiorna anche FAT e directory: decine o centinaia di ms, e
consuma l'eMMC.

Proposta:
- tenere la posizione in memoria e scriverla **quando si esce dal libro, prima dello
  screensaver/spegnimento, al collegamento USB e al massimo ogni N pagine o 30 s**;
- in alternativa, `fsync` solo su quelle occasioni e una scrittura senza `fsync` nelle altre
  (il `rename` atomico protegge comunque dal file a metà).

Stesso discorso per `speed_save`, `settings_save` (già raro) e `marks_save` (raro: va bene).

### 3.2 Un solo `sync` prima dei momenti critici
`sleep_now()`, `power_off()` e `usb_export()` fanno già `sync()`: basta assicurarsi che la
posizione in memoria sia scritta prima di quei punti.

### 3.3 Log
`logmsg()` ([main.c:26](src/main.c:26)) fa `stat` + `fopen("a")` + `fclose` a ogni riga, sulla FAT.
Proposta: un `FILE *` aperto una volta in append con buffer di riga, il controllo della
dimensione ogni 100 righe, e `fflush` al momento dello screensaver e dello spegnimento.
Evita anche che un «slow turn» renda più lento il giro successivo.

---

## 4. Libreria e Home

### 4.1 Copertine in memoria
`lib_draw_grid()` legge 9 file `.pgm` dalla FAT **a ogni ridisegno**, quindi a ogni freccia
([library.c:606](src/library.c:606)). Una piccola cache LRU in RAM (es. 27 copertine = la pagina
corrente e le due vicine, ~1,3 MB con celle 176×~200) rende lo spostamento solo un `memcpy`.
Si può riempire la pagina successiva mentre l'utente guarda quella corrente.

### 4.2 Ordinare indici, non strutture
`lib_sorted()` copia tutti i `struct book` (≈530 byte l'uno, fino a 512 libri = ~270 KB) e poi
`qsort` li sposta ([library.c:419](src/library.c:419)); `library_run` lo fa **a ogni tasto**
([browse.c:376](src/browse.c:376)), insieme a `build_groups`. Proposta:
- ordinare un array di `int` (indici in `all[]`) o di puntatori;
- rifare l'ordinamento e i gruppi solo quando cambiano scheda, verso o elenco dei libri.

### 4.3 Ritorno dal libro senza riscansione completa
`open_book()` chiama `browse_rescan()` ([browse.c:55](src/browse.c:55)), che rifà `stat` di tutto
il drive, apre il `.pgm` di ogni libro per titolo e autore e rilegge i file di stato. Dopo aver
letto un libro cambiano solo la sua percentuale e l'ordine «Recenti»: basta aggiornare quel
record in `all[]`. La scansione completa resta per l'avvio, il ritorno dall'USB e la
cancellazione.

### 4.4 `read_progress` quadratica
[library.c:373](src/library.c:373) apre `FINISHED_FILE` una volta **per libro** (`rec_get` dentro
il ciclo) e `POS_FILE` una volta per libro letto, con un doppio ciclo `n × m` di `strcmp`.
Con 500 libri sono centinaia di aperture di file sulla FAT. Proposta: leggere ognuno dei due
file **una volta**, metterne le righe in una tabella (hash o array ordinato con `bsearch`) e
fare un solo passaggio sui libri.

### 4.5 Titolo e autore senza aprire il `.pgm`
`scan_dir` apre il file di copertina di ogni libro solo per l'intestazione con titolo e autore.
Un indice unico `covers/index` («nome-cache<TAB>titolo<TAB>autore») si legge con un solo `open`.

### 4.6 `lib_last_read()` a ogni tasto in Home
[browse.c:200](src/browse.c:200) rilegge tutto `pos` a ogni freccia. Il valore cambia solo quando
si apre un libro: va tenuto in una variabile aggiornata da `browse_rescan`/`open_book`.

### 4.7 Copertina dello screensaver e dello spegnimento
`lib_cover()` apre il libro con MuPDF e lo impagina a ogni screensaver e spegnimento. La
copertina a schermo intero si può salvare una volta in `covers/` (come le miniature) o
riutilizzare `tile_px` di Home quando il libro è lo stesso.

### 4.8 Preparazione delle copertine
`lib_scan` genera le copertine mancanti tutte subito, con la barra di avanzamento. Con molti
libri nuovi conviene mostrare subito la libreria con un riquadro grigio e il titolo dal nome
del file, e generare le copertine in pausa (quando non arrivano tasti), aggiornando solo la
cella che cambia.

---

## 5. Disegno e testo

### 5.1 `draw_text` crea e distrugge pixmap e device a ogni stringa
[gfx.c:55](src/gfx.c:55): ogni chiamata fa `fz_new_pixmap_with_data` + `fz_new_draw_device` +
`fz_new_text`. Una schermata di libreria ha 30–60 stringhe. Proposta: una pixmap che avvolge
`screen` creata una volta in `gfx_init`, e un draw device per schermata (aperto al primo testo,
chiuso prima di `disp_flush`), oppure almeno il device limitato al rettangolo della stringa
(`fz_new_draw_device_with_bbox`) per non far lavorare il rasterizzatore su tutto lo schermo.

### 5.2 Larghezze del testo
`text_w()` passa ogni carattere per `fz_encode_character` + `fz_advance_glyph`. Una tabella
`advance[256]` per i caratteri latini (per carattere normale e grassetto) calcolata all'avvio
evita le chiamate a MuPDF quasi sempre.

### 5.3 `text_fit` taglia un carattere alla volta
[gfx.c:98](src/gfx.c:98) ricalcola la larghezza dell'intera stringa per ogni carattere tolto: costo
quadratico con i titoli lunghi. Con le larghezze cumulative (5.2) il punto di taglio si trova in
un solo passaggio, o con una ricerca binaria.

### 5.4 Cicli pixel per pixel
- `gfx_invert` e `night()` lavorano un byte alla volta: con `uint32_t` (`~v`) o NEON sono 4–16 volte
  più veloci. `night()` può fondere inversione, dilatazione e LUT in un solo passaggio.
- `gfx_round` ricalcola l'arco per ogni riga con un ciclo `while`: precalcolare l'inset per raggio
  (i raggi usati sono pochi: 6, 7, 8, 12, 16, 18, 20) in una piccola tabella.
- `gfx_dither` scrive pixel per pixel: si può riempire una riga modello e copiarla con `memcpy`.

### 5.5 Rendering diretto nella pagina del lettore
Il lettore renderizza la pagina in una pixmap e poi la copia in `screen`. È necessario per il
pre-render, ma si può evitare la seconda copia rendendo `show()` uno scambio di puntatori se
`screen` diventa un puntatore a uno dei buffer di pagina (barra di stato e orecchia disegnate
sopra). Guadagno piccolo (~1 ms), da fare solo se si tocca già quella parte.

---

## 6. Uscita verso il framebuffer

[eink.c:46](src/eink.c:46) `put_rows` inverte i pixel uno alla volta (`FB_INVERT` è 1) e scrive
sempre tutte le 800 righe in `disp_flush`.

- Inversione a 32 bit (`*d++ = ~*s++` su `uint32_t`, la riga è 600 byte = 150 parole) o NEON.
- Tenere una copia di ciò che è già in fb0 e scrivere con `pwrite` solo le righe cambiate:
  una pagina di testo cambia quasi tutte le righe, ma menu, Home e giochi no.
- In alternativa disegnare direttamente in «0 = bianco» e saltare l'inversione: tocca tutto
  `gfx.c` e MuPDF (che produce 0 = nero), quindi è meno conveniente.

---

## 7. Input e attese

- `usb_online()` apre un file sysfs a ogni giro dei cicli di attesa; nel lettore, mentre si
  contano le pagine, il ciclo gira senza pausa e lo legge di continuo
  ([reader.c:1060](src/reader.c:1060)). Basta controllarlo al massimo una volta al secondo
  (timestamp dell'ultima lettura), oppure ascoltare l'uevent USB sullo stesso socket netlink
  già aperto per il tasto di accensione ([input.c](src/input.c)).
- `KEY_REPEAT_MS` 180 ([config.h](config.h)) scarta le ripetizioni troppo vicine dello stesso
  tasto. Con i refresh più veloci del punto 1 si può provare 120–150 ms nei menu, così tenere
  premuta una freccia scorre più rapido; nel lettore conviene restare a 180+.
- Accumulo dei tasti: se l'utente preme due volte «avanti» durante un refresh, oggi si
  ridisegna la pagina intermedia. Leggere tutti gli eventi in coda prima di disegnare e saltare
  direttamente alla pagina finale (solo un refresh) rende la navigazione rapida molto più fluida.

---

## 8. Compilazione

- `CFLAGS` usa `-Os` ([Makefile:39](Makefile:39)). Il binario è statico e c'è spazio sulla
  rootfs: `-O2` (o `-O2` solo su `gfx.c`, `eink.c`, `reader.c`, giochi) accelera i cicli sui pixel
  e le IA di dama e scacchi. Misurare la dimensione di `build/lectio` prima e dopo.
- Verificare che zig generi codice NEON: `-mcpu=cortex_a8` di solito basta per
  `musleabihf`, ma conviene controllare con `zig cc ... -### ` o disassemblando un ciclo.
- `-flto` su Lectio + `libmupdf.a`: riduce dimensione e chiamate tra moduli. Da provare solo
  se la build resta riproducibile con zig 0.13.
- MuPDF: costruito con `build=release` (già `-O2`). Si possono escludere i font CJK e le
  risorse non usate (`XCFLAGS` ha già `-DTOFU_CJK`; aggiungere `-DTOFU_NOTO -DTOFU_SIL` lasciando
  il simbolo per gli scacchi) per un binario più piccolo che si carica prima all'avvio.

---

## 9. Giochi

- I limiti di tempo delle IA sono 1,5 s (dama) e 3 s (scacchi) ([config.h](config.h)). Con `-O2`
  la stessa profondità arriva prima, quindi si può lasciare il tempo e guadagnare forza, oppure
  abbassarlo per una risposta più svelta ai livelli facili.
- Mostrare subito la mossa del giocatore con un `disp_area` a 1 bit, **poi** far pensare l'IA:
  verificare che sia già così in [games.c:534](src/games.c:534) e [games.c:787](src/games.c:787).
- Una tabella di trasposizione e l'ordinamento delle mosse (catture prima, mossa killer) negli
  scacchi aumentano la profondità raggiunta a parità di tempo.

---

## 10. Avvio

- `sys_init` lancia `mdev -s` due volte e `rc.local` con `insmod` in sequenza: misurare con
  timestamp nel log quanto prende ogni passo.
- Mostrare subito una schermata (l'ultima Home salvata come immagine in `.lectio/`, o il logo)
  prima di `browse_rescan()`, così l'utente vede qualcosa mentre si scansiona il drive.
- La scansione completa all'avvio si può rimandare usando un indice salvato
  (`.lectio/library`) e confrontando solo `mtime` delle cartelle.

---

## Come misurare

Prima di cambiare qualcosa conviene avere numeri dal dispositivo, non dal simulatore:

1. **Tempi nel log**: esiste già «slow turn» oltre 400 ms ([reader.c:1045](src/reader.c:1045)).
   Aggiungere una macro `TIMED("nome", espressione)` che scrive nel log solo con
   `.lectio/profile` presente, attorno a: `prepare`, `count_step`, `save_position`,
   `disp_flush`, `lib_scan`, `lib_draw_grid`, `lib_sorted`, `cover_make`.
2. **Tempo del refresh**: misurare il ritorno dell'ioctl non basta (il pannello continua dopo).
   Se il driver ha `FBIO_EINK_GET_UPDATE_COMPLETE` (o `MXCFB_WAIT_FOR_UPDATE_COMPLETE`),
   usarlo solo in modalità profilo.
3. **Banco di prova fisso**: un EPUB lungo (es. *Guerra e pace* di Standard Ebooks), un PDF
   scansionato e una libreria di 300 file finti; registrare per ogni modifica il tempo medio
   di 50 pagine avanti, 50 indietro, apertura libro, ritorno alla libreria.
4. **Simulatore** (`make run-sim`): utile per i tempi CPU relativi e per controllare che i
   rettangoli aggiornati siano giusti (si può far lampeggiare in rosso il rettangolo
   `disp_area` in `sim.c`), non per i tempi assoluti.
5. **Test**: le modifiche a `pos.c` (scrittura ritardata) e a `library.c` (lettura unica dei file
   di stato) vanno coperte in `tests/pos_test.c`; la logica separabile (cache LRU delle
   copertine, larghezze cumulative per il taglio) merita file propri senza MuPDF, provati allo
   stesso modo.

## Ordine consigliato

1. Misure (sezione precedente), così ogni passo ha un prima e un dopo.
2. Punti a basso rischio e alto effetto: **2.1, 3.1, 3.3, 4.2, 4.6, 7 (usb_online)**.
3. Refresh mirati: **1.2 → 1.1**, poi **4.1** (copertine in RAM) per la griglia.
4. **2.2, 4.3, 4.4, 5.1–5.3, 6, 8**.
5. Da provare con attenzione sul pannello: **1.4, 1.5, 2.1 con thread** (2.6 fatto: 64 MB).
