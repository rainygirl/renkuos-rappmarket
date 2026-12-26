# R AppMarket

[English](README.md) · [한국어](README.ko.md) · [日本語](README.ja.md) · [Italiano](README.it.md) · **Français** · [Español](README.es.md)

R AppMarket vous permet de parcourir et d'installer toutes les applications de chaque dépôt configuré, depuis une fenêtre, sans avoir à taper de commandes `pkgman` dans le Terminal.

![R AppMarket](screenshot.png)

## Mises à jour

Les paquets installés dont un dépôt propose une version plus récente sont marqués **mise à jour**, avec les deux versions sous le nom. **Afficher : Mises à jour** ne liste qu'eux ; le bouton **Mettre à jour** d'une ligne met à jour ce paquet, **Tout mettre à jour** les met tous à jour en un seul `pkgman update`. Les dépôts sont vérifiés (`pkgman refresh`) au lancement de R AppMarket, et de nouveau avec **Dépôts > Rechercher des mises à jour**. Si le dépôt publie le journal des modifications du paquet (voir [Format du dépôt](#format-du-dépôt)), la description indique les nouveautés depuis la version installée.

Après une mise à jour ou un retour en arrière, R AppMarket fait pointer les icônes du Bureau du paquet vers l'emplacement actuel de l'application : une icône est un lien vers le chemin de l'application, et une mise à jour peut déplacer l'application ou laisser Tracker afficher l'ancien lien comme cassé. Chaque icône garde son nom et sa place sur le Bureau.

## Sécurité

- **Dépôt signé.** Avant d'installer ou de mettre à jour quoi que ce soit, R AppMarket télécharge `SHA256SUMS` et `SHA256SUMS.sig` depuis chaque dépôt de pkgman.rainygirl.com, vérifie la signature Ed25519 avec la clé intégrée à l'application et s'assure que l'index des paquets que pkgman utilisera est bien celui qui est signé (pkgman vérifie chaque paquet qu'il télécharge avec cet index). Un fichier de paquet que R AppMarket télécharge lui-même est comparé directement à la liste. Si quelque chose ne correspond pas, rien n'est installé. Le résultat s'affiche en bas de la fenêtre. L'empreinte SHA-256 de la clé (de sa forme DER) est

  `1d8a1481ca875e514d02c9ee36f1e95c3dadaa82e7505eef8aaae8208ce2b323`

  L'application accepte aussi une seconde clé, de secours, utilisée seulement si la première est retirée :

  `6067a46eeae3cbeaed0d7dabbe75e1da342870f3f795d98b7f8c62fe76523c7a`

  Pour vérifier une machine à la main, téléchargez [verify-repo.sh](https://pkgman.rainygirl.com/verify-repo.sh) et lancez `sh verify-repo.sh` ; il affiche la même empreinte.
- **Autres dépôts.** Les dépôts autres que pkgman.rainygirl.com ne sont pas signés avec la clé de l'application, et certains sont joints en http non chiffré. Ceux fournis par défaut sont listés en bas du menu **Dépôts** et peuvent y être activés ou désactivés. fatelk.com (http, non signé) est désactivé, sauf s'il était déjà enregistré dans pkgman. Désactiver un dépôt le retire aussi de pkgman ; les paquets installés depuis ce dépôt restent installés.
- **Changements sûrs.** Chaque changement est d'abord demandé à pkgman sans être effectué. Si pkgman supprimait aussi des paquets que vous n'avez pas demandé de supprimer, en rétrogradait d'autres ou touchait au paquet système (`haiku`, `haiku_loader`, `haiku_x86`), R AppMarket s'arrête et liste ces changements.
- **Revenir en arrière.** Haiku conserve les paquets que chaque changement a remplacés (dans `/boot/system/packages/administrative/state_*`). S'il a conservé une version plus ancienne d'un paquet installé, sélectionnez le paquet et cliquez sur **Revenir à &lt;version&gt;**.
- **Historique.** **Fichier > Historique** liste, du plus récent au plus ancien, chaque installation, mise à jour, désinstallation et retour en arrière effectués par R AppMarket (conservés dans `~/config/settings/RAppMarket_history`, les 1000 derniers). Pour une entrée, **Revenir à avant ce changement** réinstalle la version qu'avait le paquet avant ce changement, si le système en a conservé le fichier ; sinon le bouton est grisé.
- **Bilan de santé.** Le paquet installe aussi `renku-doctor`, une vérification des paquets installés à la recherche de ce qui a déjà empêché des machines de démarrer (un paquet activé manquant, des dépendances non satisfaites, des transactions restées en plan, de vieux pilotes laissés dans `non-packaged`). Il s'exécute discrètement une minute après chaque ouverture de session et n'affiche une notification qu'en cas de problème ; le dernier rapport est dans `~/config/settings/renku-doctor/last.txt`, et `echo off > ~/config/settings/renku-doctor/boot_check` le désactive. `renku-doctor --fix` propose de déplacer (jamais de supprimer) les vieux fichiers non-packaged et les transactions restées en plan dans `~/renku-doctor-backup/`, avec un `restore.sh` qui les remet en place ; les chemins listés dans `~/config/settings/renku-doctor/keep` ne sont pas touchés. Il signale aussi une charge moyenne impossible (un bogue du noyau sur les machines à un seul cœur), une horloge système beaucoup trop lente et les périphériques USB qu'aucun pilote ne prend en charge (une webcam est seulement signalée ; `usb:<vid>:<pid>` dans le fichier keep en fait taire un).
- **Vérification du système.** **Fichier > Vérification du système...** lance `renku-doctor` dans une fenêtre, en arrière-plan, et liste ce qu'il trouve par gravité (problèmes, avertissements, remarques, non vérifiés, réussis), chacun avec le conseil du doctor ; **Rapide** saute la lente vérification des dépendances. **Nettoyer...** liste d'abord ce que `renku-doctor --fix` déplacerait (anciens fichiers non-packaged, transactions restantes, rapports de plantage sur le Bureau), puis les déplace, sans jamais rien supprimer, et indique où ils sont et quel `restore.sh` les remet en place. **Ignorer...** ajoute à `~/config/settings/renku-doctor/keep`, après confirmation, un avertissement que la liste keep accepte (un fichier non-packaged, une transaction restante, `usb:<vid>:<pid>`).
- **Utilisation du disque.** **Fichier > Utilisation du disque...** liste chaque paquet installé, du plus gros au plus petit, avec son fichier de paquet, les réglages et le cache qu'il garde sous `~/config` et sa dernière utilisation, ainsi que l'espace libre de chaque volume local (les volumes réseau comme R SMB n'ont pas de taille propre et n'y figurent pas). Seuls les emplacements de réglages et de cache que le code de l'app écrit de façon avérée sont comptés (R AppMarket et les apps RENKU ; rien n'est deviné d'après un nom) ; les données laissées par une app désinstallée ont leur propre ligne. « Dernière utilisation » indique sa source : la place dans la liste des applications récentes du système (un ordre, sans heure), sinon la dernière modification de ses réglages ou de son cache, sinon la date du fichier du paquet. **Vider le cache...** ne vide que les emplacements de cache ; **Supprimer les réglages...** est un bouton à part, avec son propre avertissement, et refuse tant que l'app tourne. **Désinstaller...** demande d'abord et passe par la même tâche pkgman et la même vérification du plan que la fenêtre principale. Les paquets système (`haiku`, `haiku_x86`, `haiku_*`) et R AppMarket lui-même ne sont jamais proposés à la suppression.

## Sélections

Le menu **Sélections** installe d'un coup un ensemble de paquets recommandés : **Utilisateurs coréens** (méthode de saisie coréenne, polices coréennes, R Chromium), **Développeurs** (git, GitHub CLI, lazygit, fzf, Go, Rust, Node.js, Python, etc.) et **Tout** (toutes les applications et tous les outils sauf les pilotes matériels). Les sélections sont définies dans [bundles.txt](bundles.txt) ; chaque paquet est cherché dans le dépôt de votre architecture ; un paquet qui y manque convient s'il est déjà installé, sinon il est pris dans un autre dépôt configuré dans pkgman, et il n'est ignoré que si aucun ne l'a. Vos propres sélections peuvent aller dans `~/config/settings/RAppMarket_bundles.txt`, au même format.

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

## Format du dépôt

R AppMarket construit la liste à partir du `packages.txt` de chaque dépôt (un nom de paquet par ligne) et lit le reste dans les fichiers que télécharge pkgman (`repo`, `repo.info`, `packages/`). À côté, un dépôt peut proposer, pour chaque paquet, deux fichiers facultatifs ; s'ils manquent, rien n'est affiché :

- `changelogs/<paquet>.txt` : texte UTF-8 en blocs, chacun commençant par une ligne `== <version>-<révision>` suivie de ce qui a changé dans cette version. Quand un paquet installé a une mise à jour, les blocs plus récents que la version installée (jusqu'à celle du dépôt) apparaissent sous sa description. Une traduction peut se trouver à côté sous le nom `changelogs/<paquet>.<langue>.txt` (`ko`, `ja`, `it`, `fr` ou `es`) ; elle est alors utilisée dans cette langue. Depuis la 1.2.4, un journal des modifications n'est affiché que si le `SHA256SUMS` signé du dépôt le liste (sous `changelogs/<paquet>.txt` ou `changelogs/<paquet>.<langue>.txt`) avec le sha256 du fichier téléchargé ; un fichier absent, non listé ou différent n'affiche rien.

  ```
  == 1.2.0-1
  - Fenêtre d'historique
  - Nouveautés des mises à jour

  == 1.1.0-1
  - Dépôt signé
  ```

- `screenshots/<paquet>.png` : affiché, réduit, dans le panneau à gauche de la description ; un clic l'ouvre en taille réelle.

Ce panneau affiche aussi l'icône du paquet, sa page d'accueil (la première URL de ses informations ; un clic l'ouvre dans le navigateur) et ses tailles installée et à télécharger.

`notice.txt` (depuis la 1.2.6) : un court message du dépôt, au plus 4 Kio de texte UTF-8 brut, affiché une fois dans une alerte après l'actualisation de la liste (de nouveau seulement si son texte change). `notice.<langue>.txt` est utilisé à sa place dans cette langue. Comme un journal des modifications, il n'est affiché que si le `SHA256SUMS` signé le liste (sous `notice.txt` ou `notice.<langue>.txt`) avec le sha256 du fichier téléchargé ; sinon rien n'est affiché.

## Licence

MIT.

## Utilisation de l'IA

Certaines parties de R AppMarket ont été développées avec l'aide d'outils de programmation à base d'IA (Claude d'Anthropic). Tout le code a été relu et testé par l'auteur.
