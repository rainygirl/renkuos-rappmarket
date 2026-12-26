# R AppMarket

[English](README.md) · [한국어](README.ko.md) · [日本語](README.ja.md) · **Italiano** · [Français](README.fr.md) · [Español](README.es.md)

R AppMarket ti permette di cercare e installare tutte le app di ogni repository configurato, da una finestra, invece di digitare comandi `pkgman` nel Terminal.

![R AppMarket](screenshot.png)

## Aggiornamenti

I pacchetti installati che hanno una versione più recente in un repository sono segnati con **aggiornamento**, con entrambe le versioni sotto il nome. **Mostra: Aggiornamenti** elenca solo quelli; il pulsante **Aggiorna** di una riga aggiorna quel pacchetto, **Aggiorna tutto** li aggiorna tutti con un solo `pkgman update`. I repository vengono controllati (`pkgman refresh`) all'avvio di R AppMarket e di nuovo con **Repository > Cerca aggiornamenti**. Se il repository pubblica il registro delle modifiche del pacchetto (vedi [Formato del repository](#formato-del-repository)), la descrizione elenca le novità rispetto alla versione installata.

Dopo un aggiornamento o un ripristino, R AppMarket fa puntare le icone sulla Scrivania del pacchetto al punto in cui l'app si trova ora: un'icona è un collegamento al percorso dell'app, e un aggiornamento può spostare l'app o lasciare che Tracker mostri il vecchio collegamento come interrotto. Ogni icona mantiene il nome e il suo posto sulla Scrivania.

## Sicurezza

- **Repository firmato.** Prima di installare o aggiornare qualsiasi cosa, R AppMarket scarica `SHA256SUMS` e `SHA256SUMS.sig` da ogni repository di pkgman.rainygirl.com, verifica la firma Ed25519 con la chiave inclusa nell'app e si assicura che l'indice dei pacchetti che pkgman userà sia quello firmato (pkgman controlla ogni pacchetto che scarica con quell'indice). Un file di pacchetto che R AppMarket scarica da sé viene confrontato direttamente con l'elenco. Se qualcosa non corrisponde, non viene installato nulla. Il risultato compare in fondo alla finestra. L'impronta SHA-256 della chiave (della sua forma DER) è

  `1d8a1481ca875e514d02c9ee36f1e95c3dadaa82e7505eef8aaae8208ce2b323`

  L'app accetta anche una seconda chiave, di riserva, usata solo se la prima viene ritirata:

  `6067a46eeae3cbeaed0d7dabbe75e1da342870f3f795d98b7f8c62fe76523c7a`

  Per controllare a mano un computer, scarica [verify-repo.sh](https://pkgman.rainygirl.com/verify-repo.sh) ed esegui `sh verify-repo.sh`; mostra la stessa impronta.
- **Altri repository.** I repository diversi da pkgman.rainygirl.com non sono firmati con la chiave dell'app, e alcuni si raggiungono tramite http non cifrato. Quelli predefiniti sono elencati in fondo al menu **Repository** e lì si possono attivare e disattivare. fatelk.com (http, non firmato) è disattivato, a meno che non fosse già registrato in pkgman. Disattivare un repository lo toglie anche da pkgman; i pacchetti installati da lì restano installati.
- **Modifiche sicure.** Ogni modifica viene prima chiesta a pkgman senza eseguirla. Se pkgman rimuoverebbe anche pacchetti che non hai chiesto di rimuovere, ne riporterebbe altri a versioni precedenti o toccherebbe il pacchetto di sistema (`haiku`, `haiku_loader`, `haiku_x86`), R AppMarket si ferma ed elenca quelle modifiche.
- **Ripristino.** Haiku conserva i pacchetti sostituiti da ogni modifica (in `/boot/system/packages/administrative/state_*`). Se ha conservato una versione precedente di un pacchetto installato, seleziona il pacchetto e fai clic su **Ripristina &lt;versione&gt;**.
- **Cronologia.** **File > Cronologia** elenca, dal più recente, ogni installazione, aggiornamento, disinstallazione e ripristino eseguiti da R AppMarket (conservati in `~/config/settings/RAppMarket_history`, gli ultimi 1000). Per una voce, **Ripristina a prima di questa modifica** reinstalla la versione che il pacchetto aveva prima, se il sistema ne ha conservato il file; altrimenti il pulsante è disattivato.
- **Controllo dello stato.** Il pacchetto installa anche `renku-doctor`, un controllo dei pacchetti installati per i problemi che hanno davvero impedito l'avvio (un pacchetto attivato mancante, dipendenze non soddisfatte, transazioni rimaste, vecchi driver lasciati in `non-packaged`). Viene eseguito in silenzio un minuto dopo ogni accesso e mostra una notifica solo se qualcosa non va; l'ultimo rapporto è in `~/config/settings/renku-doctor/last.txt` e `echo off > ~/config/settings/renku-doctor/boot_check` lo disattiva. `renku-doctor --fix` propone di spostare (mai cancellare) i vecchi file non-packaged e le transazioni rimaste in `~/renku-doctor-backup/`, con uno `restore.sh` che li rimette a posto; i percorsi elencati in `~/config/settings/renku-doctor/keep` non vengono toccati. Segnala anche un load average impossibile (un bug del kernel sulle macchine a un solo core), un orologio di sistema troppo lento e i dispositivi USB che nessun driver prende (una webcam viene solo segnalata; `usb:<vid>:<pid>` nel file keep ne zittisce uno).
- **Controllo del sistema.** **File > Controllo del sistema...** esegue `renku-doctor` in una finestra, in background, ed elenca ciò che trova per gravità (problemi, avvisi, note, saltati, superati), ciascuno con il suggerimento del doctor; **Rapido** salta il lento controllo delle dipendenze. **Riordina...** elenca prima cosa sposterebbe `renku-doctor --fix` (file non-packaged più vecchi, transazioni rimaste, rapporti di crash sulla Scrivania), poi li sposta, senza mai eliminarli, e indica dove sono finiti e quale `restore.sh` li rimette a posto. **Ignora...** aggiunge a `~/config/settings/renku-doctor/keep`, dopo aver chiesto, un avviso che l'elenco keep supporta (un file non-packaged, una transazione rimasta, `usb:<vid>:<pid>`).
- **Uso del disco.** **File > Uso del disco...** elenca ogni pacchetto installato, dal più grande, con il file del pacchetto, le impostazioni e la cache che tiene in `~/config` e quando è stato usato l'ultima volta, più lo spazio libero di ogni volume locale (i volumi di rete come R SMB non hanno dimensioni proprie e non compaiono). Si contano solo i percorsi di impostazioni e cache che il codice dell'app scrive di sicuro (R AppMarket e le app RENKU; niente viene dedotto dal nome); i dati lasciati da un'app disinstallata hanno una riga a parte. "Ultimo uso" dice da dove viene: la posizione nell'elenco delle applicazioni recenti del sistema (un ordine, senza orari), altrimenti l'ultima modifica a impostazioni o cache, altrimenti la data del file del pacchetto. **Svuota cache...** svuota solo i percorsi di cache; **Elimina impostazioni...** è un pulsante a parte con un suo avviso, e si rifiuta mentre l'app è in esecuzione. **Disinstalla...** chiede prima e passa per lo stesso lavoro di pkgman e controllo del piano della finestra principale. I pacchetti di sistema (`haiku`, `haiku_x86`, `haiku_*`) e R AppMarket stesso non vengono mai proposti per la rimozione.

## Raccolte

Il menu **Raccolte** installa in un colpo solo un insieme di pacchetti consigliati: **Utenti coreani** (metodo di input coreano, font coreani, R Chromium), **Sviluppatori** (git, GitHub CLI, lazygit, fzf, Go, Rust, Node.js, Python e altro) e **Tutto** (ogni app e strumento tranne i driver hardware). Le raccolte sono definite in [bundles.txt](bundles.txt); ogni pacchetto viene cercato nel repository della tua architettura; uno che vi manca va bene se è già installato, altrimenti viene preso da un altro repository configurato in pkgman, e viene saltato solo se nessuno lo ha. Le tue raccolte possono andare in `~/config/settings/RAppMarket_bundles.txt`, nello stesso formato.

## Installazione

Disponibile per **arm64**, **x86_64** e **x86** a 32 bit (ibrido gcc2).

1. Apri **Terminal**: fai clic sul menu con la piuma in alto a destra, poi **Applications > Terminal**.
2. Aggiungi il repository della tua architettura, poi installa (non sai qual è? te lo dice `ls /system/packages/haiku-*.hpkg`):

   Su **arm64** o **x86_64**:

   ```sh
   pkgman add-repo https://pkgman.rainygirl.com/arm64    # oppure .../x86_64
   pkgman refresh
   pkgman install rappmarket
   ```

   Su **x86** a 32 bit (ibrido gcc2), il pacchetto si chiama `rappmarket_x86`:

   ```sh
   pkgman add-repo https://pkgman.rainygirl.com/x86_gcc2
   pkgman refresh
   pkgman install rappmarket_x86
   ```

3. Se il Terminal fa una domanda, digita **y** e premi **Invio**.
4. Al termine, sul Desktop comparirà l'icona di **R AppMarket**. Fai doppio clic per cercare e installare le app.

## Installare con un solo comando

`install.sh` riconosce l'architettura, registra il repository giusto (prima regola l'orologio se è sbagliato, e sulle immagini senza TLS passa a HTTP) e installa R AppMarket. Nel Terminale:

```sh
curl -fsSL https://raw.githubusercontent.com/rainygirl/renkuos-rappmarket/main/install.sh | sh
```

Indicando dei pacchetti installa quelli, con lo stesso nome su ogni architettura (su x86 a 32 bit prova prima il nome con `_x86`):

```sh
curl -fsSL https://raw.githubusercontent.com/rainygirl/renkuos-rappmarket/main/install.sh | sh -s -- rtiler rmemo
```

Oppure una raccolta (`--list-bundles` mostra cosa contiene ciascuna su questa macchina):

```sh
curl -fsSL https://raw.githubusercontent.com/rainygirl/renkuos-rappmarket/main/install.sh | sh -s -- --bundle korean
```

Senza curl (le immagini minime non l'hanno), scaricalo con openssl:

```sh
printf 'GET /rainygirl/renkuos-rappmarket/main/install.sh HTTP/1.0\r\nHost: raw.githubusercontent.com\r\n\r\n' | openssl s_client -quiet -connect raw.githubusercontent.com:443 -servername raw.githubusercontent.com 2>/dev/null > /tmp/i.raw
{ while IFS= read -r l; do [ "$l" = $'\r' ] && break; done; cat; } < /tmp/i.raw > /tmp/install.sh
sh /tmp/install.sh
```

`sh install.sh --help` elenca le opzioni (`--with-webpositive`, `--with-system` per arm64, `--repo-only`, `--bundle`, `--list-bundles`).

## Formato del repository

R AppMarket costruisce l'elenco dal `packages.txt` di ogni repository (un nome di pacchetto per riga) e legge il resto dai file che scarica pkgman (`repo`, `repo.info`, `packages/`). Accanto a questi un repository può offrire, per ogni pacchetto, due file facoltativi; se mancano, semplicemente non viene mostrato nulla:

- `changelogs/<pacchetto>.txt`: testo UTF-8 a blocchi, ognuno dei quali inizia con una riga `== <versione>-<revisione>` seguita dalle modifiche di quella versione. Quando un pacchetto installato ha un aggiornamento, i blocchi più recenti della versione installata (fino a quella del repository) compaiono sotto la descrizione. Una traduzione può stare accanto come `changelogs/<pacchetto>.<lingua>.txt` (`ko`, `ja`, `it`, `fr` o `es`) e viene usata al suo posto in quella lingua. Dalla 1.2.4 un registro delle modifiche viene mostrato solo se lo `SHA256SUMS` firmato del repository lo elenca (come `changelogs/<pacchetto>.txt` o `changelogs/<pacchetto>.<lingua>.txt`) con lo sha256 del file scaricato; un file mancante, non elencato o diverso non mostra nulla.

  ```
  == 1.2.0-1
  - Finestra della cronologia
  - Novità degli aggiornamenti

  == 1.1.0-1
  - Repository firmato
  ```

- `screenshots/<pacchetto>.png`: mostrato, ridotto, nel pannello a sinistra della descrizione; un clic lo apre a grandezza piena.

Il pannello mostra anche l'icona del pacchetto, la sua homepage (il primo URL delle informazioni del pacchetto; un clic la apre nel browser) e le dimensioni installata e da scaricare.

`notice.txt` (dalla 1.2.6): un breve avviso del repository, al massimo 4 KiB di testo UTF-8 semplice, mostrato una volta in un avviso dopo l'aggiornamento dell'elenco (di nuovo solo quando il testo cambia). `notice.<lingua>.txt` viene usato al suo posto in quella lingua. Come un registro delle modifiche, è mostrato solo se lo `SHA256SUMS` firmato lo elenca (come `notice.txt` o `notice.<lingua>.txt`) con lo sha256 del file scaricato; altrimenti non mostra nulla.

## Licenza

MIT.

## Uso dell'IA

Parti di R AppMarket sono state sviluppate con l'aiuto di strumenti di programmazione basati sull'IA (Claude di Anthropic). Tutto il codice è stato rivisto e testato dall'autore.
