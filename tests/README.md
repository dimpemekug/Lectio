# Test di Lectio

Tre livelli, tutti sul Mac o sul PC, senza Kindle e senza libri veri:

| Livello | Cosa prova | Comando | Tempo |
|---|---|---|---|
| **Unitari** (`unit/`) | le regole senza MuPDF: posizioni, impostazioni, giochi, libreria, calcoli del lettore, disegno, tasti, traduzioni, limiti di scrittura di `flash.sh` | `make test` | ~2 s |
| **Prestazioni** (`perf/`) | i percorsi caldi, con un limite di tempo largo | `make perf` | ~3 s |
| **End-to-end** (`e2e/`) | sessioni intere nel simulatore: tasti veri, schermate confrontate con le immagini di riferimento, file scritti sul «disco» | `make e2e` | ~20 s |

`make test-all` li esegue tutti e tre. Ogni comando compila prima ciò che gli serve
(la prima volta anche MuPDF per il PC, che richiede qualche minuto).

## Struttura

```
tests/
├── README.md
├── support/          comune a tutti i test in C
│   ├── check.h/.c    casi con nome, CHECK che segnalano e proseguono, riepilogo, codice d'uscita
│   ├── tmpdir.h/.c   una cartella temporanea per test, cancellata alla fine
│   ├── fixtures.h/.c libri di prova con valori predefiniti (fx_book, fx_many_books…)
│   └── stubs.c/.h    tr() in inglese e un log che conta soltanto
├── unit/             un file per area
│   ├── pos_test.c        src/pos.c       posizioni e file per libro
│   ├── settings_test.c   src/settings.c  file delle impostazioni (tema compreso), chiave di impaginazione
│   ├── games_test.c      sudoku, dama, scacchi (regole, IA, salvataggi)
│   ├── library_test.c    src/libmeta.c   formati, copertina dell'OPF, ordinamenti, gruppi, cartelle
│   ├── bookcalc_test.c   src/bookcalc.c  pagine, percentuali, tempo rimasto, conteggi, segnalibri
│   ├── draw_test.c       src/draw.c      forme, ritagli, retino, inversione, modalità notte, angoli tagliati e barra a celle del tema tattico
│   ├── keys_test.c       src/keys.c      codici dei tasti, filtro delle ripetizioni (frecce più rapide)
│   ├── refresh_test.c    src/refresh.c   refresh solo di ciò che è cambiato, con un pannello finto
│   ├── meminfo_test.c    src/meminfo.c   memoria libera e uso di Lectio per il log
│   ├── notes_test.c      src/notes.c     ordine dei link, ritorno, parole, evidenziazioni, ritagli
│   ├── lang_test.c       src/lang.c      tabella italiana, tr(), maiuscole con gli accenti
│   ├── cpuboost_test.c   src/cpuboost.c  CPU al massimo dopo un tasto, minimo di nuovo dopo la pausa, riallineamento dopo il risveglio
│   ├── suspend_test.c    src/suspend.c   modi di sospensione, segno su disco, messaggi del kernel dell'ultima sospensione
│   ├── clock_test.c      src/clock.c     ore vere, fuso POSIX dal browser (ora legale), ripristino dell'ultima ora, giorno della Home tattica
│   ├── kindle_bookmarks_test.py  scripts/kindle_bookmarks.py  segnalibri del Kindle originale: ritagli, MOBI (PalmDOC), posto nell'EPUB
│   ├── flash_test.sh     scripts/flash.sh  scritture permesse prima del ripristino USB provato
│   ├── httpd_test.c      src/httpd.c     richieste, nomi sicuri, multipart a pezzi; pagina, caricamento,
│   │                                     spazio esaurito, eliminazione, scaricamento su socket veri;
│   │                                     PIN, cookie, blocco dopo 5 errori, area per scegliere i file
│   ├── wifistate_test.c  src/wifi.c      lo stato scritto da wifi.sh, le reti di iwlist e wpa_cli,
│   │                                     wifi.txt scritto dal Kindle, le password accettate
│   ├── osk_test.c        src/osk.c       il tastierino: tasti, spostamenti, scrittura, limiti
│   └── wifi_test.sh      rootfs/etc/wifi.sh  da .lectio/wifi.txt alla configurazione di wpa_supplicant
├── perf/
│   ├── perf.h/.c         MEASURE e perf_report (media, limite)
│   ├── perf_test.c       libreria con 512 libri, file delle posizioni, calcoli, effetti a schermo intero,
│   │                     un libro di 8 MB ricevuto dal server web
│   └── render_perf.c     con MuPDF: aprire un EPUB, contare un capitolo, preparare una pagina, testo
└── e2e/
    ├── run_e2e.py        il driver e gli scenari (unittest)
    ├── fixtures.py       EPUB con copertina e indice, PDF, TXT, ritagli e cartella system
    └── golden/*.pgm.gz   le schermate di riferimento
```

### Logica separata dal resto
Le regole stanno in file che non usano MuPDF né il dispositivo, così i test le compilano da
sole: `libmeta.c` (libreria), `bookcalc.c` (aritmetica del lettore), `draw.c` (forme),
`keys.c` (tasti), `refresh.c` (quale parte del pannello aggiornare), `lang.c`, `pos.c`, `settings.c`, `sudoku.c`, `checkers.c`, `chess.c`,
`httpd.c` (il server web del trasferimento Wi-Fi, provato anche su socket veri del PC), `osk.c`
(il tastierino sullo schermo), le regole di `wifi.c` (reti trovate, `wifi.txt`).
Ciò che viene dal sistema arriva da fuori: `tr()` e `logmsg()` dai test, l'ora a
`key_filter()`, i percorsi ai file delle posizioni.

### Convenzioni
- Nomi dei casi in italiano che descrivono il comportamento
  («La posizione si scrive all'apertura, poi ogni 10 pagine, non a ogni pagina»).
- Niente file dell'utente: ogni test usa una cartella temporanea; gli e2e creano un disco
  di prova da zero e non toccano `sim/`.
- Niente `sleep` per aspettare: il backend PC stampa `[idle N]` quando ha letto N byte di
  input e non ha altro da fare, e il driver aspetta quella riga. I ritardi dell'app sono
  configurabili: la build e2e usa `KEY_REPEAT_MS=0`, `COUNT_IDLE_MS=50`, `SAVER_IDLE_MS=4000`
  (i valori veri sono provati dai test unitari). L'unica attesa a tempo è lo screensaver,
  che per definizione arriva dopo un periodo senza tasti.

## End-to-end e simulatore

`make e2e` compila due varianti con i ritardi brevi:

- `build/lectio-e2e`: il backend PC di `make host` (tasti da stdin, schermo in PGM). Con
  `LECTIO_FRAMES=cartella` salva ogni refresh come `frame-NNNN-full|partial|area.pgm`, così i
  test controllano anche *che tipo* di refresh è stato fatto.
- `build/lectio-sim-e2e`: il simulatore SDL. Con `LECTIO_SIM_KEYS` riceve i tasti da una
  stringa, con `LECTIO_SIM_SHOT` salva lo schermo finale; `SDL_VIDEODRIVER=dummy` lo fa girare
  senza finestra. Un test controlla che disegni **esattamente** come il backend PC.

Scenari coperti: avvio e copertine, Libreria e Cartelle, informazioni di un libro, prima
pagina di EPUB e PDF, pagina avanti e indietro, indice, segnalibro, modalità notte, posizione
scritta ogni 10 pagine / alla chiusura / prima dello screensaver / prima dell'USB, ritorno alla
stessa pagina, schermate USB e di spegnimento, lingua italiana, impostazioni rovinate, Sudoku
salvato, pagina già pronta girando avanti e indietro, giri di pagina in coda con un solo refresh, avvio
dall'indice della libreria, libro comparso a Lectio spento, copertine cancellate rifatte, preparazione delle copertine rimandata con Indietro, righe di memoria nel log, note e link con il ritorno, evidenziazioni (anche dopo un cambio
di carattere), My Clippings.txt e I miei ritagli.txt in italiano, esplora file con cartelle protette, margini cambiati senza riaprire,
progressi in Libreria al ritorno dal libro, cancellazione di un libro, copertina dello
screensaver salvata, trasferimento Wi-Fi (senza rete: ricerca, elenco per segnale e modello di `wifi.txt` scritto;
password scritta col tastierino e salvata, troppo corta, ritrovata e corretta dopo un errore;
rete aperta con lettere accentate, rete aziendale non supportata, rete nascosta scritta a mano,
Menu che cambia rete; senza PIN niente libri, poi il PIN giusto; rete non trovata, un libro caricato e uno eliminato via HTTP con la Libreria aggiornata, cavo USB che spegne
il Wi-Fi), tipo di refresh quando si sposta la selezione (area a 1 bit nelle liste, a grigi nella
griglia), e una navigazione lunga in cui il pannello, rifatto refresh dopo refresh, coincide
sempre con lo schermo.

### Le immagini di riferimento
Una schermata è uguale al riferimento se differisce in meno dello 0,3 % dei pixel. Quando un
test fallisce, in `build/e2e-failures/` restano `nome-got.pgm`, `nome-want.pgm` e `nome-diff.pgm`
(in nero i pixel diversi). Dopo un cambiamento voluto della grafica:

```bash
make e2e-update
```

poi guardare le nuove immagini (`gunzip -c tests/e2e/golden/nome.pgm.gz > nome.pgm`) e fare
il commit insieme alla modifica. La riga dello spazio libero nella schermata USB è esclusa dal
confronto perché dipende dal disco del computer.

## Cosa resta fuori, e perché

- **eink.c, input.c, usb.c**: parlano con `/dev/fb0`, `/dev/input` e sysfs del Kindle; sul PC
  li sostituiscono `host.c` e `sim.c`. Si provano a mano (sotto).
- **Sospensione, accensione, rc.local, flash.sh**: esistono solo sul dispositivo (di `flash.sh` si prova
  sul PC solo `guard()`, cioè dove può scrivere).
- **Wi-Fi**: driver, firmware e `wpa_supplicant` sono quelli di Amazon e girano solo sul Kindle;
  di `wifi.sh` si prova sul PC solo `wifi_conf()`, con un `wpa_passphrase` finto. Sul PC
  `wifi.c` finge la rete (pronta su 127.0.0.1, o fallita con `LECTIO_WIFI_FAIL`) e la ricerca
  (il testo di `iwlist` nel file indicato da `LECTIO_WIFI_SCAN`), così gli e2e
  provano la schermata e il server web veri; si prova a mano la connessione (sotto).
- **Rendering vero dell'e-ink** (forme d'onda, ghosting, tempi del pannello): il simulatore
  mostra i pixel, non come li disegna il pannello.
- **Tempi assoluti**: i limiti di `make perf` valgono per il computer che esegue i test; il
  Cortex-A8 del Kindle è circa 10–20 volte più lento.
- **Testo dell'interfaccia non tradotto**: `lang_test` controlla la tabella, non che ogni
  frase mostrata ci sia; le schermate in italiano negli e2e coprono Home e Impostazioni.

## Controlli a mano sul Kindle

Dopo un'installazione (`make release`, INSTALL.md), con un libro lungo e uno PDF:

1. **Tasti**: 5-way, i due tasti pagina per lato, Home, Menu, Indietro; il tasto di
   accensione (uevent `yoshibutton`) spegne Lectio, e premuto di nuovo lo riaccende.
2. **Lettura**: 20 pagine avanti e 5 indietro senza attese; ogni N pagine il refresh completo
   (Impostazioni → Refresh completo); niente ghosting dopo i menu.
3. **Numeri di pagina**: aprendo un libro nuovo e girando pagine di continuo, le pagine non
   si bloccano mentre si contano; dopo una pausa compare «pagina / totale».
4. **Posizione**: leggere 3 pagine e lasciare il Kindle fermo un minuto, finché compare lo
   screensaver; un tasto qualsiasi torna alla stessa pagina. Poi leggere 12 pagine e spegnere
   con il tasto di accensione: riaccendendo e riaprendo il libro la pagina è la stessa. Ripetere
   collegando il cavo USB invece di spegnere.
5. **USB**: collegando il cavo il computer vede il disco e può scrivere libri (il log non lo
   tiene occupato); scollegandolo i nuovi libri compaiono con la copertina.
6. **Spegnimento**: la schermata di spegnimento resta sul pannello; la riaccensione torna
   alla Home con l'ultimo libro.
7. **Lingua**: Impostazioni → Lingua → Italiano cambia subito tutte le schermate.
8. **Frecce**: tenendo premuta una freccia in un elenco lungo la selezione scorre più rapida
   di prima, senza saltare righe; i tasti pagina nel lettore non girano due pagine per volta.
9. **Profilo**: con un file vuoto `.lectio/profile` sul disco il log ha righe `time …`;
   togliendolo (e dopo l'USB) non ne compaiono più.
10. **Tempi**: in `.lectio/log.txt` non compaiono righe `slow turn` sopra i 400 ms nella
    lettura normale.
11. **Wi-Fi** (prova, NOTES.md → Wi-Fi): con `.lectio/wifi.txt` e `lectio-flash/WIFI_TEST`,
    dopo aver scollegato il cavo i libri restano leggibili; due minuti dopo
    `lectio-flash/wifi-test.log` finisce con `RESULT: OK`, e il modulo `ar6003` non è più
    caricato (riga `rmmod: status 0`). Ripetere con una password sbagliata: `FAILED at the
    association step`, e il Kindle resta usabile.
12. **Scelta della rete**: senza `.lectio/wifi.txt`, Trasferimento Wi-Fi cerca le reti in
    pochi secondi e le elenca con le tacche del segnale (`.lectio/wifi-scan-log.txt` dice
    `from iwlist`). Scelta la rete e scritta la password col tastierino, si collega; una
    password sbagliata porta alla schermata d'errore, e OK (Reti) riapre il tastierino con la
    password salvata da correggere.
13. **Trasferimento Wi-Fi**: Home → Trasferimento Wi-Fi si collega entro un minuto e mostra
    l'indirizzo e il PIN; aperto dal telefono, la pagina chiede il PIN (uno sbagliato dice
    quanti tentativi restano; cinque bloccano finché OK sul Kindle non dà un PIN nuovo).
    Col PIN giusto, l'area grande «Scegli i file» apre la scelta dei file (dal computer si
    possono anche trascinare sopra) e la pagina carica due libri insieme (con l'avanzamento),
    ne scarica uno e ne elimina uno, e il Kindle aggiorna i conteggi. Con Indietro il Wi-Fi si
    spegne (`.lectio/wifi-log.txt` finisce con `rmmod: status 0`) e la Libreria mostra il libro
    nuovo e non più quello eliminato. Ripetere col cavo USB inserito mentre la pagina è aperta:
    compare la schermata USB e il Wi-Fi si spegne.
14. **Sospensione** (prova, NOTES.md → Suspend): Impostazioni → Sospensione profonda → sì.
    Lasciare comparire lo screensaver, aspettare qualche minuto (più di due: il watchdog) e
    riattivare con il tasto di accensione, almeno dieci volte, anche dentro un libro. Dopo ogni risveglio `.lectio/log.txt` ha `suspend: resumed after N s` con la
    CPU prima e dopo il riallineamento (dopo deve poter tornare a 800000 a un tasto), e
    `.lectio/suspend-dmesg.txt` ha i messaggi del kernel di quella sospensione. Se il Kindle
    si blocca: annotare se si riavvia da solo entro ~2 minuti (watchdog) o resta fermo; al
    riavvio il log dice `never resumed; restarted N s later`. Batteria: confrontare il calo
    in una notte con Sì e con No.
15. **Orologio**: aprire la pagina del Trasferimento Wi-Fi dal telefono e scrivere il PIN; il
    log dice `clock: set by a browser to …` e la Home/i ritagli hanno la data giusta. Spegnere
    e riaccendere: la data resta (RTC). Un segnalibro nuovo in `I miei ritagli.txt` ha la data
    e l'ora del telefono.
16. **Tema tattico**: Impostazioni → Tema → Tattico cambia subito tutte le schermate.
    L'intestazione è chiara, con la sigla della sezione (LIB, SYS…), l'ora quando
    l'orologio è impostato e la batteria a celle. Sulla Home la copertina va da bordo a
    bordo con gli angoli a mirino, sotto c'è la riga libri / iniziati / finiti; senza libri
    la griglia di punti col mirino. In Libreria i libri iniziati hanno la barra a celle. Nelle
    Impostazioni il valore scelto è in un riquadro e il pannello sotto spiega la voce. Lo
    screensaver «Logo Lectio» mostra il libro in lettura. Sul pannello vero: nessun ghosting
    dopo i menu, la griglia si legge pulita, l'ora resta giusta dopo il riposo, il bianco su
    nero dello screensaver resta netto. Tornando a Classico tutto è come prima.
17. **Tema Codex** (predefinito): dopo l'aggiornamento, chi non aveva mai scelto un tema
    vede il Codex; chi aveva scelto Classico o Tattico lo ritrova. Sul pannello vero: il
    Times e il corsivo si leggono bene anche piccoli, i puntini dell'indice non sfarfallano
    quando si sposta il nastro (si ridisegnano solo nastro e parole), la copertina nel
    frontespizio è nitida, lo screensaver «Logo Lectio» è un frontespizio con il fiorone ❦.
18. **Tema classico**: Impostazioni → Tema → Classico. La Home ha la scheda grigia con
    copertina, titolo, autore e barra, sotto le voci in pillola con le icone; i tasti in
    basso sono pillole grigie e quella di OK è nera. Sul pannello vero: l'ombra dei menu e il
    filetto grigio dell'intestazione si leggono come grigi puliti (senza retino rumoroso), le
    pillole dei valori nelle Impostazioni restano leggibili, lo screensaver «Logo Lectio»
    mostra il cerchio nero col libro e la scheda del libro in lettura.
19. **Ora dalla rete**: con una rete salvata in `.lectio/wifi.txt` e Impostazioni → Sistema
    → Ora dalla rete attiva, cancellare `.lectio/net-time` e riavviare. La Home compare
    subito; entro un minuto `.lectio/wifi-time-log.txt` dice «clock set from …», il log
    «clock: set from the network» e l'ora in alto (tema Tattico) è giusta. Spegnere e
    riaccendere: l'ora resta e non si ricollega (meno di una settimana). Con il router
    spento: il log dice «no time from the network» e il Wi-Fi si spegne. Aprire
    «Trasferimento Wi-Fi» subito dopo l'avvio: la sincronizzazione si ferma e la schermata
    funziona come sempre.
