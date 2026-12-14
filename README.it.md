# R AppMarket

[English](README.md) · [한국어](README.ko.md) · [日本語](README.ja.md) · **Italiano** · [Français](README.fr.md) · [Español](README.es.md)

R AppMarket ti permette di cercare e installare tutte le app di ogni repository configurato, da una finestra, invece di digitare comandi `pkgman` nel Terminal.

![R AppMarket](screenshot.png)

## Aggiornamenti

I pacchetti installati che hanno una versione più recente in un repository sono segnati con **aggiornamento**, con entrambe le versioni sotto il nome. **Mostra: Aggiornamenti** elenca solo quelli; il pulsante **Aggiorna** di una riga aggiorna quel pacchetto, **Aggiorna tutto** li aggiorna tutti con un solo `pkgman update`. I repository vengono controllati (`pkgman refresh`) all'avvio di R AppMarket e di nuovo con **Repository > Cerca aggiornamenti**.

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

Senza curl (le immagini minime non l'hanno), scaricalo con openssl:

```sh
printf 'GET /rainygirl/renkuos-rappmarket/main/install.sh HTTP/1.0\r\nHost: raw.githubusercontent.com\r\n\r\n' | openssl s_client -quiet -connect raw.githubusercontent.com:443 -servername raw.githubusercontent.com 2>/dev/null > /tmp/i.raw
{ while IFS= read -r l; do [ "$l" = $'\r' ] && break; done; cat; } < /tmp/i.raw > /tmp/install.sh
sh /tmp/install.sh
```

`sh install.sh --help` elenca le opzioni (`--with-webpositive`, `--with-system` per arm64, `--repo-only`).

## Licenza

MIT.

## Uso dell'IA

Parti di R AppMarket sono state sviluppate con l'aiuto di strumenti di programmazione basati sull'IA (Claude di Anthropic). Tutto il codice è stato rivisto e testato dall'autore.
