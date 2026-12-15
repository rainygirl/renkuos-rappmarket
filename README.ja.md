# R AppMarket

[English](README.md) · [한국어](README.ko.md) · **日本語** · [Italiano](README.it.md) · [Français](README.fr.md) · [Español](README.es.md)

R AppMarketを使うと、Terminalで`pkgman`コマンドを打たなくても、ウィンドウ一つで登録された各リポジトリのすべてのアプリを探してインストールできます。

![R AppMarket](screenshot.png)

## アップデート

リポジトリに新しいバージョンがあるインストール済みパッケージには **アップデート** の印が付き、名前の下に両方のバージョンが表示されます。**表示: アップデート** でそれだけを一覧にでき、各行の **アップデート** ボタンでそのパッケージを、**すべてアップデート** で全部を 1 回の `pkgman update` で更新します。R AppMarket の起動時にリポジトリを確認し (`pkgman refresh`)、**リポジトリ > アップデートを確認** で再確認できます。

## 安全のための仕組み

- **署名されたリポジトリ。** 何かをインストール・アップデートする前に、R AppMarket は pkgman.rainygirl.com の各リポジトリから `SHA256SUMS` と `SHA256SUMS.sig` をダウンロードし、アプリに組み込まれた鍵で Ed25519 署名を確認し、pkgman が使うパッケージインデックスが署名されたものであることを確かめます (pkgman はダウンロードするすべてのパッケージをこのインデックスと照合します)。R AppMarket が自分でダウンロードするパッケージファイルは一覧と直接照合します。一つでも一致しなければ何もインストールしません。結果はウィンドウの下に表示されます。鍵の SHA-256 フィンガープリント (DER 形式) は次のとおりです。

  `1d8a1481ca875e514d02c9ee36f1e95c3dadaa82e7505eef8aaae8208ce2b323`

  アプリは 2 つ目の鍵も受け付けます。1 つ目の鍵が使われなくなった場合にだけ使う予備の鍵です:

  `6067a46eeae3cbeaed0d7dabbe75e1da342870f3f795d98b7f8c62fe76523c7a`

  手動で確認するには [verify-repo.sh](https://pkgman.rainygirl.com/verify-repo.sh) をダウンロードして `sh verify-repo.sh` を実行してください。同じフィンガープリントが表示されます。
- **安全な変更。** どの変更もまず実行せずに pkgman に問い合わせます。要求していないパッケージの削除、ほかのパッケージのダウングレード、システムパッケージ (`haiku`、`haiku_loader`、`haiku_x86`) の変更が含まれる場合、R AppMarket は中止してその変更を一覧表示します。
- **元に戻す。** Haiku は変更のたびに置き換えたパッケージを保管します (`/boot/system/packages/administrative/state_*`)。インストール済みパッケージの以前のバージョンが残っていれば、パッケージを選んで **&lt;バージョン&gt; に戻す** をクリックします。
- **ヘルスチェック。** パッケージには `renku-doctor` も入っています。実際に起動を妨げた問題 (有効化されたパッケージファイルの欠落、満たされない依存関係、残ったトランザクション、`non-packaged` に残った古いドライバー) を調べます。ログインのたびに 1 分後に静かに実行され、問題があるときだけ通知を表示します。最後の結果は `~/config/settings/renku-doctor/last.txt` にあり、`echo off > ~/config/settings/renku-doctor/boot_check` で無効にできます。`renku-doctor --fix` は古い non-packaged ファイルと残ったトランザクションを削除せずに `~/renku-doctor-backup/` へ移すか 1 件ずつ尋ね、元に戻す `restore.sh` も残します。`~/config/settings/renku-doctor/keep` に書いたパスには触れません。

## おすすめセット

**おすすめセット** メニューから、おすすめのパッケージをまとめてインストールできます: **韓国語ユーザー** (韓国語入力メソッド、韓国語フォント、R Chromium)、**開発者** (git、GitHub CLI、lazygit、fzf、Go、Rust、Node.js、Python など)、**すべて** (ハードウェアドライバーを除くすべてのアプリとツール)。セットは [bundles.txt](bundles.txt) で定義されていて、各パッケージがお使いのアーキテクチャのリポジトリにあるか確認し、ないものは飛ばします。自分用のセットは同じ形式で `~/config/settings/RAppMarket_bundles.txt` に書けます。

## インストール

**arm64**、**x86_64**、32ビット**x86**(gcc2ハイブリッド)に対応しています。

1. **Terminal**を開く: 画面右上の羽根アイコンのメニューをクリックし、**Applications > Terminal**を選びます。
2. 自分のアーキテクチャに合うリポジトリを追加してからインストールします(わからない場合は`ls /system/packages/haiku-*.hpkg`で確認できます):

   **arm64**または**x86_64**の場合:

   ```sh
   pkgman add-repo https://pkgman.rainygirl.com/arm64    # または .../x86_64
   pkgman refresh
   pkgman install rappmarket
   ```

   32ビット**x86**(gcc2ハイブリッド)の場合、パッケージ名は`rappmarket_x86`です:

   ```sh
   pkgman add-repo https://pkgman.rainygirl.com/x86_gcc2
   pkgman refresh
   pkgman install rappmarket_x86
   ```

3. Terminalで確認を求められたら、**y**と入力して**Enter**キーを押します。
4. 完了するとデスクトップに**R AppMarket**アイコンが表示されます。ダブルクリックするとアプリを探してインストールできます。

## コマンド 1 行でインストール

`install.sh` はアーキテクチャを調べて合うリポジトリを登録し (時計が狂っていれば先に合わせ、TLS のないイメージでは HTTP を使います)、R AppMarket をインストールします。Terminal で:

```sh
curl -fsSL https://raw.githubusercontent.com/rainygirl/renkuos-rappmarket/main/install.sh | sh
```

パッケージ名を渡すとそれをインストールします。アーキテクチャに関係なく同じ名前で使え、32 ビット x86 では `_x86` の名前を先に試します:

```sh
curl -fsSL https://raw.githubusercontent.com/rainygirl/renkuos-rappmarket/main/install.sh | sh -s -- rtiler rmemo
```

おすすめセットもインストールできます (`--list-bundles` で、このマシンで各セットに何が入るかを表示します):

```sh
curl -fsSL https://raw.githubusercontent.com/rainygirl/renkuos-rappmarket/main/install.sh | sh -s -- --bundle korean
```

curl のないイメージ (最小イメージ) では openssl で取得します:

```sh
printf 'GET /rainygirl/renkuos-rappmarket/main/install.sh HTTP/1.0\r\nHost: raw.githubusercontent.com\r\n\r\n' | openssl s_client -quiet -connect raw.githubusercontent.com:443 -servername raw.githubusercontent.com 2>/dev/null > /tmp/i.raw
{ while IFS= read -r l; do [ "$l" = $'\r' ] && break; done; cat; } < /tmp/i.raw > /tmp/install.sh
sh /tmp/install.sh
```

`sh install.sh --help` でオプション (`--with-webpositive`、arm64 用 `--with-system`、`--repo-only`, `--bundle`, `--list-bundles`) を確認できます。

## ライセンス

MIT。

## AI の利用について

R AppMarket の一部は AI コーディングツール (Anthropic の Claude) の支援を受けて開発しました。
すべてのコードは作者がレビューし、テストしています。
