# R AppMarket

[English](README.md) · **한국어** · [日本語](README.ja.md) · [Italiano](README.it.md) · [Français](README.fr.md) · [Español](README.es.md)

R AppMarket은 Terminal에 `pkgman` 명령을 직접 치지 않고도, 창 하나로 등록된 각 저장소의 모든 앱을 찾아보고 설치할 수 있게 해줍니다.

![R AppMarket](screenshot.png)

## 업데이트

저장소에 더 새 버전이 있는 설치된 패키지에는 **업데이트** 표시가 붙고, 이름 아래에 두 버전이 나옵니다. **보기: 업데이트**를 고르면 그 패키지만 보이고, 줄마다 있는 **업데이트** 버튼은 그 패키지를, **모두 업데이트**는 전부를 `pkgman update` 한 번으로 업데이트합니다. R AppMarket을 켤 때 저장소를 확인(`pkgman refresh`)하고, **저장소 > 업데이트 확인**으로 다시 확인할 수 있습니다. 저장소에 그 패키지의 변경 기록이 있으면([저장소 형식](#저장소-형식) 참고) 설명 아래에 설치된 버전 이후 새로 바뀐 점이 표시됩니다.

업데이트나 되돌리기가 끝나면 R AppMarket은 그 패키지의 바탕화면 아이콘이 앱의 지금 위치를 가리키도록 다시 만듭니다. 아이콘은 앱의 경로를 가리키는 링크라서, 업데이트로 앱 위치가 바뀌거나 Tracker가 예전 링크를 깨진 것으로 보여 줄 수 있기 때문입니다. 아이콘의 이름과 바탕화면의 자리는 그대로입니다.

## 안전장치

- **서명된 저장소.** 무엇이든 설치하거나 업데이트하기 전에 R AppMarket은 pkgman.rainygirl.com 저장소마다 `SHA256SUMS`와 `SHA256SUMS.sig`를 내려받아 앱에 들어 있는 키로 Ed25519 서명을 확인하고, pkgman이 사용할 패키지 색인이 서명된 것인지 확인합니다(pkgman은 내려받는 모든 패키지를 이 색인과 대조합니다). R AppMarket이 직접 내려받는 패키지 파일은 목록과 바로 대조합니다. 하나라도 맞지 않으면 아무것도 설치하지 않습니다. 결과는 창 아래쪽에 표시됩니다. 키의 SHA-256 지문(DER 형식 기준)은 다음과 같습니다.

  `1d8a1481ca875e514d02c9ee36f1e95c3dadaa82e7505eef8aaae8208ce2b323`

  앱은 두 번째 키도 받아들입니다. 첫 번째 키를 더 이상 쓰지 않게 될 때만 쓰는 백업 키입니다:

  `6067a46eeae3cbeaed0d7dabbe75e1da342870f3f795d98b7f8c62fe76523c7a`

  직접 확인하려면 [verify-repo.sh](https://pkgman.rainygirl.com/verify-repo.sh)를 내려받아 `sh verify-repo.sh`를 실행하세요. 같은 지문이 출력됩니다.
- **다른 저장소.** pkgman.rainygirl.com이 아닌 저장소는 앱의 키로 서명되어 있지 않고, 일부는 암호화되지 않은 http로 연결됩니다. 기본 저장소는 **저장소** 메뉴 아래쪽에 나열되며 거기서 켜고 끌 수 있습니다. fatelk.com(http, 서명 없음)은 이미 pkgman에 등록되어 있지 않으면 꺼져 있습니다. 저장소를 끄면 pkgman에서도 빠지며, 그 저장소에서 설치한 패키지는 그대로 남습니다.
- **안전한 변경.** 모든 변경은 먼저 pkgman에 실행하지 않고 물어봅니다. 요청하지 않은 패키지를 제거하거나 다른 패키지를 이전 버전으로 내리거나 시스템 패키지(`haiku`, `haiku_loader`, `haiku_x86`)를 건드리게 되면, R AppMarket은 중단하고 그 변경 목록을 보여 줍니다.
- **되돌리기.** Haiku는 변경할 때마다 교체된 패키지를 보관합니다(`/boot/system/packages/administrative/state_*`). 설치된 패키지의 이전 버전이 남아 있으면 패키지를 고르고 **&lt;버전&gt;(으)로 되돌리기**를 누르세요.
- **기록.** **파일 > 기록**에는 R AppMarket이 실행한 설치, 업데이트, 제거, 되돌리기가 최근 것부터 모두 나옵니다(`~/config/settings/RAppMarket_history`에 최근 1000개까지 보관). 항목을 고르고 **이 변경 이전으로 되돌리기**를 누르면 그 변경 전의 버전을 다시 설치합니다. 시스템이 그 파일을 보관하고 있을 때만 가능하며, 없으면 버튼이 회색으로 바뀝니다.
- **상태 점검.** 패키지와 함께 `renku-doctor`가 설치됩니다. 실제로 부팅을 막았던 문제(활성화된 패키지 파일 누락, 충족되지 않은 의존성, 남은 트랜잭션, `non-packaged`에 남은 오래된 드라이버)를 점검합니다. 로그인할 때마다 1분 뒤 조용히 실행되고, 문제가 있을 때만 알림을 띄웁니다. 마지막 결과는 `~/config/settings/renku-doctor/last.txt`에 있고, `echo off > ~/config/settings/renku-doctor/boot_check`로 끌 수 있습니다. `renku-doctor --fix`는 오래된 non-packaged 파일과 남은 트랜잭션을 지우지 않고 `~/renku-doctor-backup/`으로 옮길지 하나씩 묻고, 되돌리는 `restore.sh`를 함께 남깁니다. `~/config/settings/renku-doctor/keep`에 적은 경로는 건드리지 않습니다. 있을 수 없는 load average(단일 코어 기계의 커널 버그), 너무 느리게 가는 시스템 시계, 어떤 드라이버도 잡지 않은 USB 장치도 경고합니다(웹캠은 안내만 하고, keep 파일에 `usb:<vid>:<pid>`를 적으면 그 장치는 조용해집니다).
- **시스템 점검.** **파일 > 시스템 점검...** 은 `renku-doctor`를 창에서 백그라운드로 실행하고, 찾은 내용을 심각도별(문제, 경고, 참고, 건너뜀, 정상)로 각각의 해결 방법과 함께 보여 줍니다. **빠르게**를 켜면 오래 걸리는 의존성 검사를 건너뜁니다. **정리하기...** 는 `renku-doctor --fix`가 옮길 항목(오래된 non-packaged 파일, 남은 트랜잭션, 데스크탑의 충돌 보고서)을 먼저 보여 주고, 확인하면 지우지 않고 옮긴 뒤 옮긴 위치와 되돌리는 `restore.sh`를 알려 줍니다. **무시하기...** 는 보존 목록이 받는 경고(non-packaged 파일, 남은 트랜잭션, `usb:<vid>:<pid>`)를 확인을 받은 뒤 `~/config/settings/renku-doctor/keep`에 추가합니다.
- **디스크 사용량.** **파일 > 디스크 사용량...** 은 설치된 패키지를 큰 것부터 나열하고, 각각의 패키지 파일 크기, `~/config` 아래의 설정과 캐시 크기, 마지막 사용 시점, 그리고 로컬 볼륨별 남은 공간을 보여 줍니다(R SMB 같은 네트워크 볼륨은 자체 크기가 없으므로 나오지 않습니다). 설정과 캐시는 그 앱의 코드가 실제로 쓰는 것으로 확인된 경로만 셉니다(R AppMarket과 RENKU 앱들, 이름으로 추측하지 않음). 제거된 앱이 남긴 데이터도 따로 한 줄로 나옵니다. "마지막 사용"은 출처를 함께 표시합니다: 시스템의 최근 실행 앱 목록에서의 순서(시각은 없음), 없으면 설정이나 캐시가 마지막으로 바뀐 날, 그것도 없으면 패키지 파일의 날짜입니다. **캐시 비우기...** 는 캐시 경로만 비웁니다. **설정 삭제...** 는 별도의 버튼으로 따로 경고를 띄우며, 앱이 실행 중이면 하지 않습니다. **제거...** 는 확인을 받은 뒤 메인 창과 같은 pkgman 작업과 계획 검사를 거칩니다. 시스템 패키지(`haiku`, `haiku_x86`, `haiku_*`)와 R AppMarket 자신은 제거 대상으로 제시하지 않습니다.

## 추천 묶음

**추천 묶음** 메뉴로 추천 패키지 묶음을 한 번에 설치할 수 있습니다: **한국어 사용자**(한글 입력기, 한글 글꼴, R Chromium), **개발자**(git, GitHub CLI, lazygit, fzf, Go, Rust, Node.js, Python 등), **전부**(하드웨어 드라이버를 뺀 모든 앱과 도구). 묶음은 [bundles.txt](bundles.txt)에 정의되어 있고, 패키지마다 내 아키텍처의 저장소에 있는지 확인하고, 없는 것은 이미 설치되어 있으면 그대로 두고 아니면 pkgman에 등록된 다른 저장소에서 가져오며, 어디에도 없을 때만 건너뜁니다. 나만의 묶음은 같은 형식으로 `~/config/settings/RAppMarket_bundles.txt`에 적으면 됩니다.

## 설치

**arm64**, **x86_64**, 32비트 **x86**(gcc2 하이브리드)에서 설치할 수 있습니다.

1. **Terminal** 열기: 화면 오른쪽 위 깃털 메뉴를 클릭한 다음 **Applications > Terminal**.
2. 내 아키텍처에 맞는 저장소를 추가한 다음 설치하세요 (헷갈리면 `ls /system/packages/haiku-*.hpkg`로 확인):

   **arm64** 또는 **x86_64**:

   ```sh
   pkgman add-repo https://pkgman.rainygirl.com/arm64    # 또는 .../x86_64
   pkgman refresh
   pkgman install rappmarket
   ```

   32비트 **x86**(gcc2 하이브리드)에서는 패키지 이름이 `rappmarket_x86`입니다:

   ```sh
   pkgman add-repo https://pkgman.rainygirl.com/x86_gcc2
   pkgman refresh
   pkgman install rappmarket_x86
   ```

3. Terminal이 뭔가 물어보면 **y**를 입력하고 **Enter**를 누르세요.
4. 끝나면 데스크탑에 **R AppMarket** 아이콘이 생깁니다. 더블클릭하면 앱을 찾아보고 설치할 수 있습니다.

## 명령 한 줄로 설치

`install.sh`가 아키텍처를 알아내 맞는 저장소를 등록하고(시계가 틀리면 먼저 맞추고, TLS가 없는 이미지에서는 HTTP로 대신합니다) R AppMarket을 설치합니다. Terminal에서:

```sh
curl -fsSL https://raw.githubusercontent.com/rainygirl/renkuos-rappmarket/main/install.sh | sh
```

패키지 이름을 주면 그 패키지를 설치합니다. 아키텍처와 상관없이 같은 이름을 쓰면 되고, 32비트 x86에서는 `_x86` 이름을 먼저 시도합니다:

```sh
curl -fsSL https://raw.githubusercontent.com/rainygirl/renkuos-rappmarket/main/install.sh | sh -s -- rtiler rmemo
```

추천 묶음도 설치할 수 있습니다 (`--list-bundles`로 이 컴퓨터에서 각 묶음에 무엇이 들어가는지 볼 수 있습니다):

```sh
curl -fsSL https://raw.githubusercontent.com/rainygirl/renkuos-rappmarket/main/install.sh | sh -s -- --bundle korean
```

curl이 없는 이미지(최소 이미지)에서는 openssl로 받습니다:

```sh
printf 'GET /rainygirl/renkuos-rappmarket/main/install.sh HTTP/1.0\r\nHost: raw.githubusercontent.com\r\n\r\n' | openssl s_client -quiet -connect raw.githubusercontent.com:443 -servername raw.githubusercontent.com 2>/dev/null > /tmp/i.raw
{ while IFS= read -r l; do [ "$l" = $'\r' ] && break; done; cat; } < /tmp/i.raw > /tmp/install.sh
sh /tmp/install.sh
```

`sh install.sh --help`로 옵션(`--with-webpositive`, arm64용 `--with-system`, `--repo-only`, `--bundle`, `--list-bundles`)을 볼 수 있습니다.

## 저장소 형식

R AppMarket은 저장소마다 `packages.txt`(한 줄에 패키지 이름 하나)를 읽어 목록을 만들고, 나머지는 pkgman이 내려받는 파일(`repo`, `repo.info`, `packages/`)에서 읽습니다. 저장소는 그 옆에 패키지마다 다음 두 파일을 둘 수 있습니다. 둘 다 선택 사항이며, 없으면 아무것도 표시하지 않습니다.

- `changelogs/<패키지>.txt`: UTF-8 텍스트. `== <버전>-<리비전>` 줄로 시작하는 블록마다 그 버전에서 바뀐 점을 적습니다. 설치된 패키지에 업데이트가 있으면 설치된 버전보다 새롭고 저장소 버전을 넘지 않는 블록이 설명 아래에 나옵니다. 번역본은 같은 곳에 `changelogs/<패키지>.<언어>.txt`(`ko`, `ja`, `it`, `fr`, `es`)로 두면 그 언어에서 대신 사용합니다. 1.2.4부터는 저장소의 서명된 `SHA256SUMS`에 그 파일(`changelogs/<패키지>.txt` 또는 `changelogs/<패키지>.<언어>.txt`)이 받은 파일의 sha256과 함께 올라 있을 때만 변경 기록을 보여 줍니다. 파일이 없거나, 목록에 없거나, 내용이 다르면 아무것도 표시하지 않습니다.

  ```
  == 1.2.0-1
  - 기록 창
  - 업데이트의 새로운 점

  == 1.1.0-1
  - 서명된 저장소
  ```

- `screenshots/<패키지>.png`: 설명 왼쪽 패널에 줄여서 표시하며, 누르면 원래 크기로 엽니다.

이 패널에는 패키지 아이콘, 홈페이지(패키지 정보의 첫 URL, 누르면 브라우저로 엽니다), 설치 크기와 다운로드 크기도 표시됩니다.

`notice.txt`(1.2.6부터): 저장소가 보내는 짧은 알림. 4 KiB 이하의 UTF-8 일반 텍스트이며, 목록을 새로 고친 뒤 알림 창으로 한 번 보여 줍니다(내용이 바뀌면 다시 보여 줍니다). `notice.<언어>.txt`가 있으면 그 언어에서 대신 사용합니다. 변경 기록처럼 서명된 `SHA256SUMS`에 그 파일(`notice.txt` 또는 `notice.<언어>.txt`)이 받은 파일의 sha256과 함께 올라 있을 때만 보여 주고, 그 밖에는 아무것도 표시하지 않습니다.

## 라이선스

MIT.

## AI 사용 고지

R AppMarket의 일부는 AI 코딩 도구(Anthropic Claude)의 도움을 받아 개발했습니다.
모든 코드는 작성자가 검토하고 테스트했습니다.
