// UI text for R AppMarket in six languages, picked at startup from the
// first language in Locale preferences this table covers (same approach
// RSMB uses) -- falls back to English.
#ifndef RAPPMARKET_STRINGS_H
#define RAPPMARKET_STRINGS_H

#include <LocaleRoster.h>
#include <Message.h>
#include <String.h>

namespace rappmarket {

enum StringKey {
	kWindowTitle = 0,
	kLoading,
	kFetchingList,
	kCouldNotReach,
	kPackagesCount,   // "%d packages"
	kPackagesCountCapped, // "Showing %d of %d packages" -- shown, then total matched
	kSearchLabel,
	kInstalled,       // label inside the rounded "installed" row badge
	kInstall,
	kUninstall,
	kInstalling,      // "Installing %s..."
	kRemoving,        // "Removing %s..."
	kInstallingShort, // per-row button label while that row's install is in flight
	kRemovingShort,   // per-row button label while that row's uninstall is in flight
	kInstalledDone,   // "%s: installed."
	kRemovedDone,     // "%s: removed."
	kFailed,          // "%s: failed -- see Terminal/pkgman for details."
	kFilterLabel,
	kFilterAllRepos,
	kSortLabel,
	kSortByName,
	kSortByRepo,
	kNoDescription,
	kMenuFile,             // "File" menu title
	kMenuQuit,             // "Quit" menu item
	kMenuRepos,            // "Repos" menu title
	kMenuAddRepo,          // "Add Repo..." menu item
	kMenuRemoveRepo,       // "Remove Repo" submenu title
	kMenuRemoveRepoEmpty,  // disabled placeholder when there are no custom repos
	kAddRepoWindowTitle,
	kAddRepoURLLabel,
	kAddRepoButton,
	kCancelButton,
	kAddDesktopIconQuestion, // "Add \"%s\" to the Desktop?" -- asked after a successful install
	kNoButton,
	kAddToDesktopButton,
	kShowLabel,            // "Show:" -- the all/installed/updates filter
	kShowAll,
	kShowInstalled,
	kShowUpdates,          // "Updates (%d)"
	kUpdate,               // per-row button
	kUpdatingShort,        // per-row button label while that row's update runs
	kUpdating,             // "Updating %s..."
	kUpdatedDone,          // "%s: updated."
	kUpdateBadge,          // label inside the orange row badge
	kUpdateAll,            // "Update all (%d)"
	kCheckingUpdates,
	kUpdatesAvailable,     // "%d updates available"
	kUpToDate,
	kInstalledVersion,     // "Installed version: %s"
	kAvailableVersion,     // "Available version: %s"
	kMenuCheckUpdates,
	kMenuBundles,          // "Bundles" menu title: recommended sets
	kMenuBundlesEmpty,     // disabled placeholder when no bundle applies
	kBundleToInstall,      // "To install (%d):"
	kBundleAlreadyInstalled, // "Already installed (%d):"
	kBundleAllInstalled,
	kBundleInstallButton,
	kOKButton,
	kAddingRepo,           // "Adding the repository %s..." (install log)
	kSigChecking,          // install log, before a job
	kSigVerified,          // status line under the list
	kSigFailed,            // status line under the list
	kSigFailedAlert,       // "...%s could not be verified:\n%s..." -- repo, reason
	kSigReasonDownload,
	kSigReasonSignature,
	kSigReasonIndex,
	kSigReasonFile,        // "The downloaded %s does not match..." -- file name
	kStopped,              // "%s: not changed." -- a job that was refused
	kSigChangedDuringUpdate, // the index pkgman update fetched is not the signed one
	kPlanChecking,         // install log, before a job
	kGuardRefused,         // "...these changes...:\n\n%s\n\nNothing..." -- pkgman's lines
	kGuardNoPlan,          // "pkgman could not work out the changes...%s" -- its output
	kRevert,               // "Revert to %s" -- button, with the older version
	kRevertButton,         // "Revert" -- the confirmation's button, the idle button
	kReverting,            // "Reverting %s..."
	kRevertingShort,       // per-row button label while that row's revert runs
	kRevertedDone,         // "%s: reverted to the previous version."
	kRevertQuestion,       // "Revert %s from version %s to %s?..." -- name, now, older
	kPreviousVersion,      // "Previous version kept by the system: %s"
	kCouldNotReachBecause, // "Could not reach the repository: %s" -- a kCause* below
	kCauseNoCurl,
	kCauseDNS,
	kCauseTLS,
	kCauseNetwork,
	kCauseHTTP,            // "...HTTP error %s" -- the status code
	kCauseOther,           // "curl failed (exit status %s)"
	kSigReasonNoOpenssl,
	kSigNoOpenssl,         // status line under the list
	kAlreadyNewer,         // "%s %s is already installed, newer than ... %s." -- name, installed, repo's
	kAlreadySame,          // "%s %s is already installed, the same version..." -- name, installed
	kNothingChanged,
	kGuardCrashed,         // "pkgman crashed before...:\n\n%s" -- its output
	kSigVerifiedBackup,    // status line: verified with the backup key
	kMenuHistory,          // "History" menu item
	kHistoryWindowTitle,
	kHistoryRevertButton,  // "Revert to before this"
	kHistoryEmpty,
	kHistoryResultOK,
	kHistoryResultFailed,
	kHistoryResultRefused,
	kHistoryNotInstalled,  // in place of a version
	kHistoryNoKeptFile,    // "...did not keep %s %s..." -- name, version
	kHistoryAlreadyThere,  // "%s is already at version %s." -- name, version
	kHistoryNotBefore,     // "%s was not installed before this change..." -- name
	kHistoryCanRevert,     // "...kept %s %s..." -- name, version
	kHistoryBusy,
	kChangelogTitle,       // "What's new:" above an update's changelog
	kChangelogSigned,      // below it: the changelog matched the signed list
	kInstalledSize,        // "Installed: %s" -- a size
	kDownloadSize,         // "Download: %s" -- a size
	kRepoBadgeUnsigned,    // warning badge: no signature R AppMarket can check
	kRepoWarnUnsigned,     // "%s has no signature..." -- repo host
	kRepoWarnHttp,         // "%s is reached over plain http..." -- repo host
	kRepoUseAnyway,
	kRepoUseButton,
	kStringCount
};

// Order: en, ko, ja, it, fr, es
static const char* kTable[kStringCount][6] = {
	/* kWindowTitle    */ {"R AppMarket", "R AppMarket", "R AppMarket", "R AppMarket", "R AppMarket", "R AppMarket"},
	/* kLoading        */ {"Loading...", "불러오는 중...", "読み込み中...", "Caricamento...", "Chargement...", "Cargando..."},
	/* kFetchingList    */ {"Fetching package list...", "패키지 목록을 가져오는 중...", "パッケージ一覧を取得中...", "Recupero elenco pacchetti...", "Récupération de la liste des paquets...", "Obteniendo la lista de paquetes..."},
	/* kCouldNotReach  */ {"Could not reach the repository.", "저장소에 연결할 수 없습니다.", "リポジトリに接続できませんでした。", "Impossibile raggiungere il repository.", "Impossible de joindre le dépôt.", "No se pudo contactar con el repositorio."},
	/* kPackagesCount  */ {"%d packages", "패키지 %d개", "%d個のパッケージ", "%d pacchetti", "%d paquets", "%d paquetes"},
	/* kPackagesCountCapped */ {"Showing %d of %d packages", "%d개 표시 중 (전체 %d개)", "%d件表示中 (全%d件)", "Mostrati %d di %d pacchetti", "Affichage de %d sur %d paquets", "Mostrando %d de %d paquetes"},
	/* kSearchLabel    */ {"Search:", "검색:", "検索:", "Cerca:", "Recherche :", "Buscar:"},
	/* kInstalled      */ {"installed", "설치됨", "インストール済み", "installato", "installé", "instalado"},
	/* kInstall        */ {"Install", "설치", "インストール", "Installa", "Installer", "Instalar"},
	/* kUninstall      */ {"Uninstall", "제거", "アンインストール", "Disinstalla", "Désinstaller", "Desinstalar"},
	/* kInstalling     */ {"Installing %s...", "%s 설치 중...", "%sをインストール中...", "Installazione di %s...", "Installation de %s...", "Instalando %s..."},
	/* kRemoving       */ {"Removing %s...", "%s 제거 중...", "%sを削除中...", "Rimozione di %s...", "Suppression de %s...", "Eliminando %s..."},
	/* kInstallingShort */ {"Installing...", "설치 중...", "インストール中...", "Installazione...", "Installation...", "Instalando..."},
	/* kRemovingShort   */ {"Removing...", "제거 중...", "削除中...", "Rimozione...", "Suppression...", "Eliminando..."},
	/* kInstalledDone  */ {"%s: installed.", "%s: 설치됨.", "%s: インストール完了。", "%s: installato.", "%s : installé.", "%s: instalado."},
	/* kRemovedDone    */ {"%s: removed.", "%s: 제거됨.", "%s: 削除完了。", "%s: rimosso.", "%s : supprimé.", "%s: eliminado."},
	/* kFailed         */ {"%s: failed -- see Terminal/pkgman for details.", "%s: 실패했습니다 -- 자세한 내용은 Terminal/pkgman을 확인하세요.", "%s: 失敗しました -- 詳細はTerminal/pkgmanを確認してください。", "%s: non riuscito -- vedi Terminal/pkgman per i dettagli.", "%s : échec -- voir Terminal/pkgman pour plus de détails.", "%s: fallo -- consulte Terminal/pkgman para más detalles."},
	/* kFilterLabel    */ {"Repo:", "저장소:", "リポジトリ:", "Repository:", "Dépôt :", "Repositorio:"},
	/* kFilterAllRepos */ {"All repos", "모든 저장소", "すべてのリポジトリ", "Tutti i repository", "Tous les dépôts", "Todos los repositorios"},
	/* kSortLabel      */ {"Sort:", "정렬:", "並べ替え:", "Ordina:", "Trier :", "Ordenar:"},
	/* kSortByName     */ {"Package name", "패키지 이름", "パッケージ名", "Nome pacchetto", "Nom du paquet", "Nombre del paquete"},
	/* kSortByRepo     */ {"Repo", "저장소", "リポジトリ", "Repository", "Dépôt", "Repositorio"},
	/* kNoDescription  */ {"No description available.", "설명이 없습니다.", "説明はありません。", "Nessuna descrizione disponibile.", "Aucune description disponible.", "No hay descripción disponible."},
	/* kMenuFile            */ {"File", "파일", "ファイル", "File", "Fichier", "Archivo"},
	/* kMenuQuit            */ {"Quit", "종료", "終了", "Esci", "Quitter", "Salir"},
	/* kMenuRepos           */ {"Repos", "저장소", "リポジトリ", "Repository", "Dépôts", "Repositorios"},
	/* kMenuAddRepo         */ {"Add Repo...", "저장소 추가...", "リポジトリを追加...", "Aggiungi repository...", "Ajouter un dépôt...", "Añadir repositorio..."},
	/* kMenuRemoveRepo      */ {"Remove Repo", "저장소 삭제", "リポジトリを削除", "Rimuovi repository", "Supprimer un dépôt", "Eliminar repositorio"},
	/* kMenuRemoveRepoEmpty */ {"No custom repos", "추가한 저장소 없음", "追加したリポジトリなし", "Nessun repository personalizzato", "Aucun dépôt personnalisé", "Sin repositorios personalizados"},
	/* kAddRepoWindowTitle  */ {"Add Repository", "저장소 추가", "リポジトリの追加", "Aggiungi repository", "Ajouter un dépôt", "Añadir repositorio"},
	/* kAddRepoURLLabel     */ {"Repository URL:", "저장소 URL:", "リポジトリURL:", "URL del repository:", "URL du dépôt :", "URL del repositorio:"},
	/* kAddRepoButton       */ {"Add", "추가", "追加", "Aggiungi", "Ajouter", "Añadir"},
	/* kCancelButton        */ {"Cancel", "취소", "キャンセル", "Annulla", "Annuler", "Cancelar"},
	/* kAddDesktopIconQuestion */ {"Add \"%s\" to the Desktop?", "\"%s\"을(를) 데스크탑에 추가할까요?", "\"%s\" をデスクトップに追加しますか?", "Aggiungere \"%s\" alla Scrivania?", "Ajouter \"%s\" au Bureau ?", "¿Añadir \"%s\" al Escritorio?"},
	/* kNoButton            */ {"No", "아니요", "いいえ", "No", "Non", "No"},
	/* kAddToDesktopButton  */ {"Add to Desktop", "데스크탑에 추가", "デスクトップに追加", "Aggiungi alla Scrivania", "Ajouter au Bureau", "Añadir al Escritorio"},
	/* kShowLabel           */ {"Show:", "보기:", "表示:", "Mostra:", "Afficher :", "Mostrar:"},
	/* kShowAll             */ {"All packages", "모든 패키지", "すべてのパッケージ", "Tutti i pacchetti", "Tous les paquets", "Todos los paquetes"},
	/* kShowInstalled       */ {"Installed", "설치됨", "インストール済み", "Installati", "Installés", "Instalados"},
	/* kShowUpdates         */ {"Updates (%d)", "업데이트 (%d)", "アップデート (%d)", "Aggiornamenti (%d)", "Mises à jour (%d)", "Actualizaciones (%d)"},
	/* kUpdate              */ {"Update", "업데이트", "アップデート", "Aggiorna", "Mettre à jour", "Actualizar"},
	/* kUpdatingShort       */ {"Updating...", "업데이트 중...", "アップデート中...", "Aggiornamento...", "Mise à jour...", "Actualizando..."},
	/* kUpdating            */ {"Updating %s...", "%s 업데이트 중...", "%sをアップデート中...", "Aggiornamento di %s...", "Mise à jour de %s...", "Actualizando %s..."},
	/* kUpdatedDone         */ {"%s: updated.", "%s: 업데이트됨.", "%s: アップデート完了。", "%s: aggiornato.", "%s : mis à jour.", "%s: actualizado."},
	/* kUpdateBadge         */ {"update", "업데이트", "アップデート", "aggiornamento", "mise à jour", "actualización"},
	/* kUpdateAll           */ {"Update all (%d)", "모두 업데이트 (%d)", "すべてアップデート (%d)", "Aggiorna tutto (%d)", "Tout mettre à jour (%d)", "Actualizar todo (%d)"},
	/* kCheckingUpdates     */ {"Checking for updates...", "업데이트 확인 중...", "アップデートを確認中...", "Ricerca aggiornamenti...", "Recherche de mises à jour...", "Buscando actualizaciones..."},
	/* kUpdatesAvailable    */ {"%d updates available", "업데이트 %d개", "アップデート %d件", "%d aggiornamenti disponibili", "%d mises à jour disponibles", "%d actualizaciones disponibles"},
	/* kUpToDate            */ {"everything installed is up to date", "설치된 패키지는 모두 최신", "インストール済みはすべて最新", "tutto ciò che è installato è aggiornato", "tout ce qui est installé est à jour", "todo lo instalado está actualizado"},
	/* kInstalledVersion    */ {"Installed version: %s", "설치된 버전: %s", "インストール済みのバージョン: %s", "Versione installata: %s", "Version installée : %s", "Versión instalada: %s"},
	/* kAvailableVersion    */ {"Available version: %s", "새 버전: %s", "新しいバージョン: %s", "Versione disponibile: %s", "Version disponible : %s", "Versión disponible: %s"},
	/* kMenuCheckUpdates    */ {"Check for Updates", "업데이트 확인", "アップデートを確認", "Cerca aggiornamenti", "Rechercher des mises à jour", "Buscar actualizaciones"},
	/* kMenuBundles         */ {"Bundles", "추천 묶음", "おすすめセット", "Raccolte", "Sélections", "Selecciones"},
	/* kMenuBundlesEmpty    */ {"No bundles for this architecture", "이 아키텍처용 묶음 없음", "このアーキテクチャ用のセットはありません", "Nessuna raccolta per questa architettura", "Aucune sélection pour cette architecture", "No hay selecciones para esta arquitectura"},
	/* kBundleToInstall     */ {"To install (%d):", "설치할 패키지 (%d개):", "インストールするもの (%d):", "Da installare (%d):", "À installer (%d) :", "Por instalar (%d):"},
	/* kBundleAlreadyInstalled */ {"Already installed (%d):", "이미 설치됨 (%d개):", "インストール済み (%d):", "Già installati (%d):", "Déjà installés (%d) :", "Ya instalados (%d):"},
	/* kBundleAllInstalled  */ {"Everything in this bundle is already installed.", "이 묶음의 패키지는 모두 설치되어 있습니다.", "このセットはすべてインストール済みです。", "Tutto il contenuto di questa raccolta è già installato.", "Tout le contenu de cette sélection est déjà installé.", "Todo lo de esta selección ya está instalado."},
	/* kBundleInstallButton */ {"Install all", "모두 설치", "すべてインストール", "Installa tutto", "Tout installer", "Instalar todo"},
	/* kOKButton            */ {"OK", "확인", "OK", "OK", "OK", "Aceptar"},
	/* kAddingRepo          */ {"Adding the repository %s...", "%s 저장소를 추가하는 중...", "リポジトリ %s を追加中...", "Aggiunta del repository %s...", "Ajout du dépôt %s...", "Añadiendo el repositorio %s..."},
	/* kSigChecking         */ {"Checking the repository signature...", "저장소 서명 확인 중...", "リポジトリの署名を確認中...", "Verifica della firma del repository...", "Vérification de la signature du dépôt...", "Comprobando la firma del repositorio..."},
	/* kSigVerified         */ {"Repository signature verified", "저장소 서명 확인됨", "リポジトリの署名を確認済み", "Firma del repository verificata", "Signature du dépôt vérifiée", "Firma del repositorio verificada"},
	/* kSigFailed           */ {"Repository signature check failed", "저장소 서명 확인 실패", "リポジトリの署名を確認できません", "Verifica della firma del repository non riuscita", "Échec de la vérification de la signature du dépôt", "Falló la comprobación de la firma del repositorio"},
	/* kSigFailedAlert      */ {"The package repository %s could not be verified:\n%s\n\nNothing was installed or changed.", "패키지 저장소 %s을(를) 검증할 수 없습니다:\n%s\n\n아무것도 설치하거나 변경하지 않았습니다.", "パッケージリポジトリ %s を検証できませんでした:\n%s\n\n何もインストール・変更していません。", "Impossibile verificare il repository di pacchetti %s:\n%s\n\nNon è stato installato né modificato nulla.", "Le dépôt de paquets %s n'a pas pu être vérifié :\n%s\n\nRien n'a été installé ni modifié.", "No se pudo verificar el repositorio de paquetes %s:\n%s\n\nNo se ha instalado ni cambiado nada."},
	/* kSigReasonDownload   */ {"Its signed package list (SHA256SUMS) could not be downloaded.", "서명된 패키지 목록(SHA256SUMS)을 내려받을 수 없습니다.", "署名付きパッケージ一覧 (SHA256SUMS) をダウンロードできませんでした。", "Impossibile scaricare l'elenco firmato dei pacchetti (SHA256SUMS).", "Sa liste de paquets signée (SHA256SUMS) n'a pas pu être téléchargée.", "No se pudo descargar su lista de paquetes firmada (SHA256SUMS)."},
	/* kSigReasonSignature  */ {"Its package list is not signed with the R AppMarket key.", "패키지 목록이 R AppMarket 키로 서명되어 있지 않습니다.", "パッケージ一覧が R AppMarket の鍵で署名されていません。", "L'elenco dei pacchetti non è firmato con la chiave di R AppMarket.", "Sa liste de paquets n'est pas signée avec la clé de R AppMarket.", "Su lista de paquetes no está firmada con la clave de R AppMarket."},
	/* kSigReasonIndex      */ {"The package index pkgman would use is not the signed one, even after a refresh.", "pkgman이 사용할 패키지 색인이 새로 고친 뒤에도 서명된 것과 다릅니다.", "pkgman が使うパッケージインデックスが、更新後も署名されたものと一致しません。", "L'indice dei pacchetti che pkgman userebbe non è quello firmato, nemmeno dopo un aggiornamento.", "L'index des paquets que pkgman utiliserait n'est pas celui qui est signé, même après une actualisation.", "El índice de paquetes que usaría pkgman no es el firmado, ni siquiera tras actualizar."},
	/* kSigReasonFile       */ {"The downloaded %s does not match the signed package list.", "내려받은 %s이(가) 서명된 패키지 목록과 일치하지 않습니다.", "ダウンロードした %s が署名付きパッケージ一覧と一致しません。", "Il file scaricato %s non corrisponde all'elenco firmato dei pacchetti.", "Le fichier téléchargé %s ne correspond pas à la liste de paquets signée.", "El archivo descargado %s no coincide con la lista de paquetes firmada."},
	/* kStopped             */ {"%s: not changed.", "%s: 변경하지 않음.", "%s: 変更していません。", "%s: nessuna modifica.", "%s : aucun changement.", "%s: sin cambios."},
	/* kSigChangedDuringUpdate */ {"The package index changed while pkgman was updating and is no longer the signed one. Check the installed packages with verify-repo.sh (see the README).", "pkgman이 업데이트하는 동안 패키지 색인이 바뀌었고, 바뀐 색인은 서명된 것이 아닙니다. 설치된 패키지를 verify-repo.sh(README 참고)로 확인하세요.", "pkgman の更新中にパッケージインデックスが変わり、署名されたものではなくなりました。インストール済みのパッケージを verify-repo.sh (README 参照) で確認してください。", "L'indice dei pacchetti è cambiato mentre pkgman aggiornava e non è più quello firmato. Controlla i pacchetti installati con verify-repo.sh (vedi il README).", "L'index des paquets a changé pendant la mise à jour par pkgman et n'est plus celui qui est signé. Vérifiez les paquets installés avec verify-repo.sh (voir le README).", "El índice de paquetes cambió mientras pkgman actualizaba y ya no es el firmado. Compruebe los paquetes instalados con verify-repo.sh (vea el README)."},
	/* kPlanChecking        */ {"Checking what pkgman would change...", "pkgman이 바꿀 내용을 확인하는 중...", "pkgman が行う変更を確認中...", "Verifica delle modifiche che pkgman farebbe...", "Vérification des changements que pkgman ferait...", "Comprobando qué cambiaría pkgman..."},
	/* kGuardRefused        */ {"R AppMarket stopped this change. Besides what you asked for, pkgman would also make these changes, which can leave the system unable to start:\n\n%s\n\nNothing was changed.", "R AppMarket이 이 변경을 중단했습니다. 요청한 것 외에도 pkgman이 다음 변경을 하게 되며, 이는 시스템이 시작되지 않게 만들 수 있습니다:\n\n%s\n\n아무것도 변경하지 않았습니다.", "R AppMarket はこの変更を中止しました。要求したもの以外に pkgman が次の変更も行うため、システムが起動しなくなるおそれがあります:\n\n%s\n\n何も変更していません。", "R AppMarket ha fermato questa modifica. Oltre a ciò che hai chiesto, pkgman farebbe anche queste modifiche, che possono impedire l'avvio del sistema:\n\n%s\n\nNon è stato modificato nulla.", "R AppMarket a arrêté ce changement. En plus de ce que vous avez demandé, pkgman ferait aussi ces changements, qui peuvent empêcher le système de démarrer :\n\n%s\n\nRien n'a été modifié.", "R AppMarket detuvo este cambio. Además de lo que pidió, pkgman también haría estos cambios, que pueden impedir que el sistema arranque:\n\n%s\n\nNo se ha cambiado nada."},
	/* kGuardNoPlan         */ {"pkgman could not work out the changes, so nothing was changed:\n\n%s", "pkgman이 변경 내용을 계산하지 못해 아무것도 변경하지 않았습니다:\n\n%s", "pkgman が変更内容を決められなかったため、何も変更していません:\n\n%s", "pkgman non è riuscito a calcolare le modifiche, quindi non è stato modificato nulla:\n\n%s", "pkgman n'a pas pu déterminer les changements, rien n'a donc été modifié :\n\n%s", "pkgman no pudo determinar los cambios, así que no se ha cambiado nada:\n\n%s"},
	/* kRevert              */ {"Revert to %s", "%s(으)로 되돌리기", "%s に戻す", "Ripristina %s", "Revenir à %s", "Volver a %s"},
	/* kRevertButton        */ {"Revert", "되돌리기", "元に戻す", "Ripristina", "Revenir", "Volver"},
	/* kReverting           */ {"Reverting %s...", "%s 되돌리는 중...", "%sを元に戻しています...", "Ripristino di %s...", "Retour à la version précédente de %s...", "Volviendo a la versión anterior de %s..."},
	/* kRevertingShort      */ {"Reverting...", "되돌리는 중...", "戻しています...", "Ripristino...", "Retour...", "Volviendo..."},
	/* kRevertedDone        */ {"%s: reverted to the previous version.", "%s: 이전 버전으로 되돌렸습니다.", "%s: 以前のバージョンに戻しました。", "%s: ripristinata la versione precedente.", "%s : version précédente rétablie.", "%s: se ha vuelto a la versión anterior."},
	/* kRevertQuestion      */ {"Revert %s from version %s to %s?\n\nThe system kept this older package when it was replaced; it is installed again in place of the current one.", "%s을(를) 버전 %s에서 %s(으)로 되돌릴까요?\n\n교체될 때 시스템이 보관해 둔 이전 패키지를 현재 패키지 대신 다시 설치합니다.", "%s をバージョン %s から %s に戻しますか?\n\n置き換えられたときにシステムが保管していた以前のパッケージを、現在のものの代わりに再びインストールします。", "Ripristinare %s dalla versione %s alla %s?\n\nIl sistema ha conservato questo pacchetto precedente quando è stato sostituito; viene reinstallato al posto di quello attuale.", "Ramener %s de la version %s à la %s ?\n\nLe système a conservé ce paquet plus ancien lorsqu'il a été remplacé ; il est réinstallé à la place de l'actuel.", "¿Volver %s de la versión %s a la %s?\n\nEl sistema conservó este paquete anterior cuando fue sustituido; se instala de nuevo en lugar del actual."},
	/* kPreviousVersion     */ {"Previous version kept by the system: %s", "시스템이 보관한 이전 버전: %s", "システムが保管している以前のバージョン: %s", "Versione precedente conservata dal sistema: %s", "Version précédente conservée par le système : %s", "Versión anterior conservada por el sistema: %s"},
	/* kCouldNotReachBecause */ {"Could not reach the repository: %s", "저장소에 연결할 수 없습니다: %s", "リポジトリに接続できませんでした: %s", "Impossibile raggiungere il repository: %s", "Impossible de joindre le dépôt : %s", "No se pudo contactar con el repositorio: %s"},
	/* kCauseNoCurl         */ {"curl was not found", "curl을 찾을 수 없음", "curl が見つかりません", "curl non trovato", "curl introuvable", "no se encontró curl"},
	/* kCauseDNS            */ {"the server name could not be resolved (DNS)", "서버 이름을 확인할 수 없음(DNS)", "サーバー名を解決できません (DNS)", "impossibile risolvere il nome del server (DNS)", "le nom du serveur n'a pas pu être résolu (DNS)", "no se pudo resolver el nombre del servidor (DNS)"},
	/* kCauseTLS            */ {"the secure connection failed (TLS/certificate -- is the clock right?)", "보안 연결 실패(TLS/인증서 -- 시계가 맞는지 확인하세요)", "安全な接続に失敗しました (TLS/証明書 -- 時計は合っていますか?)", "connessione sicura non riuscita (TLS/certificato -- l'orologio è giusto?)", "la connexion sécurisée a échoué (TLS/certificat -- l'horloge est-elle à l'heure ?)", "falló la conexión segura (TLS/certificado -- ¿está bien la hora?)"},
	/* kCauseNetwork        */ {"no connection (no network, or it timed out)", "연결 안 됨(네트워크 없음 또는 시간 초과)", "接続できません (ネットワークなし、またはタイムアウト)", "nessuna connessione (rete assente o tempo scaduto)", "pas de connexion (pas de réseau, ou délai dépassé)", "sin conexión (no hay red o se agotó el tiempo)"},
	/* kCauseHTTP           */ {"the server answered with HTTP error %s", "서버가 HTTP 오류 %s(으)로 응답함", "サーバーが HTTP エラー %s を返しました", "il server ha risposto con l'errore HTTP %s", "le serveur a répondu par l'erreur HTTP %s", "el servidor respondió con el error HTTP %s"},
	/* kCauseOther          */ {"curl failed (exit status %s)", "curl 실패(종료 코드 %s)", "curl が失敗しました (終了コード %s)", "curl non riuscito (codice di uscita %s)", "échec de curl (code de sortie %s)", "curl falló (código de salida %s)"},
	/* kSigReasonNoOpenssl  */ {"openssl was not found, so the signature cannot be checked.", "openssl을 찾을 수 없어 서명을 확인할 수 없습니다.", "openssl が見つからないため、署名を確認できません。", "openssl non trovato: impossibile verificare la firma.", "openssl est introuvable, la signature ne peut donc pas être vérifiée.", "No se encontró openssl, así que no se puede comprobar la firma."},
	/* kSigNoOpenssl        */ {"Signature not checked: openssl not found", "서명 확인 불가: openssl 없음", "署名を確認できません: openssl がありません", "Firma non verificata: openssl non trovato", "Signature non vérifiée : openssl introuvable", "Firma sin comprobar: no se encontró openssl"},
	/* kAlreadyNewer        */ {"%s %s is already installed, newer than the repository's %s.", "%s %s이(가) 이미 설치되어 있으며, 저장소의 %s보다 최신입니다.", "%s %s はすでにインストールされており、リポジトリの %s より新しいバージョンです。", "%s %s è già installato ed è più recente della versione %s del repository.", "%s %s est déjà installé, plus récent que la version %s du dépôt.", "%s %s ya está instalado y es más reciente que la versión %s del repositorio."},
	/* kAlreadySame         */ {"%s %s is already installed, the same version as the repository's.", "%s %s이(가) 이미 설치되어 있으며, 저장소와 같은 버전입니다.", "%s %s はすでにインストールされており、リポジトリと同じバージョンです。", "%s %s è già installato, nella stessa versione del repository.", "%s %s est déjà installé, dans la même version que le dépôt.", "%s %s ya está instalado, en la misma versión que el repositorio."},
	/* kNothingChanged      */ {"Nothing was changed.", "아무것도 변경하지 않았습니다.", "何も変更していません。", "Non è stato modificato nulla.", "Rien n'a été modifié.", "No se ha cambiado nada."},
	/* kGuardCrashed        */ {"pkgman crashed before it could work out the changes, so nothing was changed:\n\n%s", "pkgman이 변경 내용을 계산하기 전에 비정상 종료되어 아무것도 변경하지 않았습니다:\n\n%s", "pkgman が変更内容を決める前に異常終了したため、何も変更していません:\n\n%s", "pkgman si è interrotto in modo anomalo prima di calcolare le modifiche, quindi non è stato modificato nulla:\n\n%s", "pkgman s'est arrêté brutalement avant de déterminer les changements, rien n'a donc été modifié :\n\n%s", "pkgman terminó de forma anómala antes de determinar los cambios, así que no se ha cambiado nada:\n\n%s"},
	/* kSigVerifiedBackup   */ {"Repository signature verified (backup key)", "저장소 서명 확인됨(백업 키)", "リポジトリの署名を確認済み (予備の鍵)", "Firma del repository verificata (chiave di riserva)", "Signature du dépôt vérifiée (clé de secours)", "Firma del repositorio verificada (clave de reserva)"},
	/* kMenuHistory         */ {"History", "기록", "履歴", "Cronologia", "Historique", "Historial"},
	/* kHistoryWindowTitle  */ {"R AppMarket history", "R AppMarket 기록", "R AppMarket の履歴", "Cronologia di R AppMarket", "Historique de R AppMarket", "Historial de R AppMarket"},
	/* kHistoryRevertButton */ {"Revert to before this", "이 변경 이전으로 되돌리기", "この変更の前に戻す", "Ripristina a prima di questa modifica", "Revenir à avant ce changement", "Volver a antes de este cambio"},
	/* kHistoryEmpty        */ {"No changes recorded yet.", "아직 기록된 변경이 없습니다.", "記録された変更はまだありません。", "Nessuna modifica registrata finora.", "Aucun changement enregistré pour l'instant.", "Todavía no hay cambios registrados."},
	/* kHistoryResultOK     */ {"done", "완료", "完了", "fatto", "fait", "hecho"},
	/* kHistoryResultFailed */ {"failed", "실패", "失敗", "non riuscito", "échec", "falló"},
	/* kHistoryResultRefused */ {"not changed", "변경 안 함", "変更なし", "non modificato", "non modifié", "sin cambios"},
	/* kHistoryNotInstalled */ {"not installed", "설치 안 됨", "未インストール", "non installato", "non installé", "no instalado"},
	/* kHistoryNoKeptFile   */ {"The system did not keep %s %s, so this change cannot be reverted here.", "시스템이 %s %s을(를) 보관하지 않아 여기서 이 변경을 되돌릴 수 없습니다.", "システムが %s %s を保管していないため、ここではこの変更を元に戻せません。", "Il sistema non ha conservato %s %s, quindi qui non è possibile annullare questa modifica.", "Le système n'a pas conservé %s %s : ce changement ne peut donc pas être annulé ici.", "El sistema no conservó %s %s, así que aquí no se puede deshacer este cambio."},
	/* kHistoryAlreadyThere */ {"%s is already at version %s.", "%s은(는) 이미 버전 %s입니다.", "%s はすでにバージョン %s です。", "%s è già alla versione %s.", "%s est déjà en version %s.", "%s ya está en la versión %s."},
	/* kHistoryNotBefore    */ {"%s was not installed before this change; use Uninstall to remove it.", "%s은(는) 이 변경 전에 설치되어 있지 않았습니다. 제거하려면 [제거]를 사용하세요.", "%s はこの変更の前はインストールされていませんでした。削除するには「アンインストール」を使ってください。", "%s non era installato prima di questa modifica; per rimuoverlo usa Disinstalla.", "%s n'était pas installé avant ce changement ; utilisez Désinstaller pour le retirer.", "%s no estaba instalado antes de este cambio; use Desinstalar para quitarlo."},
	/* kHistoryCanRevert    */ {"The system kept %s %s: \"Revert to before this\" installs it again in place of the current one.", "시스템이 %s %s을(를) 보관하고 있습니다. [이 변경 이전으로 되돌리기]를 누르면 현재 패키지 대신 다시 설치합니다.", "システムが %s %s を保管しています。「この変更の前に戻す」で現在のものの代わりに再びインストールします。", "Il sistema ha conservato %s %s: \"Ripristina a prima di questa modifica\" lo reinstalla al posto di quello attuale.", "Le système a conservé %s %s : « Revenir à avant ce changement » le réinstalle à la place de l'actuel.", "El sistema conservó %s %s: \"Volver a antes de este cambio\" lo instala de nuevo en lugar del actual."},
	/* kHistoryBusy         */ {"Another change is running. Try again when it has finished.", "다른 변경이 진행 중입니다. 끝난 뒤에 다시 시도하세요.", "別の変更を実行中です。終わってからもう一度試してください。", "È in corso un'altra modifica. Riprova quando è terminata.", "Un autre changement est en cours. Réessayez quand il sera terminé.", "Hay otro cambio en curso. Vuelva a intentarlo cuando termine."},
	/* kChangelogTitle      */ {"What's new:", "새로운 점:", "新機能:", "Novità:", "Nouveautés :", "Novedades:"},
	/* kChangelogSigned     */ {"(Checked against the repository's signed list.)", "(저장소의 서명된 목록으로 확인했습니다.)", "(リポジトリの署名付きリストで確認済みです。)", "(Verificato con l'elenco firmato del repository.)", "(Vérifié avec la liste signée du dépôt.)", "(Comprobado con la lista firmada del repositorio.)"},
	/* kInstalledSize       */ {"Installed: %s", "설치 크기: %s", "インストールサイズ: %s", "Installato: %s", "Installé : %s", "Instalado: %s"},
	/* kDownloadSize        */ {"Download: %s", "다운로드: %s", "ダウンロード: %s", "Download: %s", "Téléchargement : %s", "Descarga: %s"},
	/* kRepoBadgeUnsigned   */ {"unsigned", "서명 없음", "署名なし", "non firmato", "non signé", "sin firma"},
	/* kRepoWarnUnsigned    */ {"%s has no signature R AppMarket can check, so nobody can tell whether its packages were altered.", "%s 저장소에는 R AppMarket이 확인할 수 있는 서명이 없습니다. 패키지가 바뀌어 있어도 알 수 없습니다.", "%s には R AppMarket が確認できる署名がありません。パッケージが改ざんされていても分かりません。", "%s non ha una firma che R AppMarket possa verificare: non si può sapere se i suoi pacchetti sono stati alterati.", "%s n'a aucune signature que R AppMarket puisse vérifier : impossible de savoir si ses paquets ont été modifiés.", "%s no tiene ninguna firma que R AppMarket pueda comprobar: no se puede saber si sus paquetes se alteraron."},
	/* kRepoWarnHttp        */ {"%s is reached over plain http: anything between here and the server can change what it sends.", "%s 저장소는 암호화되지 않은 http로 연결됩니다. 서버와 이 컴퓨터 사이에서 내용이 바뀔 수 있습니다.", "%s には暗号化されていない http で接続します。途中で内容が書き換えられる可能性があります。", "%s si raggiunge tramite http non cifrato: qualsiasi punto tra qui e il server può modificare ciò che invia.", "%s est joint en http non chiffré : tout intermédiaire entre ici et le serveur peut modifier ce qu'il envoie.", "%s se alcanza por http sin cifrar: cualquier punto entre aquí y el servidor puede cambiar lo que envía."},
	/* kRepoUseAnyway       */ {"Use this repository anyway?", "그래도 이 저장소를 사용하시겠습니까?", "それでもこのリポジトリを使いますか?", "Usare comunque questo repository?", "Utiliser quand même ce dépôt ?", "¿Usar este repositorio de todos modos?"},
	/* kRepoUseButton       */ {"Use it", "사용", "使う", "Usa", "Utiliser", "Usar"},
};

static const char* kLanguageCodes[6] = {"en", "ko", "ja", "it", "fr", "es"};

static int sLanguageIndex = -1;

inline int
DetectLanguageIndex()
{
	BMessage preferred;
	if (BLocaleRoster::Default()->GetPreferredLanguages(&preferred) == B_OK) {
		BString lang;
		for (int32 i = 0; preferred.FindString("language", i, &lang) == B_OK; i++) {
			for (int l = 1; l < 6; l++) {
				if (lang.IFindFirst(kLanguageCodes[l]) == 0)
					return l;
			}
		}
	}
	return 0; // English
}

// 0 = en, 1 = ko, 2 = ja, 3 = it, 4 = fr, 5 = es (kLanguageCodes).
inline int
LanguageIndex()
{
	if (sLanguageIndex < 0)
		sLanguageIndex = DetectLanguageIndex();
	return sLanguageIndex;
}

inline const char*
T(StringKey key)
{
	return kTable[key][LanguageIndex()];
}

inline BString
TF(StringKey key, const char* arg)
{
	BString result(T(key));
	BString placeholder("%s");
	result.ReplaceFirst(placeholder, arg);
	return result;
}

inline BString
TFInt(StringKey key, int value)
{
	BString result(T(key));
	BString valueStr;
	valueStr << value;
	result.ReplaceFirst("%d", valueStr);
	return result;
}

// Replaces the first two "%s" placeholders, in order (the same rule as
// TFInt2 for every translation).
inline BString
TF2(StringKey key, const char* arg1, const char* arg2)
{
	BString result(T(key));
	result.ReplaceFirst("%s", arg1);
	result.ReplaceFirst("%s", arg2);
	return result;
}

inline BString
TF3(StringKey key, const char* arg1, const char* arg2, const char* arg3)
{
	BString result(TF2(key, arg1, arg2));
	result.ReplaceFirst("%s", arg3);
	return result;
}

// Replaces the first two "%d" placeholders, in order. Every translation of
// a two-placeholder key is written so its first %d is value1 and its
// second is value2, even where the language's own word order would put
// the numbers the other way round -- see kPackagesCountCapped.
inline BString
TFInt2(StringKey key, int value1, int value2)
{
	BString result(T(key));
	BString v1;
	v1 << value1;
	result.ReplaceFirst("%d", v1);
	BString v2;
	v2 << value2;
	result.ReplaceFirst("%d", v2);
	return result;
}

} // namespace rappmarket

#endif // RAPPMARKET_STRINGS_H
