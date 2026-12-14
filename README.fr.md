# R AppMarket

[English](README.md) · [한국어](README.ko.md) · [日本語](README.ja.md) · [Italiano](README.it.md) · **Français** · [Español](README.es.md)

R AppMarket vous permet de parcourir et d'installer toutes les applications de chaque dépôt configuré, depuis une fenêtre, sans avoir à taper de commandes `pkgman` dans le Terminal.

![R AppMarket](screenshot.png)

## Mises à jour

Les paquets installés dont un dépôt propose une version plus récente sont marqués **mise à jour**, avec les deux versions sous le nom. **Afficher : Mises à jour** ne liste qu'eux ; le bouton **Mettre à jour** d'une ligne met à jour ce paquet, **Tout mettre à jour** les met tous à jour en un seul `pkgman update`. Les dépôts sont vérifiés (`pkgman refresh`) au lancement de R AppMarket, et de nouveau avec **Dépôts > Rechercher des mises à jour**.

## Sélections

Le menu **Sélections** installe d'un coup un ensemble de paquets recommandés : **Utilisateurs coréens** (méthode de saisie coréenne, polices coréennes, R Chromium), **Développeurs** (git, GitHub CLI, lazygit, fzf, Go, Rust, Node.js, Python, etc.) et **Tout** (toutes les applications et tous les outils sauf les pilotes matériels). Les sélections sont définies dans [bundles.txt](bundles.txt) ; chaque paquet est cherché dans le dépôt de votre architecture, et ceux qui y manquent sont ignorés. Vos propres sélections peuvent aller dans `~/config/settings/RAppMarket_bundles.txt`, au même format.

## Installation

Disponible pour **arm64**, **x86_64** et **x86** 32 bits (hybride gcc2).

1. Ouvrez **Terminal** : cliquez sur le menu de la plume en haut à droite de l'écran, puis **Applications > Terminal**.
2. Ajoutez le dépôt correspondant à votre architecture, puis installez (vous ne savez pas laquelle ? `ls /system/packages/haiku-*.hpkg` vous le dit) :

   Sur **arm64** ou **x86_64** :

   ```sh
   pkgman add-repo https://pkgman.rainygirl.com/arm64    # ou .../x86_64
   pkgman refresh
   pkgman install rappmarket
   ```

   Sur **x86** 32 bits (hybride gcc2), le paquet s'appelle `rappmarket_x86` :

   ```sh
   pkgman add-repo https://pkgman.rainygirl.com/x86_gcc2
   pkgman refresh
   pkgman install rappmarket_x86
   ```

3. Si Terminal pose une question, tapez **y** puis appuyez sur **Entrée**.
4. Une fois terminé, une icône **R AppMarket** apparaît sur le Bureau. Double-cliquez dessus pour parcourir et installer des applications.

## Installer en une commande

`install.sh` détecte l'architecture, ajoute le bon dépôt (en remettant d'abord l'horloge à l'heure si elle est fausse, et en passant par HTTP sur les images sans TLS) et installe R AppMarket. Dans Terminal :

```sh
curl -fsSL https://raw.githubusercontent.com/rainygirl/renkuos-rappmarket/main/install.sh | sh
```

Donnez des noms de paquets pour installer ceux-là, avec le même nom sur toutes les architectures (sur x86 32 bits, le nom en `_x86` est essayé d'abord) :

```sh
curl -fsSL https://raw.githubusercontent.com/rainygirl/renkuos-rappmarket/main/install.sh | sh -s -- rtiler rmemo
```

Ou une sélection (`--list-bundles` montre ce que chacune contient sur cette machine) :

```sh
curl -fsSL https://raw.githubusercontent.com/rainygirl/renkuos-rappmarket/main/install.sh | sh -s -- --bundle korean
```

Sans curl (les images minimales n'en ont pas), récupérez-le avec openssl :

```sh
printf 'GET /rainygirl/renkuos-rappmarket/main/install.sh HTTP/1.0\r\nHost: raw.githubusercontent.com\r\n\r\n' | openssl s_client -quiet -connect raw.githubusercontent.com:443 -servername raw.githubusercontent.com 2>/dev/null > /tmp/i.raw
{ while IFS= read -r l; do [ "$l" = $'\r' ] && break; done; cat; } < /tmp/i.raw > /tmp/install.sh
sh /tmp/install.sh
```

`sh install.sh --help` liste les options (`--with-webpositive`, `--with-system` pour arm64, `--repo-only`, `--bundle`, `--list-bundles`).

## Licence

MIT.

## Utilisation de l'IA

Certaines parties de R AppMarket ont été développées avec l'aide d'outils de programmation à base d'IA (Claude d'Anthropic). Tout le code a été relu et testé par l'auteur.
