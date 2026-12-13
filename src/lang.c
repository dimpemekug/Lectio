/* Interface language. English is built in; LANG_FILE on the USB drive
 * (".lectio/lang", one line such as "it") picks a translation.
 *
 * Strings are translated where they are drawn (gfx.c), so the code keeps
 * comparing menu items in English. A string is looked up whole; if it is not
 * in the table, "Label: value" and "Left - right" are translated part by part
 * ("Mode: vs Kindle", "Checkmate - You win"). Strings with numbers in them
 * are translated where they are formatted: tr() on the format and on its %s
 * arguments. Missing entries stay in English. */
#include <stdio.h>
#include <string.h>
#include "lang.h"

struct entry { const char *en, *tr; };

static const struct entry it[] = {
	/* library, USB, power */
	{ "All books", "Tutti i libri" },
	{ "Preparing covers...", "Preparo le copertine..." },
	{ "No books yet. Connect to a PC and copy", "Nessun libro. Collega il Kindle a un computer" },
	{ "EPUB, MOBI, FB2, TXT or PDF books onto it.", "e copia libri EPUB, MOBI, FB2, TXT o PDF." },
	{ "Lectio is off. Press power to start.", "Lectio è spento. Premi accensione per avviarlo." },
	{ "Press power to wake", "Premi accensione per riattivarlo" },
	{ "Press any key to wake", "Premi un tasto per riattivarlo" },
	{ "Battery %d%%", "Batteria %d%%" },
	{ "Charging", "In carica" },
	{ "Estimating, try later", "Stima in corso, riprova più tardi" },
	{ "About %d h %d min left", "Circa %d h %d min rimanenti" },
	/* reader */
	{ "This page could not be shown.", "Impossibile mostrare questa pagina." },
	{ "This book could not be opened.", "Impossibile aprire questo libro." },
	/* games: menus */
	{ "Games", "Giochi" },
	{ "Checkers", "Dama" },
	{ "Chess", "Scacchi" },
	{ "New game", "Nuova partita" },
	{ "Undo last move", "Annulla ultima mossa" },
	{ "Quit", "Esci" },
	{ "Mode", "Modalità" },
	{ "Difficulty", "Difficoltà" },
	{ "Strength", "Forza" },
	{ "Play as", "Colore" },
	{ "Easy", "Facile" },
	{ "Medium", "Medio" },
	{ "Normal", "Normale" },
	{ "Hard", "Difficile" },
	{ "vs Kindle", "contro il Kindle" },
	{ "2 players", "2 giocatori" },
	{ "White", "Bianco" },
	{ "Black", "Nero" },
	{ "Check", "Controlla" },
	{ "Show conflicts", "Mostra conflitti" },
	{ "on", "sì" },
	{ "off", "no" },
	{ "Erase", "Cancella" },
	/* games: titles and status */
	{ "Checkers - vs Kindle, %s", "Dama - contro il Kindle, %s" },
	{ "Chess - you play %s, Kindle %d Elo", "Scacchi - giochi col %s, Kindle %d Elo" },
	{ "Select: new game     Back: books", "Centro: nuova partita     Indietro: libri" },
	{ "%d wrong", "Errori: %d" },
	{ "No mistakes so far", "Nessun errore finora" },
	{ "Solved", "Risolto" },
	{ "Your move", "Tocca a te" },
	{ "Check - your move", "Scacco - tocca a te" },
	{ "Kindle is thinking...", "Il Kindle sta pensando..." },
	{ "Jump again", "Salta ancora" },
	{ "White to move", "Muove il bianco" },
	{ "Black to move", "Muove il nero" },
	{ "You win", "Hai vinto" },
	{ "Kindle wins", "Vince il Kindle" },
	{ "White wins", "Vince il bianco" },
	{ "Black wins", "Vince il nero" },
	{ "Checkmate", "Scacco matto" },
	{ "Stalemate", "Stallo" },
	{ "Draw", "Patta" },
	/* library menu and settings */
	{ "Menu", "Menu" },
	{ "Sort", "Ordina" },
	{ "Settings", "Impostazioni" },
	{ "Language", "Lingua" },
	{ "Recently read", "Letti di recente" },
	{ "Title", "Titolo" },
	{ "Author", "Autore" },
	{ "Recently added", "Aggiunti di recente" },
	{ "Folders", "Cartelle" },
	{ "Sleep screen", "Salvaschermo" },
	{ "Book cover", "Copertina del libro" },
	{ "Book cover while reading", "Copertina durante la lettura" },
	{ "Kindle pictures", "Immagini Kindle" },
	{ "Own picture", "Immagine personale" },
	{ "Lectio logo", "Logo Lectio" },
	{ "Full refresh", "Refresh completo" },
	{ "Full refresh: every %d pages", "Refresh completo: ogni %d pagine" },
	{ "Every page", "Ogni pagina" },
	{ "Every %d pages", "Ogni %d pagine" },
	/* book menu */
	{ "Contents", "Indice" },
	{ "Go to %", "Vai a %" },
	{ "Left/right: 1    Up/down: 10", "Sinistra/destra: 1    Su/giù: 10" },
	{ "Add bookmark", "Aggiungi segnalibro" },
	{ "Remove bookmark", "Rimuovi segnalibro" },
	{ "Bookmarks", "Segnalibri" },
	{ "Font size", "Carattere" },
	{ "Margins", "Margini" },
	{ "Narrow", "Stretti" },
	{ "Standard", "Normali" },
	{ "Broad", "Ampi" },
	{ "Line spacing", "Interlinea" },
	{ "Original", "Originale" },
	{ "Wide", "Ampia" },
	{ "Extra wide", "Molto ampia" },
	{ "Status bar", "Barra di stato" },
	{ "Back to books", "Torna ai libri" },
	/* home, library, folders, book options */
	{ "Continue reading", "Continua a leggere" },
	{ "Library", "Libreria" },
	{ "Open", "Apri" },
	{ "No book started yet", "Nessun libro iniziato" },
	{ "Finished", "Finito" },
	{ "Recent", "Recenti" },
	{ "Home", "Home" },
	{ "Groups", "Gruppi" },
	{ "Reverse", "Inverti" },
	{ "Options", "Opzioni" },
	{ "Up", "Su" },
	{ "Change", "Cambia" },
	{ "Folder", "Cartella" },
	{ "No author", "Senza autore" },
	{ "Information", "Informazioni" },
	{ "Book information", "Informazioni sul libro" },
	{ "Mark as finished", "Segna come finito" },
	{ "Mark as not finished", "Segna come non finito" },
	{ "Remove from recents", "Togli dai recenti" },
	{ "Delete", "Elimina" },
	{ "Cancel", "Annulla" },
	{ "Delete this book?", "Eliminare il libro?" },
	{ "File", "File" },
	{ "Where", "Posizione" },
	{ "Read", "Letto" },
	{ "not started", "non iniziato" },
	{ "Pages", "Pagine" },
	/* settings */
	{ "Library view", "Vista libreria" },
	{ "List", "Elenco" },
	{ "Covers", "Copertine" },
	{ "Typeface", "Tipo di carattere" },
	{ "Book's own", "Del libro" },
	{ "Serif", "Con grazie" },
	{ "Sans serif", "Senza grazie" },
	{ "Alignment", "Allineamento" },
	{ "Justified", "Giustificato" },
	{ "Left", "A sinistra" },
	{ "Book's own style", "Stile del libro" },
	{ "Time left", "Tempo rimanente" },
	{ "5-way left/right", "Tasti sinistra/destra" },
	{ "Chapter", "Capitolo" },
	{ "Page", "Pagina" },
	{ "Night mode", "Modalità notte" },
	{ "Battery", "Batteria" },
	{ "Deep sleep", "Sospensione profonda" },
	/* book menu */
	{ "Text", "Testo" },
	{ "Screenshot", "Screenshot" },
	{ "could not be saved", "non è stato salvato" },
	{ "This chapter", "Questo capitolo" },
	{ "The whole book", "Tutto il libro" },
	{ "still counting pages", "sto ancora contando le pagine" },
	{ "At %d seconds a page", "A %d secondi per pagina" },
	/* status screens */
	{ "USB", "USB" },
	{ "Connected to a computer", "Collegato al computer" },
	{ "Copy books (EPUB, PDF, MOBI, TXT, FB2) into the books folder",
	  "Copia i libri (EPUB, PDF, MOBI, TXT, FB2) nella cartella books" },
	{ "Eject the drive and unplug the cable to go back", "Espelli il disco e stacca il cavo per tornare ai libri" },
	{ "Free space: %ld MB  \xc2\xb7  %d books", "Spazio libero: %ld MB  \xc2\xb7  %d libri" },
	{ "Charging: %d%%", "In carica: %d%%" },
	{ "Lectio is off", "Lectio è spento" },
	{ "Press the power key to switch it on", "Premi il tasto di accensione per riaccenderlo" },
	{ "Battery: %d%%", "Batteria: %d%%" },
	{ "Preparing covers", "Preparo le copertine" },
	{ "Later", "Più tardi" },
	/* notes and links, highlights */
	{ "Notes and links", "Note e link" },
	{ "Highlight", "Evidenzia" },
	{ "Highlights", "Evidenziazioni" },
	{ "Go to", "Vai lì" },
	{ "Remove highlight", "Togli l'evidenziazione" },
	{ "5-way: choose  \xc2\xb7  OK: follow  \xc2\xb7  Back: close",
	  "5 direzioni: scegli  \xc2\xb7  OK: segui  \xc2\xb7  Indietro: chiudi" },
	{ "5-way: first word  \xc2\xb7  OK: start here  \xc2\xb7  Back: close",
	  "5 direzioni: prima parola  \xc2\xb7  OK: inizia qui  \xc2\xb7  Indietro: chiudi" },
	{ "5-way: last word  \xc2\xb7  OK: highlight  \xc2\xb7  Back: close",
	  "5 direzioni: ultima parola  \xc2\xb7  OK: evidenzia  \xc2\xb7  Indietro: chiudi" },
	/* files */
	{ "Protected folder", "Cartella protetta" },
	{ "Lectio keeps its backup and restore images here.",
	  "Qui Lectio tiene il backup e le immagini di ripristino." },
	{ "Delete folder", "Elimina la cartella" },
	{ "Delete it and its %d files?", "Eliminarla con i suoi %d file?" },
	{ "Delete this file?", "Eliminare il file?" },
	{ "Changed", "Modificato" },
	{ "%d of %d", "%d di %d" },
	/* Wi-Fi transfer: the screen */
	{ "Wi-Fi transfer", "Trasferimento Wi-Fi" },
	{ "The Kindle 4 sees 2.4 GHz networks only.", "Il Kindle 4 vede solo le reti a 2,4 GHz." },
	{ "Connecting to %s", "Mi collego a %s" },
	{ "This takes up to a minute.", "Ci vuole al massimo un minuto." },
	{ "Back: cancel", "Indietro: annulla" },
	{ "Back: cancel  \xc2\xb7  Menu: other network", "Indietro: annulla  \xc2\xb7  Menu: altra rete" },
	{ "Networks", "Reti" },
	{ "Could not connect to %s", "Impossibile collegarsi a %s" },
	{ "Check .lectio/wifi.txt on the Kindle drive:", "Controlla .lectio/wifi.txt sul disco del Kindle:" },
	{ "The network was not found, or the password is wrong.",
	  "La rete non è stata trovata, o la password è sbagliata." },
	{ "The network gave the Kindle no address.", "La rete non ha dato un indirizzo al Kindle." },
	{ "The Wi-Fi of the Kindle did not start.", "Il Wi-Fi del Kindle non si è acceso." },
	{ "Details: .lectio/wifi-log.txt", "Dettagli: .lectio/wifi-log.txt" },
	{ "Details: .lectio/wifi-scan-log.txt", "Dettagli: .lectio/wifi-scan-log.txt" },
	{ "Connected to %s", "Collegato a %s" },
	{ "Waiting for books...", "In attesa di libri..." },
	{ "Receiving: %s", "Ricevo: %s" },
	{ "Received: %s", "Ricevuto: %s" },
	{ "Deleted: %s", "Eliminato: %s" },
	{ "Received: %d  \xc2\xb7  Deleted: %d", "Ricevuti: %d  \xc2\xb7  Eliminati: %d" },
	{ "Free space: %ld MB", "Spazio libero: %ld MB" },
	{ "Wi-Fi goes off after 10 minutes without use", "Il Wi-Fi si spegne dopo 10 minuti senza uso" },
	{ "Wi-Fi is on, but the web page could not start.", "Il Wi-Fi è acceso, ma la pagina web non è partita." },
	{ "Something went wrong", "Qualcosa non ha funzionato" },
	{ "Stop", "Ferma" },
	{ "On a phone or computer on the same Wi-Fi, open", "Su un telefono o un computer della stessa rete, apri" },
	{ "then type this PIN", "e scrivi questo PIN" },
	{ "Too many wrong PINs", "Troppi PIN sbagliati" },
	{ "Press OK for a new PIN", "Premi OK per un PIN nuovo" },
	{ "A browser typed the PIN", "Un browser ha scritto il PIN" },
	{ "Wrong PIN typed in a browser (%d of %d)", "PIN sbagliato in un browser (%d di %d)" },
	{ "New PIN", "Nuovo PIN" },
	{ "New PIN: every browser types it again", "PIN nuovo: ogni browser deve riscriverlo" },
	/* Wi-Fi transfer: choosing the network on the Kindle */
	{ "Looking for networks", "Cerco le reti" },
	{ "This takes a few seconds.", "Ci vogliono pochi secondi." },
	{ "Could not look for networks", "Impossibile cercare le reti" },
	{ "Again", "Riprova" },
	{ "Choose a network", "Scegli una rete" },
	{ "Open network", "Rete aperta" },
	{ "WEP: not supported", "WEP: non supportata" },
	{ "Company login: not supported", "Accesso aziendale: non supportato" },
	{ "Saved", "Salvata" },
	{ "Other network...", "Altra rete..." },
	{ "A hidden network: type its name", "Una rete nascosta: scrivi il nome" },
	{ "Search again", "Cerca di nuovo" },
	{ "No network found nearby.", "Nessuna rete qui vicino." },
	{ "Choose", "Scegli" },
	{ "Search", "Cerca" },
	{ "Not supported", "Non supportata" },
	{ "Lectio connects to open networks and to", "Lectio si collega alle reti aperte e a" },
	{ "networks with a password (WPA or WPA2).", "quelle con una password (WPA o WPA2)." },
	{ "WEP and company logins are not supported.", "WEP e accessi aziendali non sono supportati." },
	{ "The network could not be saved in .lectio/wifi.txt.", "Impossibile salvare la rete in .lectio/wifi.txt." },
	{ "Password for %s", "Password per %s" },
	{ "Name of the network", "Nome della rete" },
	{ "8 to 63 characters, as written on the router", "Da 8 a 63 caratteri, come scritta sul modem" },
	{ "No password: leave it empty for an open network", "Senza password: lasciala vuota se la rete è aperta" },
	{ "As it is written, capitals included", "Come è scritto, maiuscole comprese" },
	{ "Too short: at least 8 characters", "Troppo corta: almeno 8 caratteri" },
	{ "Too long: at most 63 characters", "Troppo lunga: al massimo 63 caratteri" },
	{ "Only letters, digits and symbols", "Solo lettere, cifre e simboli" },
	{ "Type the name of the network", "Scrivi il nome della rete" },
	{ "Page back: delete  \xc2\xb7  Page forward: other keys",
	  "Pagina indietro: cancella  \xc2\xb7  Pagina avanti: altri tasti" },
	{ "Menu: hide or show what you type", "Menu: nascondi o mostra quello che scrivi" },
	{ "Type", "Scrivi" },
	{ "Hide", "Nascondi" },
	{ "Show", "Mostra" },
	{ "space", "spazio" },
	/* Wi-Fi transfer: the web page */
	{ "Too many wrong PINs. Press OK on the Kindle for a new PIN.",
	  "Troppi PIN sbagliati. Premi OK sul Kindle per un PIN nuovo." },
	{ "Wrong PIN: 1 try left", "PIN sbagliato: resta 1 tentativo" },
	{ "Wrong PIN: %d tries left", "PIN sbagliato: restano %d tentativi" },
	{ "Type the PIN shown on the Kindle", "Scrivi il PIN che vedi sul Kindle" },
	{ "The PIN changes each time the Wi-Fi transfer starts.",
	  "Il PIN cambia ogni volta che parte il trasferimento Wi-Fi." },
	{ "Send books to the Kindle over Wi-Fi", "Manda libri al Kindle via Wi-Fi" },
	{ "Choose books (EPUB, PDF, MOBI, FB2, TXT)", "Scegli i libri (EPUB, PDF, MOBI, FB2, TXT)" },
	{ "Choose files", "Scegli i file" },
	{ "or drop them here", "o trascinali qui" },
	{ "No file chosen", "Nessun file scelto" },
	{ "%d files chosen", "%d file scelti" },
	{ "Send to the Kindle", "Manda al Kindle" },
	{ "Sending", "Invio" },
	{ "The connection was lost", "Connessione interrotta" },
	{ "In the books folder", "Nella cartella books" },
	{ "No books yet", "Ancora nessun libro" },
	{ "Delete this book from the Kindle?", "Eliminare questo libro dal Kindle?" },
	{ "1 book received", "1 libro ricevuto" },
	{ "%d books received", "%d libri ricevuti" },
	{ "1 file skipped: Lectio reads EPUB, PDF, MOBI, FB2 and TXT",
	  "1 file saltato: Lectio legge EPUB, PDF, MOBI, FB2 e TXT" },
	{ "%d files skipped: Lectio reads EPUB, PDF, MOBI, FB2 and TXT",
	  "%d file saltati: Lectio legge EPUB, PDF, MOBI, FB2 e TXT" },
	{ "Book deleted", "Libro eliminato" },
	{ "Not enough space on the Kindle", "Non c'è abbastanza spazio sul Kindle" },
	{ "That book is not on the Kindle any more", "Quel libro non è più sul Kindle" },
	{ "The books could not be saved", "Impossibile salvare i libri" },
	{ "Free space: %s", "Spazio libero: %s" },
	{ "Press Back on the Kindle to switch Wi-Fi off.", "Premi Indietro sul Kindle per spegnere il Wi-Fi." },
	{ NULL, NULL }
};

static const struct {
	const char *code;
	const struct entry *table;
} langs[] = {
	{ "it", it },
};

static const struct entry *table;              /* NULL = English */

int lang_use(const char *code)
{
	size_t i;

	table = NULL;
	for (i = 0; code && i < sizeof langs / sizeof *langs; i++)
		if (!strcmp(code, langs[i].code))
			table = langs[i].table;
	return table != NULL;
}

int lang_entry(const char *code, int i, const char **en, const char **tr_out)
{
	size_t l;
	int k;

	for (l = 0; l < sizeof langs / sizeof *langs; l++)
		if (!strcmp(code, langs[l].code)) {
			for (k = 0; langs[l].table[k].en; k++)
				if (k == i) {
					*en = langs[l].table[k].en;
					*tr_out = langs[l].table[k].tr;
					return 1;
				}
			return 0;
		}
	return 0;
}

int lang_italian(void)
{
	return table == it;
}

void lang_init(void)
{
	char code[16] = "";
	FILE *f = fopen(LANG_FILE, "r");

	if (f) {
		if (fscanf(f, "%15s", code) != 1)
			code[0] = 0;
		fclose(f);
	}
	lang_use(code);
	logmsg("language: %s", table ? code : "en");
}

static const char *lookup(const char *s)
{
	const struct entry *e;

	for (e = table; e->en; e++)
		if (!strcmp(e->en, s))
			return e->tr;
	return NULL;
}

/* s split at sep into two translated parts, in one of a few rotating buffers
 * (callers hold at most a couple of results at once); NULL if no sep. */
static const char *split(const char *s, const char *sep)
{
	static char bufs[4][256];
	static int next;
	const char *p = strstr(s, sep), *a, *b;
	char left[256], *out;
	size_t n;

	if (!p || (n = p - s) >= sizeof left)
		return NULL;
	memcpy(left, s, n);
	left[n] = 0;
	a = tr(left);
	b = tr(p + strlen(sep));
	if (a == left && b == p + strlen(sep))     /* neither part known: leave it */
		return NULL;
	out = bufs[next++ % 4];
	snprintf(out, sizeof bufs[0], "%s%s%s", a, sep, b);
	return out;
}

const char *tr(const char *s)
{
	const char *t;

	if (!table || !s || !*s)
		return s;
	if ((t = lookup(s)) || (t = split(s, ": ")) || (t = split(s, " - ")))
		return t;
	return s;
}
