# R AppMarket

[English](README.md) · [한국어](README.ko.md) · **日本語** · [Italiano](README.it.md) · [Français](README.fr.md) · [Español](README.es.md)

R AppMarketを使うと、Terminalで`pkgman`コマンドを打たなくても、ウィンドウ一つで登録された各リポジトリのすべてのアプリを探してインストールできます。

![R AppMarket](screenshot.png)

## アップデート

リポジトリに新しいバージョンがあるインストール済みパッケージには **アップデート** の印が付き、名前の下に両方のバージョンが表示されます。**表示: アップデート** でそれだけを一覧にでき、各行の **アップデート** ボタンでそのパッケージを、**すべてアップデート** で全部を 1 回の `pkgman update` で更新します。R AppMarket の起動時にリポジトリを確認し (`pkgman refresh`)、**リポジトリ > アップデートを確認** で再確認できます。 リポジトリにそのパッケージの変更履歴があれば ([リポジトリの形式](#リポジトリの形式) を参照)、説明の下にインストール済みのバージョン以降の新機能が表示されます。

アップデートや取り消しの後、R AppMarket はそのパッケージのデスクトップアイコンをアプリの現在の場所に向け直します。アイコンはアプリのパスへのリンクなので、アップデートでアプリの場所が変わったり、Tracker が古いリンクを壊れたものとして表示したりすることがあるためです。アイコンの名前とデスクトップ上の位置はそのままです。

## 安全のための仕組み

- **署名されたリポジトリ。** 何かをインストール・アップデートする前に、R AppMarket は pkgman.rainygirl.com の各リポジトリから `SHA256SUMS` と `SHA256SUMS.sig` をダウンロードし、アプリに組み込まれた鍵で Ed25519 署名を確認し、pkgman が使うパッケージインデックスが署名されたものであることを確かめます (pkgman はダウンロードするすべてのパッケージをこのインデックスと照合します)。R AppMarket が自分でダウンロードするパッケージファイルは一覧と直接照合します。一つでも一致しなければ何もインストールしません。結果はウィンドウの下に表示されます。鍵の SHA-256 フィンガープリント (DER 形式) は次のとおりです。

  `1d8a1481ca875e514d02c9ee36f1e95c3dadaa82e7505eef8aaae8208ce2b323`

  アプリは 2 つ目の鍵も受け付けます。1 つ目の鍵が使われなくなった場合にだけ使う予備の鍵です:

  `6067a46eeae3cbeaed0d7dabbe75e1da342870f3f795d98b7f8c62fe76523c7a`

  手動で確認するには [verify-repo.sh](https://pkgman.rainygirl.com/verify-repo.sh) をダウンロードして `sh verify-repo.sh` を実行してください。同じフィンガープリントが表示されます。
- **ほかのリポジトリ。** pkgman.rainygirl.com 以外のリポジトリはアプリの鍵で署名されておらず、暗号化されていない http で接続するものもあります。組み込みのリポジトリは **リポジトリ** メニューの下の方に並び、そこでオン・オフを切り替えられます。fatelk.com(http、署名なし)は、すでに pkgman に登録されていない限りオフです。リポジトリをオフにすると pkgman からも外れます。そこからインストールしたパッケージはそのまま残ります。
- **安全な変更。** どの変更もまず実行せずに pkgman に問い合わせます。要求していないパッケージの削除、ほかのパッケージのダウングレード、システムパッケージ (`haiku`、`haiku_loader`、`haiku_x86`) の変更が含まれる場合、R AppMarket は中止してその変更を一覧表示します。
- **元に戻す。** Haiku は変更のたびに置き換えたパッケージを保管します (`/boot/system/packages/administrative/state_*`)。インストール済みパッケージの以前のバージョンが残っていれば、パッケージを選んで **&lt;バージョン&gt; に戻す** をクリックします。
- **履歴。** **ファイル > 履歴** には R AppMarket が実行したインストール、アップデート、アンインストール、元に戻す操作が新しい順にすべて表示されます (`~/config/settings/RAppMarket_history` に最新 1000 件まで保存)。項目を選んで **この変更の前に戻す** を押すと、その変更の前のバージョンを再びインストールします。システムがそのファイルを保管している場合だけで、ない場合はボタンが灰色になります。
- **ヘルスチェック。** パッケージには `renku-doctor` も入っています。実際に起動を妨げた問題 (有効化されたパッケージファイルの欠落、満たされない依存関係、残ったトランザクション、`non-packaged` に残った古いドライバー) を調べます。ログインのたびに 1 分後に静かに実行され、問題があるときだけ通知を表示します。最後の結果は `~/config/settings/renku-doctor/last.txt` にあり、`echo off > ~/config/settings/renku-doctor/boot_check` で無効にできます。`renku-doctor --fix` は古い non-packaged ファイルと残ったトランザクションを削除せずに `~/renku-doctor-backup/` へ移すか 1 件ずつ尋ね、元に戻す `restore.sh` も残します。`~/config/settings/renku-doctor/keep` に書いたパスには触れません。 ありえない load average (シングルコア機のカーネルのバグ)、遅すぎるシステム時計、どのドライバーも使っていない USB デバイスも警告します (Web カメラは情報として示すだけで、keep ファイルに `usb:<vid>:<pid>` と書くとそのデバイスは表示しません)。
- **システムチェック。** **ファイル > システムチェック...** は `renku-doctor` をウィンドウでバックグラウンド実行し、見つかったものを重要度別 (問題、警告、情報、省略、正常) に、それぞれの対処方法とともに表示します。**クイック** で時間のかかる依存関係のチェックを省きます。**整理...** は `renku-doctor --fix` が移動するもの (古い non-packaged ファイル、残ったトランザクション、デスクトップのクラッシュレポート) を先に一覧し、確認後に削除せず移動して、移動先と元に戻す `restore.sh` を示します。**無視...** は keep リストが扱える警告 (non-packaged ファイル、残ったトランザクション、`usb:<vid>:<pid>`) を、確認のうえ `~/config/settings/renku-doctor/keep` に追加します。
- **ディスク使用量。** **ファイル > ディスク使用量...** は、インストール済みのパッケージを大きい順に並べ、パッケージファイル、`~/config` 以下の設定とキャッシュ、最終使用、そしてローカルボリュームごとの空き容量を表示します (R SMB のようなネットワークボリュームには自身の容量がないので表示しません)。設定とキャッシュは、そのアプリのコードが書き込むと確認できた場所だけを数えます (R AppMarket と RENKU のアプリ。名前からは推測しません)。アンインストールされたアプリが残したデータも1行で表示します。「最終使用」には出どころを添えます: システムの最近使ったアプリの一覧での順番 (時刻はなし)、なければ設定かキャッシュの最終変更日、それもなければパッケージファイルの日付です。**キャッシュを消去...** はキャッシュの場所だけを空にします。**設定を削除...** は別のボタンで、専用の警告を出し、アプリの実行中は行いません。**アンインストール...** は確認のうえ、メインウィンドウと同じ pkgman の処理と計画チェックを通ります。システムパッケージ (`haiku`、`haiku_x86`、`haiku_*`) と R AppMarket 自身は削除の対象にしません。

## おすすめセット

**おすすめセット** メニューから、おすすめのパッケージをまとめてインストールできます: **韓国語ユーザー** (韓国語入力メソッド、韓国語フォント、R Chromium)、**開発者** (git、GitHub CLI、lazygit、fzf、Go、Rust、Node.js、Python など)、**すべて** (ハードウェアドライバーを除くすべてのアプリとツール)。セットは [bundles.txt](bundles.txt) で定義されていて、各パッケージがお使いのアーキテクチャのリポジトリにあるか確認し、ないものはインストール済みならそのまま、そうでなければ pkgman に登録された他のリポジトリから入れ、どこにもないときだけ飛ばします。自分用のセットは同じ形式で `~/config/settings/RAppMarket_bundles.txt` に書けます。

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

## リポジトリの形式

R AppMarket は各リポジトリの `packages.txt` (1 行に 1 つのパッケージ名) から一覧を作り、ほかの情報は pkgman がダウンロードするファイル (`repo`、`repo.info`、`packages/`) から読みます。リポジトリはその隣に、パッケージごとに次の 2 つのファイルを置けます。どちらも任意で、なければ何も表示しません。

- `changelogs/<パッケージ>.txt`: UTF-8 のテキスト。`== <バージョン>-<リビジョン>` の行で始まるブロックごとに、そのバージョンでの変更を書きます。インストール済みのパッケージにアップデートがあると、インストール済みより新しく、リポジトリのバージョンを超えないブロックが説明の下に表示されます。翻訳は同じ場所に `changelogs/<パッケージ>.<言語>.txt` (`ko`、`ja`、`it`、`fr`、`es`) として置くと、その言語で代わりに使われます。 1.2.4 からは、リポジトリの署名付き `SHA256SUMS` にそのファイル (`changelogs/<パッケージ>.txt` または `changelogs/<パッケージ>.<言語>.txt`) が配信されたファイルの sha256 とともに載っている場合だけ表示します。ファイルがない、載っていない、内容が違う場合は何も表示しません。

  ```
  == 1.2.0-1
  - 履歴ウィンドウ
  - アップデートの新機能

  == 1.1.0-1
  - 署名されたリポジトリ
  ```

- `screenshots/<パッケージ>.png`: 説明の左のパネルに縮小して表示し、クリックすると元のサイズで開きます。

このパネルには、パッケージのアイコン、ホームページ (パッケージ情報の最初の URL。クリックするとブラウザーで開きます)、インストールサイズとダウンロードサイズも表示されます。

`notice.txt` (1.2.6 から): リポジトリからの短いお知らせ。4 KiB 以下の UTF-8 プレーンテキストで、一覧を更新したあとにアラートで一度だけ表示します (内容が変わるとまた表示します)。`notice.<言語>.txt` があればその言語で代わりに使います。変更履歴と同じく、署名付き `SHA256SUMS` にそのファイル (`notice.txt` または `notice.<言語>.txt`) が配信されたファイルの sha256 とともに載っている場合だけ表示し、それ以外は何も表示しません。

## ライセンス

MIT。

## AI の利用について

R AppMarket の一部は AI コーディングツール (Anthropic の Claude) の支援を受けて開発しました。
すべてのコードは作者がレビューし、テストしています。
